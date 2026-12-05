/* test_sparse_matrix.c - tests for src/sparse_matrix.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic -Isrc test_sparse_matrix.c -o
 *        test_sparse_matrix
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The tests cover the duplicate-summing triplet builder and its (row, col)
 * order, the COO to CSR and COO to CSC conversions with empty rows and
 * columns, all four matrix-vector products against the dense one, the byte
 * helpers including the experiment's exact numbers, the invalid-input
 * contract, a deterministic differential run against an array model, and the
 * demo contract. Every allocation is freed, so the tests are LeakSanitizer
 * clean.
 */
#define main sparse_matrix_demo_main
#include "sparse_matrix.c"
#undef main

#include <stdint.h>

enum {
    DEMO_N = 4,
    DEMO_COUNT = 5,
    MODEL_N = 8,
    MODEL_STEPS = 200,
    MODEL_PER_STEP = 5,
    MODEL_TRIPLETS = MODEL_STEPS * MODEL_PER_STEP,
    SPARSITY_N = 5
};

#define COUNT(n) ((size_t)(n))

static int failures = 0;

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* The 4x4 demo matrix, built once per check that needs it. */
static const Triple DEMO_TRIPLETS[DEMO_COUNT] = {
    {2, 2, 3.5},
    {0, 3, 5.5},
    {3, 3, 4.5},
    {0, 0, 1.5},
    {1, 1, 2.5}
};

static bool ints_equal(const int *a, const int *b, int count)
{
    int index;

    for (index = 0; index < count; ++index) {
        if (a[index] != b[index])
            return false;
    }
    return true;
}

static bool doubles_close(const double *a, const double *b, int count,
                          double tolerance)
{
    return max_abs_diff(a, b, count) <= tolerance;
}

/* The builder sorts by row and column and sums repeated coordinates; a sum
 * that reaches zero keeps its entry rather than dropping it. */
static void test_builder(void)
{
    static const Triple triplets[] = {
        {2, 2, 1.0},
        {0, 1, 2.0},
        {1, 0, -1.0},
        {0, 1, 3.0},
        {2, 2, -1.0},
        {0, 1, 0.5}
    };
    static const int want_row[] = {0, 1, 2};
    static const int want_col[] = {1, 0, 2};
    static const double want_val[] = {5.5, -1.0, 0.0};
    Coo coo;

    CHECK(coo_build(&coo, 3, triplets, 6));
    CHECK(coo.n == 3);
    CHECK(coo.nnz == 3);
    CHECK(ints_equal(coo.row, want_row, 3));
    CHECK(ints_equal(coo.col, want_col, 3));
    CHECK(doubles_close(coo.val, want_val, 3, 0.0));
    coo_free(&coo);

    /* An empty triplet list builds an empty matrix with the order kept. */
    CHECK(coo_build(&coo, 4, NULL, 0));
    CHECK(coo.n == 4);
    CHECK(coo.nnz == 0);
    CHECK(coo.row == NULL && coo.col == NULL && coo.val == NULL);
    coo_free(&coo);

    /* Invalid input leaves a zeroed structure that coo_free accepts. */
    CHECK(!coo_build(&coo, 0, triplets, 1));
    CHECK(coo.n == 0 && coo.nnz == 0 && coo.row == NULL);
    CHECK(!coo_build(&coo, 3, triplets, -1));
    CHECK(coo.n == 0 && coo.nnz == 0 && coo.row == NULL);
    CHECK(!coo_build(NULL, 3, triplets, 1));

    {
        Triple out_of_range[] = {{3, 0, 1.0}};

        CHECK(!coo_build(&coo, 3, out_of_range, 1));
        CHECK(coo.n == 0 && coo.nnz == 0 && coo.row == NULL);
        out_of_range[0].row = 0;
        CHECK(coo_build(&coo, 3, out_of_range, 1));
        CHECK(coo.n == 3 && coo.nnz == 1);
        coo_free(&coo);
    }
}

