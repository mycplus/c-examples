/* sparse_matrix.c - one double sparse matrix in coordinate, compressed sparse
 * row and compressed sparse column form, the conversions between them, and the
 * four matrix-vector products.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic sparse_matrix.c -o sparse_matrix
 *
 * A matrix is square: n rows and n columns, with double values. Only the
 * nonzeros are stored. The four representations of the same logical matrix are
 *
 *   COO   int *row, int *col, double *val, nnz; entries sorted by (row, col)
 *         and duplicates summed, so a coordinate appears at most once.
 *   CSR   double *val, int *col_idx, int *row_ptr with n + 1 entries; row r is
 *         the slice val[row_ptr[r] .. row_ptr[r + 1] - 1], columns ascending.
 *   CSC   double *val, int *row_idx, int *col_ptr with n + 1 entries; column c
 *         is the slice val[col_ptr[c] .. col_ptr[c + 1] - 1].
 *   dense double *a with a[row * n + col], n * n entries including zeros.
 *
 * The builder takes a triplet list, which may repeat a coordinate: the values
 * of a repeated coordinate are added and the result is one COO entry. The
 * conversions copy a COO matrix into CSR and CSC, and coo_to_dense fills a
 * dense array. The four spmv functions compute y = A x; each zeroes y first,
 * so the caller passes only the output array.
 *
 * The byte helpers report the bytes the arrays of a representation need:
 *
 *   COO    16 * nnz                       = 2 * sizeof(int) + sizeof(double)
 *   CSR    12 * nnz + 4 * (n + 1)         = sizeof(double) + sizeof(int)
 *   CSC    the same as CSR                       for the values and indexes,
 *   dense  8 * n * n                             plus one int per row or col
 *
 * with the sizes of int and double on the platform. On the 64-bit platforms
 * the article uses, int is 4 bytes and double is 8, so the numbers above hold.
 * coo_to_csr and coo_to_csc expect the COO entries sorted by row and pay no
 * sort of their own; coo_build produces that order.
 *
 * The demo main prints the thirteen-line contract the article checks byte for
 * byte. The 4x4 matrix has entries (0,0)=1.5, (0,3)=5.5, (1,1)=2.5,
 * (2,2)=3.5 and (3,3)=4.5, and the triplet list hands them to the builder out
 * of order to show the sort:
 *
 *   sparse matrix: COO, CSR and CSC
 *   matrix 4x4, nnz 5
 *   COO rows: 0 0 1 2 3
 *   COO cols: 0 3 1 2 3
 *   COO vals: 1.50 5.50 2.50 3.50 4.50
 *   CSR row_ptr: 0 2 3 4 5
 *   CSR col_idx: 0 3 1 2 3
 *   CSR values: 1.50 5.50 2.50 3.50 4.50
 *   CSC col_ptr: 0 1 2 3 5
 *   CSC row_idx: 0 1 2 0 3
 *   CSC values: 1.50 2.50 3.50 5.50 4.50
 *   y = A*x, x all ones: 7.00 2.50 3.50 4.50
 *   max diff dense vs COO/CSR/CSC: 0.000000
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One (row, col, value) entry of the triplet list the builder takes. */
typedef struct {
    int    row;
    int    col;
    double value;
} Triple;

/* Coordinate list: entries sorted by (row, col), duplicates summed. */
typedef struct {
    int     n;
    int     nnz;
    int    *row;
    int    *col;
    double *val;
} Coo;

/* Compressed sparse row: row r is val[row_ptr[r] .. row_ptr[r + 1] - 1]. */
typedef struct {
    int     n;
    int     nnz;
    double *val;
    int    *col_idx;
    int    *row_ptr;
} Csr;

/* Compressed sparse column: column c is val[col_ptr[c] .. col_ptr[c + 1] - 1]. */
typedef struct {
    int     n;
    int     nnz;
    double *val;
    int    *row_idx;
    int    *col_ptr;
} Csc;

/* The public contract, declared first so the definitions below can call each
 * other in any order. */
