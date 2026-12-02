/* fpr_experiment.c - the measured false-positive rate against the formula.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic fpr_experiment.c -o
 *        fpr_experiment -lm
 *
 * For each row the experiment builds a fresh filter with m = bits_per_key *
 * N bits and k hashes, inserts the N = 100,000 keys 0..N-1, then queries the
 * Q = 100,000 absent keys 1,000,000..1,099,999 and counts the false positives.
 * The measured column is that count divided by Q. The theory column is
 * (1 - e^(-k * N / m))^k, the false-positive rate of an ideal filter with the
 * same bit count and hash count. The ratio column is measured / theory.
 *
 * The table has two blocks: bits per key 4, 8, 12 and 16 with the hash count
 * that minimizes the formula, k = round(bits_per_key * ln 2), and bits per key
 * 8 with k = 1..8, the sweep through that optimum: the formula's minimum is at
 * k = 8 ln 2 = 5.545, so the k = 7 and k = 8 rows show the rate rising again.
 * Measured and theory print with six decimals and the ratio with three; the
 * table has twelve data rows.
 *
 * After printing, the experiment checks the sweep shape against the claim the
 * article makes: the false-positive count must fall to its minimum at k = 6
 * and rise at k = 7 and k = 8. The counts are integers, so the check is exact
 * on every platform and stdout is unchanged; a failed check writes to stderr
 * and exits 1.
 *
 * The filter is src/bloom_filter.c with its demo main renamed, so the
 * experiment measures exactly the shipped implementation. Nothing here reads a
 * clock, so the table is deterministic on every platform.
 */
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define main bloom_filter_demo_main
#include "../src/bloom_filter.c"
#undef main

enum {
    INSERTED = 100000,
    QUERIED = 100000,
    ABSENT_FIRST = 1000000,
    BITS_PER_KEY_8 = 8,
    HASHES_OPTIMUM_4 = 3,
    HASHES_OPTIMUM_8 = 6,
    HASHES_OPTIMUM_12 = 8,
    HASHES_OPTIMUM_16 = 11,
    SWEEP_FIRST_ROW = 4,
    SWEEP_ROWS = 8,
    SWEEP_MINIMUM_ROW = 5
};

typedef struct {
    int bits_per_key;
    int hashes;
} Row;

static const Row ROWS[] = {
    {4, HASHES_OPTIMUM_4},
    {BITS_PER_KEY_8, HASHES_OPTIMUM_8},
    {12, HASHES_OPTIMUM_12},
    {16, HASHES_OPTIMUM_16},
    {BITS_PER_KEY_8, 1},
    {BITS_PER_KEY_8, 2},
    {BITS_PER_KEY_8, 3},
    {BITS_PER_KEY_8, 4},
    {BITS_PER_KEY_8, 5},
    {BITS_PER_KEY_8, 6},
    {BITS_PER_KEY_8, 7},
    {BITS_PER_KEY_8, 8}
};

/* One row: a fresh filter, N inserts, Q queries, the measured rate and the
 * theoretical one. The theory expression is fixed so the C and C++ tables are
 * byte-identical: pow(1 - exp(-(double)k * (double)N / (double)m), k). The
 * false-positive count is reported back for the sweep check. */
static bool run_row(const Row *row, size_t *false_positives_out)
{
    BloomFilter filter;
    size_t bit_count = (size_t)row->bits_per_key * (size_t)INSERTED;
    size_t false_positives = 0;
    size_t query;
    double measured;
    double theory;
    double ratio;
    int key;

    if (!bf_init(&filter, bit_count, (size_t)row->hashes)) {
        fputs("fpr_experiment: out of memory\n", stderr);
        return false;
    }
    for (key = 0; key < INSERTED; ++key)
        bf_insert(&filter, key);
    for (query = 0; query < (size_t)QUERIED; ++query) {
        if (bf_contains(&filter, ABSENT_FIRST + (int)query))
            false_positives++;
    }
    measured = (double)false_positives / (double)QUERIED;
    theory = pow(1.0 - exp(-((double)row->hashes * (double)INSERTED) /
                           (double)bit_count),
                 (double)row->hashes);
    ratio = measured / theory;
    printf("%-10d%-4d%-10.6f%-10.6f%.3f\n", row->bits_per_key, row->hashes,
           measured, theory, ratio);
    bf_free(&filter);
    *false_positives_out = false_positives;
    return true;
}

/* The sweep must fall to its minimum at k = 6 and rise again at k = 7 and
 * k = 8. With integer counts the comparison is exact, so the same answer comes
 * back on every platform. */
static bool sweep_rises_past_minimum(const size_t *counts)
{
    size_t minimum = 0;
    size_t i;

    for (i = 1; i < (size_t)SWEEP_ROWS; ++i) {
        if (counts[i] < counts[minimum])
            minimum = i;
    }
    if (minimum != (size_t)SWEEP_MINIMUM_ROW)
        return false;
    if (counts[0] <= counts[minimum])
        return false;
    if (counts[SWEEP_ROWS - 1] <= counts[minimum])
        return false;
    return true;
}

int main(void)
{
    size_t sweep_counts[SWEEP_ROWS] = {0};
    size_t sweep_filled = 0;
    size_t row;

    puts("false positives: N=100000 inserted, Q=100000 absent queries");
    printf("%-10s%-4s%-10s%-10s%s\n", "bits/key", "k", "measured", "theory",
           "ratio");
    for (row = 0; row < sizeof ROWS / sizeof ROWS[0]; ++row) {
        size_t false_positives = 0;

        if (!run_row(&ROWS[row], &false_positives))
            return EXIT_FAILURE;
        if (row >= (size_t)SWEEP_FIRST_ROW) {
            if (sweep_filled < (size_t)SWEEP_ROWS)
                sweep_counts[sweep_filled] = false_positives;
            sweep_filled++;
        }
    }
    if (sweep_filled != (size_t)SWEEP_ROWS ||
        !sweep_rises_past_minimum(sweep_counts)) {
        fputs("fpr_experiment: the k sweep does not rise past its minimum\n",
              stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
