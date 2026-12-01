/* test_darray.c - tests for src/darray.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_darray.c -o test_darray
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * A plain int vector is the model for 100,000 random push, pop, set, get and
 * reserve operations. The size and the capacity invariants are checked after
 * every operation, and the whole contents are compared with the model every
 * 1,000 operations. Separate tests cover the growth sequence, the reserve and
 * shrink rules, clear, the failed-allocation paths and the demo contract. The
 * random tests use a fixed xorshift seed, so every platform runs the same
 * sequence. Every array is freed, so the tests are LeakSanitizer clean.
 */
#define main darray_demo_main
#include "../src/darray.c"
#undef main

/* The failure-path tests ask for allocations that no machine can satisfy on
 * purpose. AddressSanitizer aborts on such a request by default; let it return
 * NULL instead so the test can check the failure path the article promises.
 * The symbol is only defined when the test itself is built with ASan. */
#if defined(__SANITIZE_ADDRESS__)
#define DARRAY_TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define DARRAY_TEST_ASAN 1
#endif
#endif

#if defined(DARRAY_TEST_ASAN)
const char *__asan_default_options(void)
{
    return "allocator_may_return_null=1";
}
#endif

enum {
    OPS = 100000,
    CHECK_EVERY_OPS = 1000,
    MODEL_SLOTS = 1024,
    MODEL_LIMIT = 900,
    GROWTH_PUSHES = 100,
    SHRINK_VALUES = 10,
    SMALL_VALUES = 3
};

static int failures = 0;

/* The pointer sink keeps the optimizer from deleting an allocation that the
 * failure-path test only checks and frees: the address escapes through a
 * volatile store, so the compiler has to make the real call, which fails. */
static volatile int *pointer_sink;

static void keep_pointer(const IntArray *array)
{
    pointer_sink = array->data;
}

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* A small deterministic generator so every platform sees the same operations. */
static unsigned long long rng_state = 88172645463325252ULL;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static unsigned next_below(unsigned bound)
{
    return (unsigned)(next_rand() % (unsigned long long)bound);
}

/* The model: a plain int vector with the same logical operations. */
static int model[MODEL_SLOTS];
static size_t model_size;

/* The two structural invariants: capacity never below size, and the data
 * pointer is NULL exactly when the capacity is 0. */
static void check_structure_at(const IntArray *array, int line)
{
    check(array->capacity >= array->size, "capacity >= size", line);
    check((array->capacity == 0) == (array->data == NULL),
          "data is NULL exactly when capacity is 0", line);
}

static void check_sequence_at(const IntArray *array, const int *expected,
                              size_t count, int line)
{
    size_t index;
    int value = 0;

    check(array->size == count, "size matches the expected sequence", line);
    for (index = 0; index < count; ++index) {
        check(array_get(array, index, &value),
              "get succeeds inside the expected sequence", line);
        if (index < array->size)
            check(value == expected[index],
                  "value matches the expected sequence", line);
    }
    check(!array_get(array, count, &value),
          "get fails one past the expected sequence", line);
    check_structure_at(array, line);
}
#define CHECK_SEQUENCE(array, expected, count) \
    check_sequence_at((array), (expected), (count), __LINE__)

static void check_matches_model_at(const IntArray *array, int line)
{
    size_t index;
    int value = 0;

    check(array->size == model_size, "size matches the model", line);
    for (index = 0; index < model_size; ++index) {
        check(array_get(array, index, &value),
              "get on every model index succeeds", line);
        if (index < array->size)
            check(value == model[index], "value matches the model", line);
    }
    check_structure_at(array, line);
}