/* Building from an out-of-range triplet must fail without touching a caller
 * matrix; the block above keeps the negative case compact. */
static void test_builder_rejects_bad_columns(void)
{
    static const Triple bad[] = {{0, 9, 1.0}};
    Coo coo;

    CHECK(!coo_build(&coo, 3, bad, 1));
    CHECK(coo.n == 0 && coo.nnz == 0 && coo.row == NULL);
}

/* The demo matrix's CSR and CSC arrays, including the empty row 0 gap. */
static void test_conversions(void)
{
    static const int want_row_ptr[] = {0, 2, 3, 4, 5};
    static const int want_col_idx[] = {0, 3, 1, 2, 3};
    static const double want_csr_val[] = {1.5, 5.5, 2.5, 3.5, 4.5};
    static const int want_col_ptr[] = {0, 1, 2, 3, 5};
    static const int want_row_idx[] = {0, 1, 2, 0, 3};
    static const double want_csc_val[] = {1.5, 2.5, 3.5, 5.5, 4.5};
    Coo coo;
    Csr csr;
    Csc csc;

    CHECK(coo_build(&coo, DEMO_N, DEMO_TRIPLETS, DEMO_COUNT));
    CHECK(coo_to_csr(&coo, &csr));
    CHECK(csr.n == DEMO_N && csr.nnz == DEMO_COUNT);
    CHECK(ints_equal(csr.row_ptr, want_row_ptr, DEMO_N + 1));
    CHECK(ints_equal(csr.col_idx, want_col_idx, DEMO_COUNT));
    CHECK(doubles_close(csr.val, want_csr_val, DEMO_COUNT, 0.0));
    CHECK(coo_to_csc(&coo, &csc));
    CHECK(csc.n == DEMO_N && csc.nnz == DEMO_COUNT);
    CHECK(ints_equal(csc.col_ptr, want_col_ptr, DEMO_N + 1));
    CHECK(ints_equal(csc.row_idx, want_row_idx, DEMO_COUNT));
    CHECK(doubles_close(csc.val, want_csc_val, DEMO_COUNT, 0.0));
    csr_free(&csr);
    csc_free(&csc);
    coo_free(&coo);

    /* A matrix with entries only in row 0 and column 0: all the intermediate
     * row pointers are equal, and the same holds for the column pointers. */
    {
        static const Triple corner[] = {{0, 0, 1.0}, {0, 4, 2.0},
                                        {4, 0, 3.0}};
        static const int sparse_row_ptr[] = {0, 2, 2, 2, 2, 3};
        static const int sparse_col_ptr[] = {0, 2, 2, 2, 2, 3};
        static const int sparse_col_idx[] = {0, 4, 0};
        static const int sparse_row_idx[] = {0, 4, 0};

        CHECK(coo_build(&coo, SPARSITY_N, corner, 3));
        CHECK(coo_to_csr(&coo, &csr));
        CHECK(ints_equal(csr.row_ptr, sparse_row_ptr, SPARSITY_N + 1));
        CHECK(ints_equal(csr.col_idx, sparse_col_idx, 3));
        csr_free(&csr);
        CHECK(coo_to_csc(&coo, &csc));
        CHECK(ints_equal(csc.col_ptr, sparse_col_ptr, SPARSITY_N + 1));
        CHECK(ints_equal(csc.row_idx, sparse_row_idx, 3));
        csc_free(&csc);
        coo_free(&coo);
    }
}

/* An empty matrix converts to arrays of zeros and every product is all
 * zeros. */