bool coo_build(Coo *coo, int n, const Triple *triplets, int count);
void coo_free(Coo *coo);
bool coo_to_csr(const Coo *coo, Csr *csr);
void csr_free(Csr *csr);
bool coo_to_csc(const Coo *coo, Csc *csc);
void csc_free(Csc *csc);
void coo_to_dense(const Coo *coo, double *dense);
void spmv_dense(const double *a, int n, const double *x, double *y);
void spmv_coo(const Coo *coo, const double *x, double *y);
void spmv_csr(const Csr *csr, const double *x, double *y);
void spmv_csc(const Csc *csc, const double *x, double *y);
size_t coo_bytes(const Coo *coo);
size_t csr_bytes(const Csr *csr);
size_t csc_bytes(const Csc *csc);
size_t dense_bytes(int n);
double max_abs_diff(const double *a, const double *b, int n);

/* Sorts the triplets by row and then by column. Coordinates that compare equal
 * are summed in the order the sort leaves them; the tests use values whose sum
 * is exact in any order. */
static int compare_triples(const void *left, const void *right)
{
    const Triple *a = left;
    const Triple *b = right;

    if (a->row != b->row)
        return a->row < b->row ? -1 : 1;
    if (a->col != b->col)
        return a->col < b->col ? -1 : 1;
    return 0;
}

/* Shrinks one allocation from count entries to nnz entries after duplicates
 * were summed away. A failed realloc keeps the larger block, which is still
 * valid; only its size is larger than the formula. A zero size frees. */
static void *shrink_block(void *block, size_t bytes)
{
    void *smaller;

    if (bytes == 0) {
        free(block);
        return NULL;
    }
    smaller = realloc(block, bytes);
    return smaller == NULL ? block : smaller;
}

/* Zeroes a representation so the free functions accept it. */
static void coo_clear(Coo *coo)
{
    coo->n = 0;
    coo->nnz = 0;
    coo->row = NULL;
    coo->col = NULL;
    coo->val = NULL;
}

static void csr_clear(Csr *csr)
{
    csr->n = 0;
    csr->nnz = 0;
    csr->val = NULL;
    csr->col_idx = NULL;
    csr->row_ptr = NULL;
}

static void csc_clear(Csc *csc)
{
    csc->n = 0;
    csc->nnz = 0;
    csc->val = NULL;
    csc->row_idx = NULL;
    csc->col_ptr = NULL;
}

/* Builds a COO matrix of order n from count triplets. A repeated coordinate
 * has its values added and becomes one entry, and the entries are sorted by
 * row and then column. An invalid coordinate, a count below zero and an order
 * below one all fail, and the matrix is left zeroed on failure. */
bool coo_build(Coo *coo, int n, const Triple *triplets, int count)
{
    Triple *sorted = NULL;
    int index;
    int nnz;

    if (coo == NULL)
        return false;
    coo_clear(coo);
    if (n <= 0 || count < 0 || (count > 0 && triplets == NULL))
        return false;
    if (count == 0) {
        coo->n = n;
        return true;
    }
    sorted = malloc((size_t)count * sizeof *sorted);
    coo->row = malloc((size_t)count * sizeof *coo->row);
    coo->col = malloc((size_t)count * sizeof *coo->col);
    coo->val = malloc((size_t)count * sizeof *coo->val);
    if (sorted == NULL || coo->row == NULL || coo->col == NULL ||
        coo->val == NULL) {
        free(sorted);
        coo_free(coo);
        return false;
    }
    memcpy(sorted, triplets, (size_t)count * sizeof *sorted);
    for (index = 0; index < count; ++index) {
        if (sorted[index].row < 0 || sorted[index].row >= n ||
            sorted[index].col < 0 || sorted[index].col >= n) {
            free(sorted);
            coo_free(coo);
            return false;
        }
    }
    qsort(sorted, (size_t)count, sizeof *sorted, compare_triples);
    nnz = 0;
    for (index = 0; index < count; ++index) {
        if (nnz > 0 && coo->row[nnz - 1] == sorted[index].row &&
            coo->col[nnz - 1] == sorted[index].col) {
            coo->val[nnz - 1] += sorted[index].value;
        } else {
            coo->row[nnz] = sorted[index].row;
            coo->col[nnz] = sorted[index].col;
            coo->val[nnz] = sorted[index].value;
            nnz++;
        }
    }
    free(sorted);
    coo->n = n;
    coo->nnz = nnz;
    coo->row = shrink_block(coo->row, (size_t)nnz * sizeof *coo->row);
    coo->col = shrink_block(coo->col, (size_t)nnz * sizeof *coo->col);
    coo->val = shrink_block(coo->val, (size_t)nnz * sizeof *coo->val);
    return true;
}

