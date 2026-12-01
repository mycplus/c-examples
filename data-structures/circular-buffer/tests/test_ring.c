/* test_ring.c - tests for src/ring.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_ring.c -o test_ring
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The tests cover init validation (zero, non-power-of-two and oversized
 * capacities), the empty and full edges, FIFO order across wraparound, front
 * and back, clear, free and reuse, every capacity from 1 to 1024, a
 * differential model over 100,000 random operations, and the demo contract.
 * The random test uses a fixed xorshift seed, so every platform runs the same
 * sequence. Every ring is freed, so the tests are LeakSanitizer clean.
 */
#define main ring_demo_main
#include "../src/ring.c"
#undef main

enum {
    OPS = 100000,
    CHECK_EVERY_OPS = 1000,
    RANDOM_CAPACITY = 8,
    WRAP_CAPACITY = 4,
    WRAP_CYCLES = 100000,
    FIRST_CAPACITY = 1,
    LAST_CAPACITY = 1024,
    SMALL_VALUES = 3,
    MEDIUM_VALUES = 4,
    VALUE_LIMIT = 1000
};

static int failures = 0;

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

/* The model: a plain int queue with the same logical operations. */
static int model[RANDOM_CAPACITY];
static size_t model_size;

/* A ring that init rejected or that was freed must be zeroed. */
static void check_zeroed_at(const Ring *ring, int line)
{
    check(ring->data == NULL, "data is NULL", line);
    check(ring->capacity == 0, "capacity is 0", line);
    check(ring->mask == 0, "mask is 0", line);
    check(ring->head == 0, "head is 0", line);
    check(ring->tail == 0, "tail is 0", line);
    check(ring->size == 0, "size is 0", line);
    check(ring_empty(ring), "a zeroed ring is empty", line);
    check(ring_size(ring) == 0, "ring_size is 0", line);
    check(ring_capacity(ring) == 0, "ring_capacity is 0", line);
}

/* The invariants every operation must keep. */
static void check_structure_at(const Ring *ring, int line)
{
    check(ring->data != NULL, "data is allocated", line);
    check(ring->capacity != 0, "capacity is nonzero", line);
    check((ring->capacity & (ring->capacity - 1)) == 0,
          "capacity is a power of two", line);
    check(ring->mask == ring->capacity - 1, "mask is capacity - 1", line);
    check(ring->size <= ring->capacity, "size <= capacity", line);
    check(ring->head < ring->capacity, "head is a valid index", line);
    check(ring->tail < ring->capacity, "tail is a valid index", line);
    check((ring->head == ring->tail) ==
              (ring->size == 0 || ring->size == ring->capacity),
          "head == tail exactly when empty or full", line);
    check(ring_full(ring) == (ring->size == ring->capacity),
          "full exactly when size == capacity", line);
}

/* The logical contents, oldest first, compared with an expected array. */
static void check_contents_at(const Ring *ring, const int *expected,
                              size_t count, int line)
{
    size_t index;

    check(ring->size == count, "size matches the expected count", line);
    if (ring->size != count)
        return;
    for (index = 0; index < count; ++index) {
        check(ring->data[(ring->tail + index) & ring->mask] == expected[index],
              "value at the logical position matches", line);
    }
}

static void test_init_validation(void)
{
    Ring ring;
    size_t power_of_two;
    size_t huge = SIZE_MAX / 2 + 1;   /* a power of two whose bytes overflow */

    CHECK(!ring_init(&ring, 0));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!ring_init(&ring, 3));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!ring_init(&ring, 5));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!ring_init(&ring, 6));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!ring_init(&ring, SIZE_MAX));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!ring_init(&ring, SIZE_MAX / 2));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!ring_init(&ring, huge));
    check_zeroed_at(&ring, __LINE__);

    for (power_of_two = 1; power_of_two <= LAST_CAPACITY;
         power_of_two *= 2) {
        CHECK(ring_init(&ring, power_of_two));
        CHECK(ring_capacity(&ring) == power_of_two);
        CHECK(ring.mask == power_of_two - 1);
        CHECK(ring_empty(&ring));
        CHECK(!ring_full(&ring));
        ring_free(&ring);
    }
}

