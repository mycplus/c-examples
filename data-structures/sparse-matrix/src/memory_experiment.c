/* memory_experiment.c - the bytes the three sparse formats and the dense array
 * need at 1, 10 and 50 percent density.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic memory_experiment.c -o
 *        memory_experiment
 *
 * n = 1024, so n * n = 1,048,576 cells and a dense double array is 8,388,608
 * bytes. For each density the target is round(permille / 1000 * n * n):
 * 10,486 entries at 1 percent, 104,858 at 10 percent and 524,288 at 50
 * percent. Unique coordinates are sampled with the seeded xorshift64 generator
 * from a bitmap of n * n bits: a draw whose bit is already set is skipped, so
 * the coordinate list has exactly the target count and no repeats. Every entry
 * then takes a value from the same generator, the triplet list is built into
 * the COO form, and the CSR and CSC forms are converted from it. The same
 * matrix feeds all three sparse formats.
 *
 * The generator block below is identical to the one in src/spmv_experiment.c,
 * so the two experiments build the same matrix at each density.
 *
 * The byte columns come from the coo_bytes, csr_bytes, csc_bytes and
 * dense_bytes helpers of the article's implementation, and the program checks
 * each count against its formula before the row is printed, so the table
 * arithmetic is asserted rather than printed from an unchecked formula. The
 * ratio column is csr_bytes / dense_bytes with three decimals. Nothing here
 * reads a clock, so the table is deterministic on every platform.
 *
 * The table is:
 *
 *   matrix 1024x1024, entries 1048576, dense bytes 8388608
 *   density  nnz      dense_bytes  coo_bytes  csr_bytes  csc_bytes  csr_vs_dense
 *   1%       10486    8388608      167776     129932     129932     0.015
 *   10%      104858   8388608      1677728    1262396    1262396    0.150
 *   50%      524288   8388608      8388608    6295556    6295556    0.750
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define main sparse_matrix_demo_main
#include "sparse_matrix.c"
#undef main

enum {
    N = 1024,
    CELLS = N * N,
    VALUE_RANGE = 2001,
    VALUE_OFFSET = 1000
};

/* One row of the table: its label and its density in permille, so the target
 * count is integer arithmetic and the same on every platform. */
typedef struct {
    const char *label;
    int         permille;
} Density;

static const Density DENSITIES[] = {
    { "1%", 10 },
    { "10%", 100 },
    { "50%", 500 }
};

#define DENSITY_ROWS ((int)(sizeof DENSITIES / sizeof DENSITIES[0]))

/* The xorshift64 state, seeded with the value the shared contract fixes. */
static uint64_t rng_state = UINT64_C(88172645463325252);

static uint64_t next_random(void)
{
    uint64_t value = rng_state;

    value ^= value << 13;
    value ^= value >> 7;
    value ^= value << 17;
    rng_state = value;
    return value;
}

/* round(permille / 1000 * n * n) in integer arithmetic. */
static int target_count(int permille)
{
    return (int)(((size_t)CELLS * (size_t)permille + 500) / 1000);
}

/* Samples count unique cells of the n * n grid, in generation order, and gives
 * every one a value from the deterministic sequence. The bitmap of n * n bits
 * is the only scratch space; it is freed before the values are drawn. */
static bool generate_triplets(Triple *triplets, int count)
{
    size_t cells = (size_t)CELLS;
    unsigned char *seen = calloc((cells + 7) / 8, sizeof *seen);
    int filled = 0;
    int index;

    if (seen == NULL)
        return false;
    rng_state = UINT64_C(88172645463325252);
    while (filled < count) {
        size_t cell = (size_t)(next_random() % (uint64_t)cells);
        unsigned char mask = (unsigned char)(1u << (cell % 8));

        if ((seen[cell / 8] & mask) != 0u)
            continue;
        seen[cell / 8] |= mask;
        triplets[filled].row = (int)(cell / (size_t)N);
        triplets[filled].col = (int)(cell % (size_t)N);
        filled++;
    }
    free(seen);
    for (index = 0; index < count; ++index) {
        int draw = (int)(next_random() % (uint64_t)VALUE_RANGE);

        triplets[index].value = (double)(draw - VALUE_OFFSET) / 100.0;
    }
    return true;
}

static void fail(const char *what)
{
    fprintf(stderr, "memory_experiment: %s\n", what);
    exit(EXIT_FAILURE);
}

/* Builds the matrix of one density, prints its byte row and frees everything. */
static void run_row(const Density *density)
{
    int count = target_count(density->permille);
    Triple *triplets = malloc((size_t)count * sizeof *triplets);
    Coo coo;
    Csr csr;
    Csc csc;
    size_t dense_size;
    size_t coo_size;
    size_t csr_size;
    size_t csc_size;
    double ratio;

    if (triplets == NULL)
        fail("out of memory for the triplet list");
    if (!generate_triplets(triplets, count))
        fail("out of memory for the coordinate bitmap");
    if (!coo_build(&coo, N, triplets, count))
        fail("the COO build failed");
    free(triplets);
    if (!coo_to_csr(&coo, &csr))
        fail("the COO to CSR conversion failed");
    if (!coo_to_csc(&coo, &csc))
        fail("the COO to CSC conversion failed");
    if (coo.nnz != count || csr.nnz != count || csc.nnz != count)
        fail("the sampled coordinates were not unique");

    dense_size = dense_bytes(N);
    coo_size = coo_bytes(&coo);
    csr_size = csr_bytes(&csr);
    csc_size = csc_bytes(&csc);
    if (dense_size != (size_t)N * (size_t)N * sizeof(double) ||
        coo_size != (size_t)coo.nnz * (2 * sizeof(int) + sizeof(double)) ||
        csr_size != (size_t)csr.nnz * (sizeof(double) + sizeof(int)) +
                        ((size_t)N + 1) * sizeof(int) ||
        csc_size != (size_t)csc.nnz * (sizeof(double) + sizeof(int)) +
                        ((size_t)N + 1) * sizeof(int))
        fail("a byte count disagrees with the array arithmetic");
    if (csr_size >= dense_size && density->permille <= 100)
        fail("CSR is not smaller than dense at 1 or 10 percent density");

    ratio = (double)csr_size / (double)dense_size;
    printf("%-9s%-9d%-13zu%-11zu%-11zu%-11zu%.3f\n", density->label, count,
           dense_size, coo_size, csr_size, csc_size, ratio);

    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);
}

int main(void)
{
    int row;

    printf("matrix %dx%d, entries %d, dense bytes %zu\n", N, N, CELLS,
           dense_bytes(N));
    printf("%-9s%-9s%-13s%-11s%-11s%-11s%s\n", "density", "nnz", "dense_bytes",
           "coo_bytes", "csr_bytes", "csc_bytes", "csr_vs_dense");
    for (row = 0; row < DENSITY_ROWS; ++row)
        run_row(&DENSITIES[row]);
    return EXIT_SUCCESS;
}
