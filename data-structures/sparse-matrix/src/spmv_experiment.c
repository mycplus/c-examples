/* spmv_experiment.c - the matrix-vector product time of dense, COO, CSR and
 * CSC at 1, 10 and 50 percent density.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic spmv_experiment.c -o
 *        spmv_experiment
 *
 * The matrix at each density is the one src/memory_experiment.c builds: n =
 * 1024, round(permille / 1000 * n * n) unique coordinates sampled from a
 * bitmap with the seeded xorshift64 generator, then a value from the same
 * generator. The generator block below is identical to the one in
 * src/memory_experiment.c, so both experiments build the same matrix.
 *
 * The input vector is x[i] = (i % 7 - 3) * 0.5. For each density the program
 * computes y = A x once in each format and checks every result against the
 * dense product before timing, then times RUNS = 100 products per format with
 * timespec_get and prints the total milliseconds. The columns are the wall
 * clock time of the four loops, and csr_speedup is dense_ms / csr_ms with two
 * decimals. The maximum absolute difference of the sparse results from the
 * dense one prints after the table with six decimals; it is zero for COO and
 * CSR, which sum a row in the same column order as the dense loop, and at most
 * one rounding step for CSC, which sums a column at a time.
 *
 * Times vary between runs and machines; the deterministic columns are density
 * and nnz, and the difference line is deterministic too. The program fails
 * (stderr, exit 1) if a sparse product disagrees with the dense one by more
 * than 1e-9, so a timed format is also a checked format.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define main sparse_matrix_demo_main
#include "sparse_matrix.c"
#undef main

enum {
    N = 1024,
    CELLS = N * N,
    VALUE_RANGE = 2001,
    VALUE_OFFSET = 1000,
    RUNS = 100
};

/* A sparse product may differ from the dense one by rounding only. */
#define DIFFERENCE_LIMIT 1e-9

/* One row of the table: its label and its density in permille. */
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
 * every one a value from the deterministic sequence. */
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

/* Wall clock milliseconds from the C11 timespec_get clock. */
static double now_ms(void)
{
    struct timespec stamp;

    if (timespec_get(&stamp, TIME_UTC) != TIME_UTC)
        return 0.0;
    return (double)stamp.tv_sec * 1000.0 + (double)stamp.tv_nsec / 1000000.0;
}

/* Keeps the timed results alive: the compiler may not drop a product whose
 * output is only summed into this sink. The value is not printed. */
static volatile double result_sink;

static double checksum(const double *values)
{
    double total = 0.0;
    int index;

    for (index = 0; index < N; ++index)
        total += values[index];
    return total;
}

static void fail(const char *what)
{
    fprintf(stderr, "spmv_experiment: %s\n", what);
    exit(EXIT_FAILURE);
}

/* Times one product format and returns the total milliseconds of RUNS runs. */
static double time_products(int format, const Coo *coo, const Csr *csr,
                            const Csc *csc, const double *dense,
                            const double *x, double *y)
{
    double started;
    double elapsed;
    int run;

    started = now_ms();
    for (run = 0; run < RUNS; ++run) {
        switch (format) {
        case 0:
            spmv_dense(dense, N, x, y);
            break;
        case 1:
            spmv_coo(coo, x, y);
            break;
        case 2:
            spmv_csr(csr, x, y);
            break;
        default:
            spmv_csc(csc, x, y);
            break;
        }
    }
    elapsed = now_ms() - started;
    return elapsed;
}

/* Builds the matrix of one density, checks and times all four products, and
 * prints the table row. differences_out receives the largest sparse result
 * difference from the dense product for the line printed after the table. */
static void run_row(const Density *density, double *differences_out)
{
    int count = target_count(density->permille);
    Triple *triplets = malloc((size_t)count * sizeof *triplets);
    double *dense = malloc((size_t)CELLS * sizeof *dense);
    double *x = malloc((size_t)N * sizeof *x);
    double *y_dense = malloc((size_t)N * sizeof *y_dense);
    double *y_coo = malloc((size_t)N * sizeof *y_coo);
    double *y_csr = malloc((size_t)N * sizeof *y_csr);
    double *y_csc = malloc((size_t)N * sizeof *y_csc);
    Coo coo;
    Csr csr;
    Csc csc;
    double dense_ms;
    double coo_ms;
    double csr_ms;
    double csc_ms;
    double speedup;
    double difference;
    int index;

    if (triplets == NULL || dense == NULL || x == NULL || y_dense == NULL ||
        y_coo == NULL || y_csr == NULL || y_csc == NULL)
        fail("out of memory for the matrix and the vectors");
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
    coo_to_dense(&coo, dense);
    for (index = 0; index < N; ++index)
        x[index] = (double)(index % 7 - 3) * 0.5;

    /* Check every format against the dense product before timing it. */
    spmv_dense(dense, N, x, y_dense);
    spmv_coo(&coo, x, y_coo);
    spmv_csr(&csr, x, y_csr);
    spmv_csc(&csc, x, y_csc);
    difference = max_abs_diff(y_dense, y_coo, N);
    if (max_abs_diff(y_dense, y_csr, N) > difference)
        difference = max_abs_diff(y_dense, y_csr, N);
    if (max_abs_diff(y_dense, y_csc, N) > difference)
        difference = max_abs_diff(y_dense, y_csc, N);
    if (difference > DIFFERENCE_LIMIT)
        fail("a sparse product disagrees with the dense one");

    dense_ms = time_products(0, &coo, &csr, &csc, dense, x, y_dense);
    coo_ms = time_products(1, &coo, &csr, &csc, dense, x, y_coo);
    csr_ms = time_products(2, &coo, &csr, &csc, dense, x, y_csr);
    csc_ms = time_products(3, &coo, &csr, &csc, dense, x, y_csc);
    result_sink = checksum(y_dense) + checksum(y_coo) + checksum(y_csr) +
                  checksum(y_csc);
    speedup = csr_ms > 0.0 ? dense_ms / csr_ms : 0.0;
    printf("%-9s%-9d%-10.3f%-8.3f%-8.3f%-8.3f%.2f\n", density->label, count,
           dense_ms, coo_ms, csr_ms, csc_ms, speedup);
    *differences_out = difference;

    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);
    free(y_csc);
    free(y_csr);
    free(y_coo);
    free(y_dense);
    free(x);
    free(dense);
}

int main(void)
{
    double differences[DENSITY_ROWS];
    int row;

    puts("matrix 1024x1024, 100 matrix-vector products per format");
    printf("%-9s%-9s%-10s%-8s%-8s%-8s%s\n", "density", "nnz", "dense_ms",
           "coo_ms", "csr_ms", "csc_ms", "csr_speedup");
    for (row = 0; row < DENSITY_ROWS; ++row)
        run_row(&DENSITIES[row], &differences[row]);
    for (row = 0; row < DENSITY_ROWS; ++row)
        printf("max diff vs dense, %s: %.6f\n", DENSITIES[row].label,
               differences[row]);
    return EXIT_SUCCESS;
}