static void test_empty_ring(void)
{
    Ring ring;
    int value = 777;

    CHECK(ring_init(&ring, 4));
    CHECK(ring_size(&ring) == 0);
    CHECK(ring_capacity(&ring) == 4);
    CHECK(ring_empty(&ring));
    CHECK(!ring_full(&ring));
    CHECK(!ring_pop(&ring, &value));
    CHECK(value == 777);
    CHECK(!ring_front(&ring, &value));
    CHECK(value == 777);
    CHECK(!ring_back(&ring, &value));
    CHECK(value == 777);
    ring_clear(&ring);
    CHECK(ring_size(&ring) == 0);
    CHECK(ring.head == 0);
    CHECK(ring.tail == 0);
    ring_free(&ring);
}

static void test_push_pop_order(void)
{
    Ring ring;
    int expected[MEDIUM_VALUES];
    int value = 0;

    CHECK(ring_init(&ring, 4));
    CHECK(ring_push(&ring, 10));
    CHECK(ring_push(&ring, 20));
    CHECK(ring_push(&ring, 30));
    CHECK(ring_size(&ring) == 3);
    CHECK(ring_front(&ring, &value) && value == 10);
    CHECK(ring_back(&ring, &value) && value == 30);
    CHECK(ring_push(&ring, 40));
    CHECK(ring_full(&ring));
    CHECK(!ring_push(&ring, 50));
    CHECK(ring_size(&ring) == 4);
    CHECK(ring_front(&ring, &value) && value == 10);
    expected[0] = 10;
    expected[1] = 20;
    expected[2] = 30;
    expected[3] = 40;
    check_contents_at(&ring, expected, MEDIUM_VALUES, __LINE__);
    CHECK(ring_pop(&ring, &value) && value == 10);
    CHECK(ring_pop(&ring, &value) && value == 20);
    CHECK(ring_pop(&ring, &value) && value == 30);
    CHECK(ring_pop(&ring, &value) && value == 40);
    CHECK(ring_empty(&ring));
    CHECK(!ring_pop(&ring, &value) && value == 40);
    ring_free(&ring);
}

static void test_wraparound(void)
{
    Ring ring;
    int expected[MEDIUM_VALUES];
    int value = 0;

    CHECK(ring_init(&ring, WRAP_CAPACITY));
    CHECK(ring_push(&ring, 10));
    CHECK(ring_push(&ring, 20));
    CHECK(ring_push(&ring, 30));
    CHECK(ring_pop(&ring, &value) && value == 10);
    CHECK(ring_push(&ring, 40));
    CHECK(ring_push(&ring, 50));
    CHECK(ring_full(&ring));
    expected[0] = 20;
    expected[1] = 30;
    expected[2] = 40;
    expected[3] = 50;
    check_contents_at(&ring, expected, MEDIUM_VALUES, __LINE__);
    CHECK(ring.tail == 1);
    CHECK(ring.head == 1);
    check_structure_at(&ring, __LINE__);
    CHECK(ring_pop(&ring, &value) && value == 20);
    CHECK(ring_push(&ring, 60));
    expected[0] = 30;
    expected[1] = 40;
    expected[2] = 50;
    expected[3] = 60;
    check_contents_at(&ring, expected, MEDIUM_VALUES, __LINE__);
    CHECK(ring_pop(&ring, &value) && value == 30);
    CHECK(ring_pop(&ring, &value) && value == 40);
    CHECK(ring_pop(&ring, &value) && value == 50);
    CHECK(ring_pop(&ring, &value) && value == 60);
    CHECK(ring_empty(&ring));
    ring_free(&ring);
}

/* Every cycle fills the ring, checks the order, drains it and refills it, so
 * head and tail pass the end of the buffer many times. */
