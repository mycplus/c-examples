/* growth.c - one million int appends under growth factors 2, 1.5 and 1.25,
 * plus a reserve-exact baseline.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic growth.c -o growth
 *
 * Every policy runs on the same growable int buffer: starting capacity 8, no
 * reserve, and a growth factor that decides the next capacity when a push finds
 * the buffer full. The table reports, per policy, how many reallocations the
 * growth caused, the bytes those reallocations copied (the old capacity times
 * sizeof(int) at each growth), the final capacity, the wasted slots at the end
 * (capacity - size), the peak wasted slots seen immediately after a growth, and
 * the wall time of the append loop.
 *
 * The reserve baseline allocates the exact final capacity before the first
 * append, so during the run it reallocates nothing, copies nothing and never
 * sees a growth.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { APPENDS = 1000000, INITIAL_CAPACITY = 8, COPY_VALUE_MODULUS = 100000 };

/* One counter set per policy run. */
typedef struct {
    int *data;
    size_t size;
    size_t capacity;
    size_t reallocations;
    size_t bytes_copied;
    size_t peak_wasted;
} GrowVec;

typedef struct {
    const char *label;
    unsigned numerator;
    unsigned denominator;
    bool reserve_exact;
} Policy;

static void fail(const char *what)
{
    fprintf(stderr, "growth: %s\n", what);
    exit(EXIT_FAILURE);
}

static void grow_vec_init(GrowVec *vector, size_t capacity)
{
    vector->data = NULL;
    vector->size = 0;
    vector->capacity = 0;
    vector->reallocations = 0;
    vector->bytes_copied = 0;
    vector->peak_wasted = 0;
    if (capacity == 0)
        return;
    if (capacity > SIZE_MAX / sizeof *vector->data)
        fail("initial capacity overflow");
    vector->data = malloc(capacity * sizeof *vector->data);
    if (vector->data == NULL)
        fail("out of memory");
    vector->capacity = capacity;
}

static void grow_vec_free(GrowVec *vector)
{
    free(vector->data);
    vector->data = NULL;
    vector->size = 0;
    vector->capacity = 0;
}

/* Next capacity for a growth: capacity * numerator / denominator, rounded down,
 * and always at least one slot larger than the current capacity. */
static size_t next_capacity(size_t capacity, unsigned numerator,
                            unsigned denominator)
{
    size_t grown = (capacity / denominator) * numerator
                 + (capacity % denominator) * numerator / denominator;
    if (grown <= capacity)
        grown = capacity + 1;
    return grown;
}

static void grow_vec_push(GrowVec *vector, int value, unsigned numerator,
                          unsigned denominator)
{
    if (vector->size == vector->capacity) {
        size_t old_capacity = vector->capacity;
        size_t new_capacity = next_capacity(old_capacity, numerator, denominator);
        int *new_data;

        if (new_capacity > SIZE_MAX / sizeof *new_data)
            fail("capacity overflow");
        new_data = realloc(vector->data, new_capacity * sizeof *new_data);
        if (new_data == NULL)
            fail("out of memory");
        vector->data = new_data;
        vector->capacity = new_capacity;
        vector->reallocations++;
        vector->bytes_copied += old_capacity * sizeof *new_data;
        if (new_capacity - vector->size > vector->peak_wasted)
            vector->peak_wasted = new_capacity - vector->size;
    }
    vector->data[vector->size] = value;
    vector->size++;
}

/* The reserve-exact baseline: one allocation of the requested capacity before
 * the append loop. It is not a growth, so no counter moves. */
static void grow_vec_reserve(GrowVec *vector, size_t capacity)
{
    int *new_data;

    if (capacity <= vector->capacity)
        return;
    if (capacity > SIZE_MAX / sizeof *new_data)
        fail("reserve capacity overflow");
    new_data = realloc(vector->data, capacity * sizeof *new_data);
    if (new_data == NULL)
        fail("out of memory");
    vector->data = new_data;
    vector->capacity = capacity;
}

static double now_ms(void)
{
    struct timespec stamp;

    if (timespec_get(&stamp, TIME_UTC) != TIME_UTC)
        return 0.0;
    return (double)stamp.tv_sec * 1000.0 + (double)stamp.tv_nsec / 1000000.0;
}

/* Keeps the data-dependent checksum alive so the compiler cannot drop the
 * appends. The value is not printed: the table has no checksum column. */
static volatile unsigned long long checksum_sink;

static unsigned long long checksum_of(const GrowVec *vector)
{
    unsigned long long hash = 1469598103934665603ULL;
    size_t index;

    for (index = 0; index < vector->size; ++index) {
        hash ^= (unsigned long long)(unsigned)vector->data[index];
        hash *= 1099511628211ULL;
    }
    return hash;
}

static void run_policy(const Policy *policy)
{
    GrowVec vector;
    size_t index;
    double start;
    double elapsed;

    grow_vec_init(&vector, (size_t)INITIAL_CAPACITY);
    if (policy->reserve_exact)
        grow_vec_reserve(&vector, (size_t)APPENDS);
    start = now_ms();
    for (index = 0; index < (size_t)APPENDS; ++index) {
        int value = (int)(index % (size_t)COPY_VALUE_MODULUS) - 50000;
        grow_vec_push(&vector, value, policy->numerator, policy->denominator);
    }
    elapsed = now_ms() - start;
    checksum_sink = checksum_of(&vector);
    printf("%-13s %14zu %13zu %15zu %12zu %12zu %8.3f\n", policy->label,
           vector.reallocations, vector.bytes_copied, vector.capacity,
           vector.capacity - vector.size, vector.peak_wasted, elapsed);
    grow_vec_free(&vector);
}

int main(void)
{
    static const Policy policies[] = {
        { "grow x2", 2, 1, false },
        { "grow x1.5", 3, 2, false },
        { "grow x1.25", 5, 4, false },
        { "reserve exact", 2, 1, true }
    };
    size_t index;

    puts("1,000,000 int appends, initial capacity 8");
    puts("policy        reallocations  bytes_copied  final_capacity  wasted_slots  peak_wasted  time_ms");
    for (index = 0; index < sizeof policies / sizeof policies[0]; ++index)
        run_policy(&policies[index]);
    return EXIT_SUCCESS;
}