static void test_empty_and_bounds(void)
{
    IntArray array;
    int expected[SMALL_VALUES];
    int value = 0;

    CHECK(array_init(&array, 4));
    CHECK(array_size(&array) == 0);
    CHECK(array_capacity(&array) == 4);
    CHECK(!array_pop(&array, &value));
    CHECK(!array_get(&array, 0, &value));
    CHECK(!array_set(&array, 0, 5));
    CHECK(array_push(&array, 10));
    CHECK(array_push(&array, 20));
    CHECK(array_push(&array, 30));
    expected[0] = 10;
    expected[1] = 20;
    expected[2] = 30;
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);
    CHECK(array_get(&array, 0, &value) && value == 10);
    CHECK(array_get(&array, 2, &value) && value == 30);
    CHECK(!array_get(&array, 3, &value));
    CHECK(!array_get(&array, SIZE_MAX, &value));
    CHECK(!array_set(&array, 3, 40));
    CHECK(!array_set(&array, SIZE_MAX, 40));
    CHECK(array_set(&array, 0, 11));
    CHECK(array_set(&array, 2, 33));
    expected[0] = 11;
    expected[2] = 33;
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);
    array_free(&array);

    /* A zero initial capacity is valid: nothing is allocated, and the first
     * push starts the buffer at the minimum capacity. */
    CHECK(array_init(&array, 0));
    CHECK(array_size(&array) == 0);
    CHECK(array_capacity(&array) == 0);
    CHECK(!array_get(&array, 0, &value));
    CHECK(array_push(&array, 7));
    CHECK(array_size(&array) == 1);
    CHECK(array_capacity(&array) == 8);
    CHECK(array_get(&array, 0, &value) && value == 7);
    array_free(&array);
}

static void test_growth_sequence(void)
{
    IntArray array;
    size_t expected_capacity = 2;
    size_t previous_capacity;
    int expected[GROWTH_PUSHES];
    int index;

    CHECK(array_init(&array, 2));
    CHECK(array_capacity(&array) == 2);
    for (index = 0; index < GROWTH_PUSHES; ++index) {
        previous_capacity = array_capacity(&array);
        expected[index] = index * 3 + 1;
        CHECK(array_push(&array, expected[index]));
        while (expected_capacity < array_size(&array))
            expected_capacity *= 2;
        CHECK(array_capacity(&array) == expected_capacity);
        if (array_size(&array) > previous_capacity) {
            CHECK(array_capacity(&array) == previous_capacity * 2);
            check_sequence_at(&array, expected, array_size(&array), __LINE__);
        } else {
            CHECK(array_capacity(&array) == previous_capacity);
        }
        CHECK(array_capacity(&array) >= array_size(&array));
    }
    CHECK_SEQUENCE(&array, expected, (size_t)GROWTH_PUSHES);
    array_free(&array);
}

static void test_reserve(void)
{
    IntArray array;
    int expected[SMALL_VALUES];
    int value = 0;
    size_t impossible = SIZE_MAX / sizeof(int) / 2;

    CHECK(array_init(&array, 4));
    CHECK(array_push(&array, 10));
    CHECK(array_push(&array, 20));
    CHECK(array_push(&array, 30));
    expected[0] = 10;
    expected[1] = 20;
    expected[2] = 30;
    CHECK(array_capacity(&array) == 4);

    /* A request the current capacity already covers changes nothing, even a
     * request smaller than size: reserve only grows. */
    CHECK(array_reserve(&array, 0));
    CHECK(array_reserve(&array, 2));
    CHECK(array_reserve(&array, 4));
    CHECK(array_capacity(&array) == 4);
    CHECK(array_size(&array) == 3);
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);

    /* A larger request grows the buffer, and the values survive the copy. */
    CHECK(array_reserve(&array, 10));
    CHECK(array_capacity(&array) == 10);
    CHECK(array_size(&array) == 3);
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);
    CHECK(array_get(&array, 1, &value) && value == 20);

    /* A request that cannot be satisfied returns false and leaves the array
     * intact; the byte count of the impossible request would fit size_t, so
     * realloc itself is the call that fails. */
    CHECK(!array_reserve(&array, impossible));
    CHECK(array_capacity(&array) == 10);
    CHECK(array_size(&array) == 3);
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);

    /* The overflow guard rejects a request whose byte count overflows. */
    CHECK(!array_reserve(&array, SIZE_MAX / sizeof(int) + 1));
    CHECK(array_capacity(&array) == 10);
    CHECK(array_size(&array) == 3);
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);
    array_free(&array);
}