static void test_empty_matrix(void)
{
    Coo coo;
    Csr csr;
    Csc csc;
    double x[SPARSITY_N] = {1.0, 1.0, 1.0, 1.0, 1.0};
    double dense[SPARSITY_N * SPARSITY_N];
    double y[SPARSITY_N];
    int index;

    CHECK(coo_build(&coo, SPARSITY_N, NULL, 0));
    CHECK(coo_to_csr(&coo, &csr));
    CHECK(coo_to_csc(&coo, &csc));
    CHECK(csr.nnz == 0 && csc.nnz == 0);
    for (index = 0; index <= SPARSITY_N; ++index) {
        CHECK(csr.row_ptr[index] == 0);
        CHECK(csc.col_ptr[index] == 0);
    }
    coo_to_dense(&coo, dense);
    for (index = 0; index < SPARSITY_N * SPARSITY_N; ++index)
        CHECK(dense[index] == 0.0);
    spmv_dense(dense, SPARSITY_N, x, y);
    for (index = 0; index < SPARSITY_N; ++index)
        CHECK(y[index] == 0.0);
    spmv_coo(&coo, x, y);
    for (index = 0; index < SPARSITY_N; ++index)
        CHECK(y[index] == 0.0);
    spmv_csr(&csr, x, y);
    for (index = 0; index < SPARSITY_N; ++index)
        CHECK(y[index] == 0.0);
    spmv_csc(&csc, x, y);
    for (index = 0; index < SPARSITY_N; ++index)
        CHECK(y[index] == 0.0);
    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);
}

/* The four products of the demo matrix with x all ones, and a single 1x1
 * matrix as the smallest case. */
static void test_spmv(void)
{
    static const double want_y[DEMO_N] = {7.0, 2.5, 3.5, 4.5};
    Coo coo;
    Csr csr;
    Csc csc;
    double dense[DEMO_N * DEMO_N];
    double x[DEMO_N];
    double y[DEMO_N];
    int index;

    CHECK(coo_build(&coo, DEMO_N, DEMO_TRIPLETS, DEMO_COUNT));
    CHECK(coo_to_csr(&coo, &csr));
    CHECK(coo_to_csc(&coo, &csc));
    for (index = 0; index < DEMO_N; ++index)
        x[index] = 1.0;
    coo_to_dense(&coo, dense);
    spmv_dense(dense, DEMO_N, x, y);
    CHECK(doubles_close(y, want_y, DEMO_N, 0.0));
    spmv_coo(&coo, x, y);
    CHECK(doubles_close(y, want_y, DEMO_N, 0.0));
    spmv_csr(&csr, x, y);
    CHECK(doubles_close(y, want_y, DEMO_N, 0.0));
    spmv_csc(&csc, x, y);
    CHECK(doubles_close(y, want_y, DEMO_N, 0.0));
    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);

    {
        static const Triple single[] = {{0, 0, 2.5}};
        double one_x[1] = {3.0};
        double one_y[1] = {0.0};
        double one_dense[1];

        CHECK(coo_build(&coo, 1, single, 1));
        CHECK(coo_to_csr(&coo, &csr));
        CHECK(coo_to_csc(&coo, &csc));
        coo_to_dense(&coo, one_dense);
        spmv_dense(one_dense, 1, one_x, one_y);
        CHECK(one_y[0] == 7.5);
        spmv_coo(&coo, one_x, one_y);
        CHECK(one_y[0] == 7.5);
        spmv_csr(&csr, one_x, one_y);
        CHECK(one_y[0] == 7.5);
        spmv_csc(&csc, one_x, one_y);
        CHECK(one_y[0] == 7.5);
        csc_free(&csc);
        csr_free(&csr);
        coo_free(&coo);
    }
}

/* The byte helpers, including the exact numbers the memory experiment
 * prints: with 4-byte ints and 8-byte doubles that is 16 bytes per COO entry,
 * 12 per CSR or CSC entry plus 4 per row boundary, and 8 per dense cell. */
