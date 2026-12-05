/* csc_column_as_row.c - the bug: the CSC product writes y[col] instead of
 * y[row_idx[at]], so every column's contributions land in the column's own
 * output slot.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic csc_column_as_row.c -o
 *        csc_column_as_row
 *
 * The 4x4 demo matrix has (0,0)=1.5, (0,3)=5.5, (1,1)=2.5, (2,2)=3.5 and
 * (3,3)=4.5. Its CSC arrays are col_ptr 0 1 2 3 5, row_idx 0 1 2 0 3 and the
 * values in that order. The correct product adds every stored value times x to
 * the output of its row, giving y = 7.0, 2.5, 3.5, 4.5 with x all ones. The
 * buggy product adds to the output of the current column instead, so the 5.5
 * of row 0 lands in y[3] and row 0 loses it: the wrong y is 1.5, 2.5, 3.5,
 * 10.0. The correct product runs afterwards and prints the expected y.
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

/* Builds the CSC arrays of the demo matrix. */
static void build_csc(int *col_ptr, int *row_idx, double *val)
{
    int counts[N] = {0};
    int next[N];
    int index;

    for (index = 0; index < NNZ; ++index)
        counts[COO_COL[index]]++;
    col_ptr[0] = 0;
    for (index = 0; index < N; ++index)
        col_ptr[index + 1] = col_ptr[index] + counts[index];
    for (index = 0; index < N; ++index)
        next[index] = col_ptr[index];
    for (index = 0; index < NNZ; ++index) {
        int at = next[COO_COL[index]]++;

        val[at] = COO_VAL[index];
        row_idx[at] = COO_ROW[index];
    }
}

/* The bug: the contribution is written to y[col], the output slot of the
 * column being scanned, not to y[row_idx[at]], the slot of the stored row. */
static void spmv_column_as_row(const double *val, const int *row_idx,
                               const int *col_ptr, const double *x, double *y)
{
    int col;

    for (col = 0; col < N; ++col)
        y[col] = 0.0;
    for (col = 0; col < N; ++col) {
        int at;

        for (at = col_ptr[col]; at < col_ptr[col + 1]; ++at)
            y[col] += val[at] * x[row_idx[at]];
    }
}

/* The same product writing each contribution to its stored row. */
static void spmv_correct(const double *val, const int *row_idx,
                         const int *col_ptr, const double *x, double *y)
{
    int col;

    for (col = 0; col < N; ++col)
        y[col] = 0.0;
    for (col = 0; col < N; ++col) {
        int at;

        for (at = col_ptr[col]; at < col_ptr[col + 1]; ++at)
            y[row_idx[at]] += val[at] * x[col];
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
    int col_ptr[N + 1];
    int row_idx[NNZ];
    double val[NNZ];
    double x[N] = {1.0, 1.0, 1.0, 1.0};
    double wrong[N];
    double correct[N];

    build_csc(col_ptr, row_idx, val);
    spmv_column_as_row(val, row_idx, col_ptr, x, wrong);
    spmv_correct(val, row_idx, col_ptr, x, correct);
    puts("csc_column_as_row: the CSC product writes y[col] instead of "
         "y[row_idx[at]]");
    print_y("wrong y:", wrong);
    print_y("correct y:", correct);
    return 0;
}