static void test_repeated_wrap(void)
{
    Ring ring;
    size_t cycle;
    size_t index;
    int value = 0;

    CHECK(ring_init(&ring, WRAP_CAPACITY));
    for (cycle = 0; cycle < (size_t)WRAP_CYCLES; ++cycle) {
        for (index = 0; index < (size_t)WRAP_CAPACITY; ++index) {
            CHECK(ring_push(&ring, (int)(cycle * WRAP_CAPACITY + index)));
        }
        CHECK(ring_full(&ring));
        for (index = 0; index < (size_t)WRAP_CAPACITY; ++index) {
            CHECK(ring_pop(&ring, &value));
            CHECK(value == (int)(cycle * WRAP_CAPACITY + index));
        }
        CHECK(ring_empty(&ring));
        check_structure_at(&ring, __LINE__);
        if (failures != 0)
            break;
    }
    ring_free(&ring);
}

static void test_capacity_one(void)
{
    Ring ring;
    int value = 0;

    CHECK(ring_init(&ring, 1));
    CHECK(ring_empty(&ring));
    CHECK(!ring_full(&ring));
    CHECK(ring_push(&ring, 7));
    CHECK(ring_full(&ring));
    CHECK(!ring_push(&ring, 8));
    CHECK(ring_front(&ring, &value) && value == 7);
    CHECK(ring_back(&ring, &value) && value == 7);
    CHECK(ring_pop(&ring, &value) && value == 7);
    CHECK(ring_empty(&ring));
    CHECK(!ring_pop(&ring, &value));
    CHECK(ring_push(&ring, 9));
    CHECK(ring_pop(&ring, &value) && value == 9);
    ring_free(&ring);
}

static void test_clear_and_free(void)
{
    Ring ring;
    int value = 0;

    CHECK(ring_init(&ring, 4));
    CHECK(ring_push(&ring, 1));
    CHECK(ring_push(&ring, 2));
    CHECK(ring_pop(&ring, &value) && value == 1);
    ring_clear(&ring);
    CHECK(ring_size(&ring) == 0);
    CHECK(ring_capacity(&ring) == 4);
    CHECK(ring.head == 0);
    CHECK(ring.tail == 0);
    CHECK(ring_empty(&ring));
    CHECK(ring_push(&ring, 3));
    CHECK(ring_pop(&ring, &value) && value == 3);
    ring_free(&ring);
    check_zeroed_at(&ring, __LINE__);
    ring_free(&ring);
    check_zeroed_at(&ring, __LINE__);
    CHECK(ring_init(&ring, 2));
    CHECK(ring_push(&ring, 4));
    CHECK(ring_pop(&ring, &value) && value == 4);
    ring_free(&ring);
}

/* Every power-of-two capacity from 1 to 1024 fills, wraps and drains. */
static void test_capacities(void)
{
    Ring ring;
    size_t capacity;
    size_t index;
    int value = 0;

    for (capacity = FIRST_CAPACITY; capacity <= LAST_CAPACITY;
         capacity *= 2) {
        CHECK(ring_init(&ring, capacity));
        CHECK(ring_capacity(&ring) == capacity);
        for (index = 0; index < capacity; ++index) {
            CHECK(ring_push(&ring, (int)(index + 1)));
            CHECK(ring_front(&ring, &value) && value == 1);
            CHECK(ring_back(&ring, &value) && value == (int)(index + 1));
        }
        CHECK(ring_full(&ring));
        CHECK(!ring_push(&ring, 0));
        for (index = 0; index < capacity; ++index) {
            CHECK(ring_pop(&ring, &value));
            CHECK(value == (int)(index + 1));
        }
        CHECK(ring_empty(&ring));
        if (failures != 0)
            break;
        ring_free(&ring);
    }
}