static void test_sizes(void)
{
    Coo coo;
    Csr csr;
    Csc csc;

    CHECK(sizeof(int) == 4);
    CHECK(sizeof(double) == 8);
    CHECK(dense_bytes(0) == 0);
    CHECK(dense_bytes(-3) == 0);
    CHECK(dense_bytes(4) == 128);
    CHECK(dense_bytes(1024) == COUNT(8388608));

    CHECK(coo_build(&coo, DEMO_N, DEMO_TRIPLETS, DEMO_COUNT));
    CHECK(coo_to_csr(&coo, &csr));
    CHECK(coo_to_csc(&coo, &csc));
    CHECK(coo_bytes(&coo) == 80);
    CHECK(csr_bytes(&csr) == 80);
    CHECK(csc_bytes(&csc) == 80);
    CHECK(coo_bytes(&coo) ==
          (size_t)coo.nnz * (2 * sizeof(int) + sizeof(double)));
    CHECK(csr_bytes(&csr) == (size_t)csr.nnz * (sizeof(double) + sizeof(int)) +
                                 ((size_t)csr.n + 1) * sizeof(int));
    CHECK(csc_bytes(&csc) == (size_t)csc.nnz * (sizeof(double) + sizeof(int)) +
                                 ((size_t)csc.n + 1) * sizeof(int));
    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);

    /* The experiment's three densities, with the byte counts it prints. The
     * counts are exact on any platform with 4-byte int and 8-byte double. */
    {
        Csr sized_csr;
        Csc sized_csc;
        Coo sized_coo;

        sized_csr.n = 1024;
        sized_csr.nnz = 10486;
        sized_csr.val = NULL;
        sized_csr.col_idx = NULL;
        sized_csr.row_ptr = NULL;
        CHECK(csr_bytes(&sized_csr) == COUNT(129932));
        sized_coo.n = 1024;
        sized_coo.nnz = 10486;
        sized_coo.row = NULL;
        sized_coo.col = NULL;
        sized_coo.val = NULL;
        CHECK(coo_bytes(&sized_coo) == COUNT(167776));
        sized_csr.nnz = 104858;
        CHECK(csr_bytes(&sized_csr) == COUNT(1262396));
        sized_csr.nnz = 524288;
        CHECK(csr_bytes(&sized_csr) == COUNT(6295556));
        sized_csc.n = sized_csr.n;
        sized_csc.nnz = sized_csr.nnz;
        sized_csc.val = NULL;
        sized_csc.row_idx = NULL;
        sized_csc.col_ptr = NULL;
        CHECK(csc_bytes(&sized_csc) == COUNT(6295556));
    }
}

/* max_abs_diff takes the absolute value and reports zero for an empty range. */
static void test_max_abs_diff(void)
{
    static const double a[] = {1.0, -2.0, 3.5, 0.0};
    static const double b[] = {1.0, 2.0, 3.0, -0.5};

    CHECK(max_abs_diff(a, b, 4) == 4.0);
    CHECK(max_abs_diff(a, a, 4) == 0.0);
    CHECK(max_abs_diff(a, b, 0) == 0.0);
}

/* xorshift64 for the differential run; a separate seed from the experiments. */
static uint64_t model_state = UINT64_C(20261205120000);

static uint64_t model_random(void)
{
    uint64_t value = model_state;

    value ^= value << 13;
    value ^= value >> 7;
    value ^= value << 17;
    model_state = value;
    return value;
}

/* 1,000 triplets added five at a time on an 8x8 grid, so the small grid makes
 * repeats common. The array model adds each triplet at row * n + col, the
 * builder sums the repeats, and after every step the four products must match
 * the model's product. */
