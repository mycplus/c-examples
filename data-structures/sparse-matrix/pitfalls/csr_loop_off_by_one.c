/* csr_loop_off_by_one.c - the bug: the row loop starts at row_ptr[row] + 1
 * instead of row_ptr[row], so every row loses its first stored entry.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic csr_loop_off_by_one.c -o
 *        csr_loop_off_by_one
 *
 * The 4x4 demo matrix has (0,0)=1.5, (0,3)=5.5, (1,1)=2.5, (2,2)=3.5 and
 * (3,3)=4.5. With x all ones the correct product is 7.0, 2.5, 3.5, 4.5. The
 * buggy row loop begins one slot late in every row slice: row 0 keeps 5.5,
 * rows 1 to 3 keep nothing, so the wrong y is 5.5, 0.0, 0.0, 0.0. The same
 * program runs the correct loop afterwards and prints the expected y.
 */
#include <stddef.h>
#include <stdio.h>

enum {
    N = 4,
    NNZ = 5
};

static const int COO_ROW[NNZ] = {0, 0, 1, 2, 3};
static const int COO_COL[NNZ] = {0, 3, 1, 2, 3};
static const double COO_VAL[NNZ] = {1.5, 5.5, 2.5, 3.5, 4.5};

/* Builds the CSR arrays of the demo matrix. */
static void build_csr(int *row_ptr, int *col_idx, double *val)
{
    int counts[N] = {0};
    int next[N];
    int index;

    for (index = 0; index < NNZ; ++index)
        counts[COO_ROW[index]]++;
    row_ptr[0] = 0;
    for (index = 0; index < N; ++index)
        row_ptr[index + 1] = row_ptr[index] + counts[index];
    for (index = 0; index < N; ++index)
        next[index] = row_ptr[index];
    for (index = 0; index < NNZ; ++index) {
        int at = next[COO_ROW[index]]++;

        val[at] = COO_VAL[index];
        col_idx[at] = COO_COL[index];
    }
}

/* The bug: the row slice starts one entry after its true start. */
static void spmv_off_by_one(const double *val, const int *col_idx,
                            const int *row_ptr, const double *x, double *y)
{
    int row;

    for (row = 0; row < N; ++row) {
        double sum = 0.0;
        int at;

        for (at = row_ptr[row] + 1; at < row_ptr[row + 1]; ++at)
            sum += val[at] * x[col_idx[at]];
        y[row] = sum;
    }
}

/* The same product with the row slice starting at row_ptr[row]. */
static void spmv_correct(const double *val, const int *col_idx,
                         const int *row_ptr, const double *x, double *y)
{
    int row;

    for (row = 0; row < N; ++row) {
        double sum = 0.0;
        int at;

        for (at = row_ptr[row]; at < row_ptr[row + 1]; ++at)
            sum += val[at] * x[col_idx[at]];
        y[row] = sum;
    }
}

static void print_y(const char *label, const double *y)
{
    int index;

    printf("%s", label);
    for (index = 0; index < N; ++index)
        printf(" %.2f", y[index]);
    putchar('\n');
}

int main(void)
{
    int row_ptr[N + 1];
    int col_idx[NNZ];
    double val[NNZ];
    double x[N] = {1.0, 1.0, 1.0, 1.0};
    double wrong[N];
    double correct[N];

    build_csr(row_ptr, col_idx, val);
    spmv_off_by_one(val, col_idx, row_ptr, x, wrong);
    spmv_correct(val, col_idx, row_ptr, x, correct);
    puts("csr_loop_off_by_one: the row loop starts at row_ptr[row] + 1");
    print_y("wrong y:", wrong);
    print_y("correct y:", correct);
    return 0;
}
