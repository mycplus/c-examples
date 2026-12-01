/* bench_wrap.c - the same push/pop workload with mask indexing and with modulo
 * indexing, timed.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic bench_wrap.c -o bench_wrap
 *
 * A 1024-slot ring runs 100,000,000 push/pop pairs twice: once wrapping the
 * indexes with index & (capacity - 1), once with index % capacity. Both runs
 * write and read the same values and must produce the same checksum, which the
 * program checks before it prints the table. The checksum is not printed: only
 * the two timings are, because they are what the article quotes.
 *
 * The capacity is read through a volatile object so the compiler cannot prove
 * that it is 1024. With a literal 1024 it would rewrite the modulo as a mask
 * and both rows would measure the same instruction.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { DEFAULT_CAPACITY = 1024, PAIRS = 100000000, VALUE_SPAN = 1000 };

/* The optimizer must keep the popped value alive, so every pair stores it in a
 * volatile object. */
static volatile int sink;

/* The capacity arrives through a volatile read for the reason in the file
 * comment: it hides the value from the optimizer. */
static volatile size_t capacity_source = DEFAULT_CAPACITY;

static double elapsed_ns(const struct timespec *start,
                         const struct timespec *stop)
{
    return (double)(stop->tv_sec - start->tv_sec) * 1000000000.0 +
           (double)(stop->tv_nsec - start->tv_nsec);
}

static void time_fail(void)
{
    fputs("bench_wrap: timespec_get failed\n", stderr);
    exit(EXIT_FAILURE);
}

/* Push then pop 100,000,000 times, wrapping both indexes with the mask. The
 * ring never holds more than one value, so there is no full check to do. */
static unsigned long long run_mask(size_t capacity, size_t mask, double *ns)
{
    int *data = malloc(capacity * sizeof *data);
    struct timespec start;
    struct timespec stop;
    unsigned long long checksum = 0;
    size_t head = 0;
    size_t tail = 0;
    size_t pair;

    if (data == NULL) {
        fputs("bench_wrap: out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    if (timespec_get(&start, TIME_UTC) != TIME_UTC)
        time_fail();
    for (pair = 0; pair < (size_t)PAIRS; ++pair) {
        int value = (int)(pair % VALUE_SPAN);

        data[head] = value;
        head = (head + 1) & mask;
        value = data[tail];
        tail = (tail + 1) & mask;
        sink = value;
        checksum += (unsigned long long)(unsigned)value;
    }
    if (timespec_get(&stop, TIME_UTC) != TIME_UTC)
        time_fail();
    *ns = elapsed_ns(&start, &stop);
    free(data);
    return checksum;
}

/* The same workload with index % capacity. capacity is a function argument the
 * compiler cannot specialize, so the division really happens. */
static unsigned long long run_modulo(size_t capacity, double *ns)
{
    int *data = malloc(capacity * sizeof *data);
    struct timespec start;
    struct timespec stop;
    unsigned long long checksum = 0;
    size_t head = 0;
    size_t tail = 0;
    size_t pair;

    if (data == NULL) {
        fputs("bench_wrap: out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    if (timespec_get(&start, TIME_UTC) != TIME_UTC)
        time_fail();
    for (pair = 0; pair < (size_t)PAIRS; ++pair) {
        int value = (int)(pair % VALUE_SPAN);

        data[head] = value;
        head = (head + 1) % capacity;
        value = data[tail];
        tail = (tail + 1) % capacity;
        sink = value;
        checksum += (unsigned long long)(unsigned)value;
    }
    if (timespec_get(&stop, TIME_UTC) != TIME_UTC)
        time_fail();
    *ns = elapsed_ns(&start, &stop);
    free(data);
    return checksum;
}

int main(void)
{
    size_t capacity = capacity_source;
    size_t mask = capacity - 1;
    unsigned long long mask_checksum;
    unsigned long long modulo_checksum;
    double mask_ns = 0.0;
    double modulo_ns = 0.0;

    if (capacity == 0 || (capacity & mask) != 0) {
        fputs("bench_wrap: capacity must be a nonzero power of two\n", stderr);
        return EXIT_FAILURE;
    }

    mask_checksum = run_mask(capacity, mask, &mask_ns);
    modulo_checksum = run_modulo(capacity, &modulo_ns);
    if (mask_checksum != modulo_checksum) {
        fprintf(stderr,
                "bench_wrap: checksums differ: mask %llu, modulo %llu\n",
                mask_checksum, modulo_checksum);
        return EXIT_FAILURE;
    }

    printf("100,000,000 push/pop pairs, capacity %zu\n", capacity);
    puts("indexing  time_ms  ns_per_pair");
    printf("%-8s  %7.1f  %11.2f\n", "mask", mask_ns / 1000000.0,
           mask_ns / (double)PAIRS);
    printf("%-8s  %7.1f  %11.2f\n", "modulo", modulo_ns / 1000000.0,
           modulo_ns / (double)PAIRS);
    return EXIT_SUCCESS;
}