static void test_shrink_and_clear(void)
{
    IntArray array;
    int expected[SHRINK_VALUES];
    int value = 0;
    int index;

    CHECK(array_init(&array, 2));
    for (index = 0; index < SHRINK_VALUES; ++index) {
        CHECK(array_push(&array, index + 1));
        expected[index] = index + 1;
    }
    CHECK(array_capacity(&array) == 16);
    CHECK_SEQUENCE(&array, expected, (size_t)SHRINK_VALUES);

    /* shrink_to_fit sets capacity exactly to size and keeps the values. */
    CHECK(array_shrink_to_fit(&array));
    CHECK(array_size(&array) == (size_t)SHRINK_VALUES);
    CHECK(array_capacity(&array) == (size_t)SHRINK_VALUES);
    CHECK_SEQUENCE(&array, expected, (size_t)SHRINK_VALUES);

    /* When capacity already equals size, shrink_to_fit is a no-op. */
    CHECK(array_shrink_to_fit(&array));
    CHECK(array_capacity(&array) == (size_t)SHRINK_VALUES);

    for (index = 0; index < 7; ++index)
        CHECK(array_pop(&array, &value));
    CHECK(array_size(&array) == 3);
    CHECK(array_capacity(&array) == (size_t)SHRINK_VALUES);
    CHECK(array_shrink_to_fit(&array));
    CHECK(array_capacity(&array) == 3);
    expected[0] = 1;
    expected[1] = 2;
    expected[2] = 3;
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);

    /* A shrink of the empty array frees the buffer and resets the capacity. */
    for (index = 0; index < 3; ++index)
        CHECK(array_pop(&array, &value));
    CHECK(array_size(&array) == 0);
    CHECK(array_capacity(&array) == 3);
    CHECK(array_shrink_to_fit(&array));
    CHECK(array_capacity(&array) == 0);
    CHECK(!array_pop(&array, &value));
    CHECK(array_push(&array, 5));
    CHECK(array_capacity(&array) == 8);
    CHECK(array_push(&array, 6));
    CHECK(array_push(&array, 7));

    /* clear sets size to 0 and keeps the capacity and the buffer. */
    array_clear(&array);
    CHECK(array_size(&array) == 0);
    CHECK(array_capacity(&array) == 8);
    CHECK(!array_pop(&array, &value));
    CHECK(!array_get(&array, 0, &value));
    array_clear(&array);
    CHECK(array_size(&array) == 0);
    CHECK(array_push(&array, 9));
    CHECK(array_size(&array) == 1);
    CHECK(array_capacity(&array) == 8);
    CHECK(array_get(&array, 0, &value) && value == 9);
    array_free(&array);
}

static void test_failure_paths(void)
{
    IntArray array;
    size_t impossible = SIZE_MAX / sizeof(int) / 2;

    /* An init that cannot allocate fails and leaves a zeroed structure. */
    CHECK(!array_init(&array, impossible));
    keep_pointer(&array);
    CHECK(array.data == NULL);
    CHECK(array.size == 0);
    CHECK(array.capacity == 0);
    CHECK(!array_init(&array, SIZE_MAX / sizeof(int) + 1));
    keep_pointer(&array);
    CHECK(array.data == NULL);
    CHECK(array.size == 0);
    CHECK(array.capacity == 0);
    array_free(&array);
    pointer_sink = NULL;
}

static void test_free_and_reuse(void)
{
    IntArray array;
    int value = 0;

    CHECK(array_init(&array, 4));
    CHECK(array_push(&array, 42));
    array_free(&array);
    CHECK(array.data == NULL);
    CHECK(array.size == 0);
    CHECK(array.capacity == 0);
    array_free(&array);
    CHECK(array_push(&array, 5));
    CHECK(array_size(&array) == 1);
    CHECK(array_capacity(&array) == 8);
    CHECK(array_get(&array, 0, &value) && value == 5);
    array_free(&array);
}