/* Frees the three COO arrays and leaves a zeroed structure. */
void coo_free(Coo *coo)
{
    if (coo == NULL)
        return;
    free(coo->row);
    free(coo->col);
    free(coo->val);
    coo_clear(coo);
}

/* Copies a COO matrix into CSR. The COO entries are sorted by (row, col), so
 * every row slice comes out with ascending column indexes. */
bool coo_to_csr(const Coo *coo, Csr *csr)
{
    int *next = NULL;
    int row;
    int index;
    int nnz;

    if (coo == NULL || csr == NULL || coo->n <= 0 || coo->nnz < 0)
        return false;
    csr_clear(csr);
    nnz = coo->nnz;
    csr->row_ptr = calloc((size_t)coo->n + 1, sizeof *csr->row_ptr);
    if (nnz > 0) {
        csr->val = malloc((size_t)nnz * sizeof *csr->val);
        csr->col_idx = malloc((size_t)nnz * sizeof *csr->col_idx);
        next = malloc((size_t)coo->n * sizeof *next);
    }
    if (csr->row_ptr == NULL || (nnz > 0 && (csr->val == NULL ||
                                             csr->col_idx == NULL ||
                                             next == NULL))) {
        free(next);
        csr_free(csr);
        return false;
    }
    for (index = 0; index < nnz; ++index)
        csr->row_ptr[coo->row[index] + 1]++;
    for (row = 0; row < coo->n; ++row)
        csr->row_ptr[row + 1] += csr->row_ptr[row];
    if (nnz > 0) {
        memcpy(next, csr->row_ptr, (size_t)coo->n * sizeof *next);
        for (index = 0; index < nnz; ++index) {
            int at = next[coo->row[index]]++;

            csr->val[at] = coo->val[index];
            csr->col_idx[at] = coo->col[index];
        }
        free(next);
    }
    csr->n = coo->n;
    csr->nnz = nnz;
    return true;
}

/* Frees the three CSR arrays and leaves a zeroed structure. */
void csr_free(Csr *csr)
{
    if (csr == NULL)
        return;
    free(csr->val);
    free(csr->col_idx);
    free(csr->row_ptr);
    csr_clear(csr);
}

/* Copies a COO matrix into CSC. The COO scan is in (row, col) order, so the
 * entries of one column are placed in ascending row order. */
bool coo_to_csc(const Coo *coo, Csc *csc)
{
    int *next = NULL;
    int col;
    int index;
    int nnz;

    if (coo == NULL || csc == NULL || coo->n <= 0 || coo->nnz < 0)
        return false;
    csc_clear(csc);
    nnz = coo->nnz;
    csc->col_ptr = calloc((size_t)coo->n + 1, sizeof *csc->col_ptr);
    if (nnz > 0) {
        csc->val = malloc((size_t)nnz * sizeof *csc->val);
        csc->row_idx = malloc((size_t)nnz * sizeof *csc->row_idx);
        next = malloc((size_t)coo->n * sizeof *next);
    }
    if (csc->col_ptr == NULL || (nnz > 0 && (csc->val == NULL ||
                                             csc->row_idx == NULL ||
                                             next == NULL))) {
        free(next);
        csc_free(csc);
        return false;
    }
    for (index = 0; index < nnz; ++index)
        csc->col_ptr[coo->col[index] + 1]++;
    for (col = 0; col < coo->n; ++col)
        csc->col_ptr[col + 1] += csc->col_ptr[col];
    if (nnz > 0) {
        memcpy(next, csc->col_ptr, (size_t)coo->n * sizeof *next);
        for (index = 0; index < nnz; ++index) {
            int at = next[coo->col[index]]++;

            csc->val[at] = coo->val[index];
            csc->row_idx[at] = coo->row[index];
        }
        free(next);
    }
    csc->n = coo->n;
    csc->nnz = nnz;
    return true;
}

