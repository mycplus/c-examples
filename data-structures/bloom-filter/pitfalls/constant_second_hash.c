/* constant_second_hash.c - the bug: the second hash is the constant 1 instead
 * of the mixed value, so the k indexes of a key are adjacent bits.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic constant_second_hash.c -o
 *        constant_second_hash -lm
 *
 * Double hashing assumes the k indexes of a key land in unrelated places. With
 * h2 = 1 they are the run (h1 + i) % m, i = 0..k-1: six adjacent bits for this
 * filter. Inserting still sets about the same number of bits as the contract
 * hash does, so the set-bit count looks healthy, but the set bits are grouped
 * into runs. A random six-bit query window that lands inside a run sees every
 * bit set, and the measured false-positive rate is an order of magnitude above
 * (1 - e^(-k n / m))^k. The same experiment then runs with the mixed h2 to show
 * the rate the formula predicts.
 */
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    INSERTED = 100000,
    QUERIED = 100000,
    BITS_PER_KEY = 8,
    HASHES = 6,
    ABSENT_FIRST = 1000000,
    CONSTANT_SECOND_HASH = 1
};

static uint64_t mix(uint64_t value)
{
    value ^= value >> 30;
    value *= UINT64_C(0xBF58476D1CE4E5B9);
    value ^= value >> 27;
    value *= UINT64_C(0x94D049BB133111EB);
    value ^= value >> 31;
    return value;
}

typedef struct {
    unsigned char *bits;
    size_t         bit_count;
    size_t         set_bits;
} PitfallFilter;

static bool filter_init(PitfallFilter *filter, size_t bits)
{
    filter->bits = calloc((bits + 7) / 8, sizeof *filter->bits);
    filter->bit_count = bits;
    filter->set_bits = 0;
    return filter->bits != NULL;
}

static void filter_free(PitfallFilter *filter)
{
    free(filter->bits);
    filter->bits = NULL;
    filter->bit_count = 0;
    filter->set_bits = 0;
}

static bool filter_get(const PitfallFilter *filter, size_t index)
{
    return (filter->bits[index / 8] & (unsigned char)(1u << (index % 8))) != 0u;
}

static void filter_set(PitfallFilter *filter, size_t index)
{
    unsigned char *byte = &filter->bits[index / 8];
    unsigned char mask = (unsigned char)(1u << (index % 8));

    if ((*byte & mask) == 0u) {
        *byte |= mask;
        filter->set_bits++;
    }
}

/* The index sequence for one mode. With constant_second set, h2 is the
 * constant 1, so consecutive hashes name consecutive bits. */
static size_t filter_index(const PitfallFilter *filter, int key, size_t i,
                           bool constant_second)
{
    uint64_t h1 = mix((uint64_t)key ^ UINT64_C(0x9E3779B97F4A7C15));
    uint64_t h2 = constant_second
                      ? (uint64_t)CONSTANT_SECOND_HASH
                      : mix((uint64_t)key ^ UINT64_C(0xBF58476D1CE4E5B9)) |
                            UINT64_C(1);

    return (size_t)((h1 + (uint64_t)i * h2) % (uint64_t)filter->bit_count);
}

static void filter_insert(PitfallFilter *filter, int key, bool constant_second)
{
    size_t i;

    for (i = 0; i < HASHES; ++i)
        filter_set(filter, filter_index(filter, key, i, constant_second));
}

static bool filter_contains(const PitfallFilter *filter, int key,
                            bool constant_second)
{
    size_t i;

    for (i = 0; i < HASHES; ++i) {
        if (!filter_get(filter, filter_index(filter, key, i, constant_second)))
            return false;
    }
    return true;
}

/* Builds one filter, inserts the N keys, queries the Q absent keys and prints
 * the set-bit count, the measured rate, the formula and the ratio. */
static bool run(const char *label, bool constant_second)
{
    PitfallFilter filter;
    size_t bit_count = (size_t)BITS_PER_KEY * (size_t)INSERTED;
    size_t false_positives = 0;
    size_t query;
    double measured;
    double theory;
    double ratio;
    int key;

    if (!filter_init(&filter, bit_count)) {
        fputs("constant_second_hash: out of memory\n", stderr);
        return false;
    }
    for (key = 0; key < INSERTED; ++key)
        filter_insert(&filter, key, constant_second);
    for (query = 0; query < (size_t)QUERIED; ++query) {
        if (filter_contains(&filter, ABSENT_FIRST + (int)query,
                            constant_second))
            false_positives++;
    }
    measured = (double)false_positives / (double)QUERIED;
    theory = pow(1.0 - exp(-((double)HASHES * (double)INSERTED) /
                           (double)bit_count),
                 (double)HASHES);
    ratio = measured / theory;
    printf("%s set bits %zu, measured %.6f, formula %.6f, ratio %.3f\n",
           label, filter.set_bits, measured, theory, ratio);
    filter_free(&filter);
    return true;
}

int main(void)
{
    puts("constant_second_hash: h2 = 1, so the k indexes are adjacent bits");
    puts("N=100000 inserted, Q=100000 absent queries, bits/key 8, k 6");
    if (!run("constant h2:", true) || !run("mixed h2:", false))
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
