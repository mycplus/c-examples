/* dense_column_major_index.c - the bug: the dense baseline indexes
 * a[col * n + row] instead of a[row * n + col], so it multiplies by the
 * transpose of the matrix.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic dense_column_major_index.c -o
 *        dense_column_major_index
 *
 * The 4x4 demo matrix has (0,0)=1.5, (0,3)=5.5, (1,1)=2.5, (2,2)=3.5 and
 * (3,3)=4.5, stored row-major at row * 4 + col. The correct product with x all
 * ones is 7.0, 2.5, 3.5, 4.5. Reading a[col * 4 + row] instead visits the
 * matrix column by column, which is A transposed: with x all ones the wrong y
 * is the column sum vector, 1.5, 2.5, 3.5, 10.0. The same program runs the
 * row-major product afterwards and prints the expected y.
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

/* The row-major dense array of the demo matrix. */
static void build_dense(double *dense)
{
    int index;

    for (index = 0; index < N * N; ++index)
        dense[index] = 0.0;
    for (index = 0; index < NNZ; ++index)
        dense[COO_ROW[index] * N + COO_COL[index]] = COO_VAL[index];
}

/* The bug: the cell of row and column is read at col * n + row. */
static void spmv_column_major(const double *dense, const double *x, double *y)
{
    int row;

    for (row = 0; row < N; ++row) {
        double sum = 0.0;
        int col;

        for (col = 0; col < N; ++col)
            sum += dense[col * N + row] * x[col];
        y[row] = sum;
    }
}

/* The same product reading the cell at row * n + col. */
static void spmv_row_major(const double *dense, const double *x, double *y)
{
    int row;

    for (row = 0; row < N; ++row) {
        double sum = 0.0;
        int col;

        for (col = 0; col < N; ++col)
            sum += dense[row * N + col] * x[col];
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
    double dense[N * N];
    double x[N] = {1.0, 1.0, 1.0, 1.0};
    double wrong[N];
    double correct[N];

    build_dense(dense);
    spmv_column_major(dense, x, wrong);
    spmv_row_major(dense, x, correct);
    puts("dense_column_major_index: the dense baseline indexes a[col * n + row]");
    print_y("wrong y:", wrong);
    print_y("row-major y:", correct);
    return 0;
}