/* Frees the three CSC arrays and leaves a zeroed structure. */
void csc_free(Csc *csc)
{
    if (csc == NULL)
        return;
    free(csc->val);
    free(csc->row_idx);
    free(csc->col_ptr);
    csc_clear(csc);
}

/* Fills a dense n * n array from a COO matrix: every cell starts at zero and
 * every stored entry writes its value at row * n + col. */
void coo_to_dense(const Coo *coo, double *dense)
{
    size_t cells;
    int index;

    if (coo == NULL || dense == NULL || coo->n <= 0)
        return;
    cells = (size_t)coo->n * (size_t)coo->n;
    memset(dense, 0, cells * sizeof *dense);
    for (index = 0; index < coo->nnz; ++index) {
        size_t at = (size_t)coo->row[index] * (size_t)coo->n +
                    (size_t)coo->col[index];

        dense[at] = coo->val[index];
    }
}

/* y = A x for the dense row-major matrix a, n rows and n columns. */
void spmv_dense(const double *a, int n, const double *x, double *y)
{
    int row;

    for (row = 0; row < n; ++row) {
        double sum = 0.0;
        int col;

        for (col = 0; col < n; ++col)
            sum += a[(size_t)row * (size_t)n + (size_t)col] * x[col];
        y[row] = sum;
    }
}

/* y = A x over the COO entries. y is zeroed first. */
void spmv_coo(const Coo *coo, const double *x, double *y)
{
    int index;

    for (index = 0; index < coo->n; ++index)
        y[index] = 0.0;
    for (index = 0; index < coo->nnz; ++index)
        y[coo->row[index]] += coo->val[index] * x[coo->col[index]];
}

/* y = A x over the CSR rows; an empty row stays zero. y is zeroed first. */
void spmv_csr(const Csr *csr, const double *x, double *y)
{
    int row;

    for (row = 0; row < csr->n; ++row) {
        double sum = 0.0;
        int at;

        for (at = csr->row_ptr[row]; at < csr->row_ptr[row + 1]; ++at)
            sum += csr->val[at] * x[csr->col_idx[at]];
        y[row] = sum;
    }
}

/* y = A x over the CSC columns. y is zeroed first, then every stored value
 * adds its contribution to the row it belongs to. */
void spmv_csc(const Csc *csc, const double *x, double *y)
{
    int col;

    for (col = 0; col < csc->n; ++col)
        y[col] = 0.0;
    for (col = 0; col < csc->n; ++col) {
        int at;

        for (at = csc->col_ptr[col]; at < csc->col_ptr[col + 1]; ++at)
            y[csc->row_idx[at]] += csc->val[at] * x[col];
    }
}

/* The bytes a COO matrix needs: two ints and one double per entry. */
size_t coo_bytes(const Coo *coo)
{
    return (size_t)coo->nnz * (2 * sizeof(int) + sizeof(double));
}

/* The bytes a CSR matrix needs: a double and an int per entry, plus one int
 * per row boundary. */
size_t csr_bytes(const Csr *csr)
{
    return (size_t)csr->nnz * (sizeof(double) + sizeof(int)) +
           ((size_t)csr->n + 1) * sizeof(int);
}

/* The bytes a CSC matrix needs, the same arithmetic as CSR. */
size_t csc_bytes(const Csc *csc)
{
    return (size_t)csc->nnz * (sizeof(double) + sizeof(int)) +
           ((size_t)csc->n + 1) * sizeof(int);
}

/* The bytes a dense matrix of order n needs: one double per cell. */
size_t dense_bytes(int n)
{
    if (n <= 0)
        return 0;
    return (size_t)n * (size_t)n * sizeof(double);
}

/* The largest absolute difference of two n-entry double arrays. Both arrays
 * must have n entries; a non-positive n reports zero. */