/* The operations and values the demo prints, checked as a unit. */
static void test_demo_contract(void)
{
    Ring ring;
    int expected[MEDIUM_VALUES];
    int value = 0;

    CHECK(ring_init(&ring, 4));
    CHECK(ring_push(&ring, 10));
    CHECK(ring_push(&ring, 20));
    CHECK(ring_push(&ring, 30));
    CHECK(ring_size(&ring) == 3);
    CHECK(ring_front(&ring, &value) && value == 10);
    CHECK(ring_back(&ring, &value) && value == 30);
    CHECK(ring_pop(&ring, &value) && value == 10);
    CHECK(ring_front(&ring, &value) && value == 20);
    CHECK(ring_push(&ring, 40));
    CHECK(ring_push(&ring, 50));
    CHECK(ring_full(&ring));
    CHECK(!ring_push(&ring, 60));
    CHECK(ring_size(&ring) == 4);
    CHECK(ring_front(&ring, &value) && value == 20);
    CHECK(ring_pop(&ring, &value) && value == 20);
    CHECK(ring_front(&ring, &value) && value == 30);
    CHECK(ring_push(&ring, 60));
    CHECK(ring_back(&ring, &value) && value == 60);
    expected[0] = 30;
    expected[1] = 40;
    expected[2] = 50;
    expected[3] = 60;
    check_contents_at(&ring, expected, MEDIUM_VALUES, __LINE__);
    CHECK(ring_pop(&ring, &value) && value == 30);
    CHECK(ring_pop(&ring, &value) && value == 40);
    CHECK(ring_pop(&ring, &value) && value == 50);
    CHECK(ring_pop(&ring, &value) && value == 60);
    CHECK(ring_empty(&ring));
    ring_free(&ring);
}

static void check_matches_model_at(const Ring *ring, int line)
{
    check(ring->size == model_size, "size matches the model", line);
    if (ring->size != model_size)
        return;
    check_contents_at(ring, model, model_size, line);
    check_structure_at(ring, line);
}

/* 100,000 random operations against the int-queue model. */
static void test_differential_random(void)
{
    Ring ring;
    size_t step;
    int value = 0;

    model_size = 0;
    CHECK(ring_init(&ring, RANDOM_CAPACITY));
    for (step = 0; step < (size_t)OPS; ++step) {
        unsigned action = next_below(100);

        if (action < 40) {
            int pushed = (int)next_below(VALUE_LIMIT) + 1;

            if (model_size < (size_t)RANDOM_CAPACITY) {
                CHECK(ring_push(&ring, pushed));
                model[model_size] = pushed;
                model_size++;
            } else {
                CHECK(!ring_push(&ring, pushed));
            }
        } else if (action < 65) {
            bool expected = model_size > 0;
            bool got = ring_pop(&ring, &value);

            CHECK(got == expected);
            if (expected) {
                CHECK(value == model[0]);
                for (size_t index = 1; index < model_size; ++index)
                    model[index - 1] = model[index];
                model_size--;
            }
        } else if (action < 75) {
            bool expected = model_size > 0;
            int saved = value;
            bool got = ring_front(&ring, &value);

            CHECK(got == expected);
            if (expected)
                CHECK(value == model[0]);
            else
                CHECK(value == saved);
        } else if (action < 85) {
            bool expected = model_size > 0;
            int saved = value;
            bool got = ring_back(&ring, &value);

            CHECK(got == expected);
            if (expected)
                CHECK(value == model[model_size - 1]);
            else
                CHECK(value == saved);
        } else if (action < 90) {
            ring_clear(&ring);
            model_size = 0;
        } else {
            CHECK(ring_size(&ring) == model_size);
            CHECK(ring_empty(&ring) == (model_size == 0));
            CHECK(ring_full(&ring) ==
                  (model_size == (size_t)RANDOM_CAPACITY));
        }
        CHECK(ring_size(&ring) == model_size);
        check_structure_at(&ring, __LINE__);
        if ((step + 1) % (size_t)CHECK_EVERY_OPS == 0)
            check_matches_model_at(&ring, __LINE__);
        if (failures != 0)
            break;
    }
    check_matches_model_at(&ring, __LINE__);
    ring_free(&ring);
}

int main(void)
{
    test_init_validation();
    test_empty_ring();
    test_push_pop_order();
    test_wraparound();
    test_repeated_wrap();
    test_capacity_one();
    test_clear_and_free();
    test_capacities();
    test_demo_contract();
    test_differential_random();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_ring: all tests passed");
    return EXIT_SUCCESS;
}
