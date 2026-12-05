/* coo_duplicates_not_summed.c - the bug: the builder copies the triplets
 * straight into the COO arrays, so a repeated coordinate stays a second entry
 * instead of being summed into one.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic coo_duplicates_not_summed.c -o
 *        coo_duplicates_not_summed
 *
 * The triplet list has the cell (0,0) twice, with values 0.5 and 1.0. The
 * contract says the builder sums them, so the cell is 1.5, the matrix is the
 * 4x4 demo matrix with 5 entries, and y = A x with x all ones is 7.0, 2.5,
 * 3.5, 4.5. The buggy builder keeps the repeat (6 entries, cell (0,0) counted
 * twice) and does not sort. The program turns each COO list into a dense matrix
 * with one stored value per coordinate, so for the repeated cell the second
 * value overwrites the first: the wrong y is 6.5, 2.5, 3.5, 4.5.
 */
#include <stddef.h>
#include <stdio.h>

enum {
    N = 4,
    TRIPLET_COUNT = 6,
    CORRECT_NNZ = 5
};

/* A minimal triplet list: the repeated (0,0) is the only duplicate. */
typedef struct {
    int    row;
    int    col;
    double value;
} Triple;

static const Triple TRIPLETS[TRIPLET_COUNT] = {
    {0, 0, 0.5},
    {0, 3, 5.5},
    {1, 1, 2.5},
    {0, 0, 1.0},
    {2, 2, 3.5},
    {3, 3, 4.5}
};

/* The bug: every triplet becomes its own entry, in input order, with no sort
 * and no summing. */
static int build_coo_buggy(int *row, int *col, double *val)
{
    int index;

    for (index = 0; index < TRIPLET_COUNT; ++index) {
        row[index] = TRIPLETS[index].row;
        col[index] = TRIPLETS[index].col;
        val[index] = TRIPLETS[index].value;
    }
    return TRIPLET_COUNT;
}

/* The contract: sort by (row, col) and sum equal coordinates. The list is
 * small enough for an insertion sort. */
static int build_coo_correct(int *row, int *col, double *val)
{
    Triple sorted[TRIPLET_COUNT];
    int nnz = 0;
    int index;
    int at;

    for (index = 0; index < TRIPLET_COUNT; ++index) {
        Triple key = TRIPLETS[index];

        at = index;
        while (at > 0 && (sorted[at - 1].row > key.row ||
                          (sorted[at - 1].row == key.row &&
                           sorted[at - 1].col > key.col))) {
            sorted[at] = sorted[at - 1];
            at--;
        }
        sorted[at] = key;
    }
    for (index = 0; index < TRIPLET_COUNT; ++index) {
        if (nnz > 0 && row[nnz - 1] == sorted[index].row &&
            col[nnz - 1] == sorted[index].col) {
            val[nnz - 1] += sorted[index].value;
        } else {
            row[nnz] = sorted[index].row;
            col[nnz] = sorted[index].col;
            val[nnz] = sorted[index].value;
            nnz++;
        }
    }
    return nnz;
}

/* A dense matrix built from a COO list: one stored value per coordinate. */
static void coo_to_dense(const int *row, const int *col, const double *val,
                         int nnz, double *dense)
{
    int index;

    for (index = 0; index < N * N; ++index)
        dense[index] = 0.0;
    for (index = 0; index < nnz; ++index)
        dense[row[index] * N + col[index]] = val[index];
}

static void spmv_dense(const double *dense, const double *x, double *y)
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
    int row[TRIPLET_COUNT];
    int col[TRIPLET_COUNT];
    double val[TRIPLET_COUNT];
    double dense[N * N];
    double x[N] = {1.0, 1.0, 1.0, 1.0};
    double wrong[N];
    double expected[N];
    int buggy_nnz;
    int correct_nnz;

    buggy_nnz = build_coo_buggy(row, col, val);
    coo_to_dense(row, col, val, buggy_nnz, dense);
    spmv_dense(dense, x, wrong);
    correct_nnz = build_coo_correct(row, col, val);
    coo_to_dense(row, col, val, correct_nnz, dense);
    spmv_dense(dense, x, expected);
    puts("coo_duplicates_not_summed: the builder keeps the repeated cell (0,0) "
         "as two entries");
    printf("buggy nnz %d, expected nnz %d\n", buggy_nnz, correct_nnz);
    print_y("wrong y:", wrong);
    print_y("expected y:", expected);
    return 0;
}