static void test_demo_contract(void)
{
    IntArray array;
    int expected[SMALL_VALUES];
    int value = 0;

    CHECK(array_init(&array, 2));
    CHECK(array_capacity(&array) == 2);
    CHECK(array_push(&array, 10));
    CHECK(array_push(&array, 20));
    CHECK(array_size(&array) == 2);
    CHECK(array_capacity(&array) == 2);
    CHECK(array_push(&array, 30));
    CHECK(array_size(&array) == 3);
    CHECK(array_capacity(&array) == 4);
    expected[0] = 10;
    expected[1] = 20;
    expected[2] = 30;
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);
    CHECK(array_get(&array, 1, &value) && value == 20);
    CHECK(!array_get(&array, 3, &value));
    CHECK(array_set(&array, 1, 25));
    expected[1] = 25;
    CHECK_SEQUENCE(&array, expected, SMALL_VALUES);
    CHECK(array_pop(&array, &value) && value == 30);
    CHECK(array_size(&array) == 2);
    CHECK(array_capacity(&array) == 4);
    CHECK(array_reserve(&array, 10));
    CHECK(array_size(&array) == 2);
    CHECK(array_capacity(&array) == 10);
    CHECK(array_shrink_to_fit(&array));
    CHECK(array_size(&array) == 2);
    CHECK(array_capacity(&array) == 2);
    array_clear(&array);
    CHECK(array_size(&array) == 0);
    CHECK(array_capacity(&array) == 2);
    array_free(&array);
}

/* 100,000 random operations against the int-vector model. The operation mix
 * covers push, pop, set, get and reserve; when the model reaches MODEL_LIMIT
 * the mix is forced to pops so the fixed model array cannot overflow. */
static void test_differential_random(void)
{
    IntArray array;
    size_t step;
    int value = 0;

    model_size = 0;
    CHECK(array_init(&array, 4));
    for (step = 0; step < (size_t)OPS; ++step) {
        unsigned action = next_below(100);
        int pushed;

        if (model_size >= (size_t)MODEL_LIMIT)
            action = 40;
        if (action < 40) {
            pushed = (int)next_below(1000) + 1;
            CHECK(array_push(&array, pushed));
            CHECK(array_get(&array, model_size, &value) && value == pushed);
            model[model_size] = pushed;
            model_size++;
        } else if (action < 65) {
            bool expected = model_size > 0;
            bool got;
            int popped = 0;

            got = array_pop(&array, &popped);
            CHECK(got == expected);
            if (expected) {
                model_size--;
                CHECK(popped == model[model_size]);
            }
        } else if (action < 80) {
            size_t index = (size_t)next_below((unsigned)(model_size + 2));
            int new_value = (int)next_below(1000) + 1;
            bool expected = index < model_size;

            CHECK(array_set(&array, index, new_value) == expected);
            if (expected)
                model[index] = new_value;
        } else if (action < 90) {
            size_t index = (size_t)next_below((unsigned)(model_size + 2));
            int got = 0;
            bool expected = index < model_size;

            CHECK(array_get(&array, index, &got) == expected);
            if (expected)
                CHECK(got == model[index]);
        } else {
            size_t request;
            unsigned kind = next_below(3);

            if (kind == 0)
                request = (size_t)next_below((unsigned)(model_size + 40));
            else if (kind == 1)
                request = array_capacity(&array) + (size_t)next_below(32);
            else
                request = (size_t)next_below(2000);
            CHECK(array_reserve(&array, request));
        }
        CHECK(array_size(&array) == model_size);
        check_structure_at(&array, __LINE__);
        if ((step + 1) % (size_t)CHECK_EVERY_OPS == 0)
            check_matches_model_at(&array, __LINE__);
    }
    check_matches_model_at(&array, __LINE__);
    array_free(&array);
}

int main(void)
{
    test_empty_and_bounds();
    test_growth_sequence();
    test_reserve();
    test_shrink_and_clear();
    test_failure_paths();
    test_free_and_reuse();
    test_demo_contract();
    test_differential_random();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("darray: all tests passed");
    return EXIT_SUCCESS;
}