double max_abs_diff(const double *a, const double *b, int n)
{
    double worst = 0.0;
    int index;

    for (index = 0; index < n; ++index) {
        double difference = a[index] - b[index];

        if (difference < 0.0)
            difference = -difference;
        if (difference > worst)
            worst = difference;
    }
    return worst;
}

/* Prints "label" followed by one space and each of the count ints. */
static void print_ints(const char *label, const int *values, int count)
{
    int index;

    printf("%s", label);
    for (index = 0; index < count; ++index)
        printf(" %d", values[index]);
    putchar('\n');
}

/* Prints "label" followed by each of the count doubles with two decimals. */
static void print_doubles(const char *label, const double *values, int count)
{
    int index;

    printf("%s", label);
    for (index = 0; index < count; ++index)
        printf(" %.2f", values[index]);
    putchar('\n');
}

/* The thirteen-line demo: one 4x4 matrix, its three sparse shapes, y = A x
 * with x all ones, and the largest difference from the dense product. */
int main(void)
{
    enum { DEMO_N = 4, DEMO_COUNT = 5 };
    static const Triple triplets[DEMO_COUNT] = {
        {2, 2, 3.5},
        {0, 3, 5.5},
        {3, 3, 4.5},
        {0, 0, 1.5},
        {1, 1, 2.5}
    };
    Coo coo;
    Csr csr;
    Csc csc;
    double dense[DEMO_N * DEMO_N];
    double x[DEMO_N];
    double y_dense[DEMO_N];
    double y_coo[DEMO_N];
    double y_csr[DEMO_N];
    double y_csc[DEMO_N];
    double difference;
    int index;

    if (!coo_build(&coo, DEMO_N, triplets, DEMO_COUNT)) {
        fputs("sparse_matrix: the COO build failed\n", stderr);
        return EXIT_FAILURE;
    }
    if (!coo_to_csr(&coo, &csr)) {
        fputs("sparse_matrix: the COO to CSR conversion failed\n", stderr);
        coo_free(&coo);
        return EXIT_FAILURE;
    }
    if (!coo_to_csc(&coo, &csc)) {
        fputs("sparse_matrix: the COO to CSC conversion failed\n", stderr);
        csr_free(&csr);
        coo_free(&coo);
        return EXIT_FAILURE;
    }
    for (index = 0; index < DEMO_N; ++index)
        x[index] = 1.0;
    coo_to_dense(&coo, dense);
    spmv_dense(dense, DEMO_N, x, y_dense);
    spmv_coo(&coo, x, y_coo);
    spmv_csr(&csr, x, y_csr);
    spmv_csc(&csc, x, y_csc);

    puts("sparse matrix: COO, CSR and CSC");
    printf("matrix %dx%d, nnz %d\n", coo.n, coo.n, coo.nnz);
    print_ints("COO rows:", coo.row, coo.nnz);
    print_ints("COO cols:", coo.col, coo.nnz);
    print_doubles("COO vals:", coo.val, coo.nnz);
    print_ints("CSR row_ptr:", csr.row_ptr, csr.n + 1);
    print_ints("CSR col_idx:", csr.col_idx, csr.nnz);
    print_doubles("CSR values:", csr.val, csr.nnz);
    print_ints("CSC col_ptr:", csc.col_ptr, csc.n + 1);
    print_ints("CSC row_idx:", csc.row_idx, csc.nnz);
    print_doubles("CSC values:", csc.val, csc.nnz);
    print_doubles("y = A*x, x all ones:", y_dense, DEMO_N);

    difference = max_abs_diff(y_dense, y_coo, DEMO_N);
    if (max_abs_diff(y_dense, y_csr, DEMO_N) > difference)
        difference = max_abs_diff(y_dense, y_csr, DEMO_N);
    if (max_abs_diff(y_dense, y_csc, DEMO_N) > difference)
        difference = max_abs_diff(y_dense, y_csc, DEMO_N);
    printf("max diff dense vs COO/CSR/CSC: %.6f\n", difference);

    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);
    return EXIT_SUCCESS;
}
