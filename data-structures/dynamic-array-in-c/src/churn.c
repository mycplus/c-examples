/* churn.c - one million appends, then 900,000 pops, and what shrink_to_fit
 * gives back.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic churn.c -o churn
 *
 * The vector doubles from an initial capacity of 8, the same policy as the
 * article's IntArray. After one million appends the buffer holds 1,048,576
 * slots. The 900,000 pops lower size but not capacity, so the resident bytes
 * stay put until shrink_to_fit asks realloc for exactly size slots. The
 * checksum covers the values that are still alive and is deterministic, so a
 * lost value or a wrong size changes it.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { APPENDS = 1000000, POPS = 900000, INITIAL_CAPACITY = 8,
       MIN_CAPACITY = 8, VALUE_MODULUS = 1000 };

typedef struct {
    int *data;
    size_t size;
    size_t capacity;
} IntVec;

static void fail(const char *what)
{
    fprintf(stderr, "churn: %s\n", what);
    exit(EXIT_FAILURE);
}

static void vec_init(IntVec *vector, size_t capacity)
{
    vector->data = NULL;
    vector->size = 0;
    vector->capacity = 0;
    if (capacity == 0)
        return;
    if (capacity > SIZE_MAX / sizeof *vector->data)
        fail("initial capacity overflow");
    vector->data = malloc(capacity * sizeof *vector->data);
    if (vector->data == NULL)
        fail("out of memory");
    vector->capacity = capacity;
}

static void vec_free(IntVec *vector)
{
    free(vector->data);
    vector->data = NULL;
    vector->size = 0;
    vector->capacity = 0;
}

static void vec_grow(IntVec *vector)
{
    size_t new_capacity = vector->capacity == 0 ? (size_t)MIN_CAPACITY
                                                : vector->capacity * 2;
    int *new_data;

    if (new_capacity > SIZE_MAX / sizeof *new_data)
        fail("capacity overflow");
    new_data = realloc(vector->data, new_capacity * sizeof *new_data);
    if (new_data == NULL)
        fail("out of memory");
    vector->data = new_data;
    vector->capacity = new_capacity;
}

static void vec_push(IntVec *vector, int value)
{
    if (vector->size == vector->capacity)
        vec_grow(vector);
    vector->data[vector->size] = value;
    vector->size++;
}

static int vec_pop(IntVec *vector)
{
    if (vector->size == 0)
        fail("pop on an empty vector");
    vector->size--;
    return vector->data[vector->size];
}

/* Reallocates to exactly size slots; an empty vector frees the buffer. */
static void vec_shrink_to_fit(IntVec *vector)
{
    int *new_data;

    if (vector->size == 0) {
        free(vector->data);
        vector->data = NULL;
        vector->capacity = 0;
        return;
    }
    if (vector->capacity == vector->size)
        return;
    new_data = realloc(vector->data, vector->size * sizeof *new_data);
    if (new_data == NULL)
        fail("shrink_to_fit failed");
    vector->data = new_data;
    vector->capacity = vector->size;
}

static unsigned long long checksum_of(const IntVec *vector)
{
    unsigned long long hash = 1469598103934665603ULL;
    size_t index;

    for (index = 0; index < vector->size; ++index) {
        hash ^= (unsigned long long)(unsigned)vector->data[index];
        hash *= 1099511628211ULL;
    }
    return hash;
}

static void report(const char *stage, const IntVec *vector)
{
    printf("%-20s %-10zu %-10zu %zu\n", stage, vector->size, vector->capacity,
           vector->capacity * sizeof(int));
}

int main(void)
{
    IntVec vector;
    size_t index;

    puts("1,000,000 appends then 900,000 pops");
    puts("stage                size       capacity   resident_bytes");
    vec_init(&vector, (size_t)INITIAL_CAPACITY);
    for (index = 0; index < (size_t)APPENDS; ++index)
        vec_push(&vector, (int)(index % (size_t)VALUE_MODULUS));
    report("after appends", &vector);
    for (index = 0; index < (size_t)POPS; ++index)
        (void)vec_pop(&vector);
    report("after pops", &vector);
    vec_shrink_to_fit(&vector);
    report("after shrink_to_fit", &vector);
    printf("checksum: %llu\n", checksum_of(&vector));
    vec_free(&vector);
    return EXIT_SUCCESS;
}
