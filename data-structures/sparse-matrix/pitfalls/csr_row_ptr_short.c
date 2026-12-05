/* csr_row_ptr_short.c - the bug: row_ptr is allocated with n entries instead of
 * n + 1, so the prefix sum writes one entry past the array.
 * Build: gcc -std=c11 -g -fsanitize=address -Wall -Wextra -pedantic
 *        csr_row_ptr_short.c -o csr_row_ptr_short
 *
 * The CSR form of a 4x4 matrix with 5 entries stores where each row starts in
 * row_ptr, which needs n + 1 = 5 entries: row r is read from row_ptr[r] to
 * row_ptr[r + 1] - 1, so the end of the last row is row_ptr[4]. This builder
 * allocates n = 4 entries and then writes row_ptr[row + 1] for every row, so
 * the last write of the prefix sum is row_ptr[4], one int past the four-entry
 * array. AddressSanitizer stops the program at that write and reports a
 * heap-buffer-overflow in build_csr.
 *
 * The count of entries per row is computed first and the prefix sum is the
 * next loop, so the write past the array is the first memory error the program
 * makes. The allocation size goes through a volatile read, so an optimizing
 * compiler cannot prove the deliberate overflow from the constant sizes and
 * reject the program under -Werror; AddressSanitizer still reports it at run
 * time.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    N = 4,
    NNZ = 5,
    ROW_PTR_ENTRIES = N     /* the bug: row_ptr needs N + 1 entries */
};

/* The 4x4 demo matrix as a COO list: (0,0)=1.5, (0,3)=5.5, (1,1)=2.5,
 * (2,2)=3.5 and (3,3)=4.5. */
static const int COO_ROW[NNZ] = {0, 0, 1, 2, 3};
static const int COO_COL[NNZ] = {0, 3, 1, 2, 3};
static const double COO_VAL[NNZ] = {1.5, 5.5, 2.5, 3.5, 4.5};

static void fail(const char *what)
{
    fprintf(stderr, "csr_row_ptr_short: %s\n", what);
    exit(EXIT_FAILURE);
}

/* Builds the CSR arrays of the demo matrix. The allocation of row_ptr is short
 * by one entry, so the prefix sum's final store is one past the heap block. */
static void build_csr(int *col_idx, double *val)
{
    int counts[N] = {0};
    int next[N];
    volatile int entries = ROW_PTR_ENTRIES;
    int *row_ptr = malloc((size_t)entries * sizeof *row_ptr);
    int index;

    if (row_ptr == NULL)
        fail("out of memory for row_ptr");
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
    free(row_ptr);
}

int main(void)
{
    int col_idx[NNZ];
    double val[NNZ];

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("csr_row_ptr_short: a 4x4 matrix with 5 entries has row_ptr 0 2 3 4 5");
    puts("row_ptr needs n + 1 = 5 entries: one per row plus the row after the last");
    puts("the builder allocates row_ptr[4] and the prefix sum writes row_ptr[4], one past the array");
    puts("building the CSR now");
    build_csr(col_idx, val);
    puts("the write past the array did not fail loudly");
    return EXIT_SUCCESS;
}