static void test_differential_model(void)
{
    Triple triplets[MODEL_TRIPLETS];
    double model[MODEL_N * MODEL_N];
    double model_y[MODEL_N];
    double x[MODEL_N];
    double y[MODEL_N];
    int filled = 0;
    int step;
    int index;

    for (index = 0; index < MODEL_N * MODEL_N; ++index)
        model[index] = 0.0;
    for (index = 0; index < MODEL_N; ++index)
        x[index] = (double)(index % 5 - 2) * 0.25;
    for (step = 0; step < MODEL_STEPS && failures == 0; ++step) {
        Coo coo;
        Csr csr;
        Csc csc;
        int added;

        for (added = 0; added < MODEL_PER_STEP; ++added) {
            int at = filled + added;
            int draw = (int)(model_random() % UINT64_C(2001));

            triplets[at].row = (int)(model_random() % (uint64_t)MODEL_N);
            triplets[at].col = (int)(model_random() % (uint64_t)MODEL_N);
            triplets[at].value = (double)(draw - 1000) / 50.0;
            model[triplets[at].row * MODEL_N + triplets[at].col] +=
                triplets[at].value;
        }
        filled += MODEL_PER_STEP;
        CHECK(coo_build(&coo, MODEL_N, triplets, filled));
        CHECK(coo_to_csr(&coo, &csr));
        CHECK(coo_to_csc(&coo, &csc));
        spmv_dense(model, MODEL_N, x, model_y);
        spmv_coo(&coo, x, y);
        CHECK(doubles_close(y, model_y, MODEL_N, 1e-9));
        spmv_csr(&csr, x, y);
        CHECK(doubles_close(y, model_y, MODEL_N, 1e-9));
        spmv_csc(&csc, x, y);
        CHECK(doubles_close(y, model_y, MODEL_N, 1e-9));
        csc_free(&csc);
        csr_free(&csr);
        coo_free(&coo);
    }
    CHECK(filled > 0);
}

/* The operations the demo prints, checked as a unit, and the exact output file
 * the build compares. */
static void test_demo_contract(void)
{
    Coo coo;
    Csr csr;
    Csc csc;
    double dense[DEMO_N * DEMO_N];
    double x[DEMO_N];
    double y[DEMO_N];
    int index;

    CHECK(coo_build(&coo, DEMO_N, DEMO_TRIPLETS, DEMO_COUNT));
    CHECK(coo.n == DEMO_N);
    CHECK(coo.nnz == DEMO_COUNT);
    CHECK(coo.row[0] == 0 && coo.row[1] == 0 && coo.row[2] == 1);
    CHECK(coo.row[3] == 2 && coo.row[4] == 3);
    CHECK(coo.col[0] == 0 && coo.col[1] == 3 && coo.col[2] == 1);
    CHECK(coo.col[3] == 2 && coo.col[4] == 3);
    CHECK(coo.val[0] == 1.5 && coo.val[1] == 5.5 && coo.val[2] == 2.5);
    CHECK(coo.val[3] == 3.5 && coo.val[4] == 4.5);
    CHECK(coo_to_csr(&coo, &csr));
    CHECK(coo_to_csc(&coo, &csc));
    CHECK(csr.row_ptr[4] == 5);
    CHECK(csc.col_ptr[4] == 5);
    for (index = 0; index < DEMO_N; ++index)
        x[index] = 1.0;
    coo_to_dense(&coo, dense);
    spmv_dense(dense, DEMO_N, x, y);
    CHECK(y[0] == 7.0 && y[1] == 2.5 && y[2] == 3.5 && y[3] == 4.5);
    spmv_coo(&coo, x, y);
    CHECK(y[0] == 7.0 && y[1] == 2.5 && y[2] == 3.5 && y[3] == 4.5);
    spmv_csr(&csr, x, y);
    CHECK(y[0] == 7.0 && y[1] == 2.5 && y[2] == 3.5 && y[3] == 4.5);
    spmv_csc(&csc, x, y);
    CHECK(y[0] == 7.0 && y[1] == 2.5 && y[2] == 3.5 && y[3] == 4.5);
    csc_free(&csc);
    csr_free(&csr);
    coo_free(&coo);
}

int main(void)
{
    test_builder();
    test_builder_rejects_bad_columns();
    test_conversions();
    test_empty_matrix();
    test_spmv();
    test_sizes();
    test_max_abs_diff();
    test_differential_model();
    test_demo_contract();
    if (failures != 0) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_sparse_matrix: all tests passed");
    return EXIT_SUCCESS;
}
