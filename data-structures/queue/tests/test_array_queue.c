/* Tests for src/array_queue.c: the growable circular ArrayQueue and the fixed
 * capacity RingQueue. The source file is included with main() renamed, so the
 * tests exercise the same file the article shows. */
#define main array_queue_demo_main
#include "../src/array_queue.c"
#undef main

#include <limits.h>

static int failures = 0;
static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* Small deterministic generator so every platform sees the same sequence. */
static unsigned long long rng_state = 88172645463325252ULL;
static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

/* Includes INT_MIN, INT_MAX, 0 and small repeated values. */
static int random_value(unsigned long long r)
{
    if (r % 17 == 0)
        return INT_MIN;
    if (r % 19 == 0)
        return INT_MAX;
    if (r % 23 == 0)
        return 0;
    if (r % 5 == 0)
        return (int)(r % 7) - 3;           /* values already present */
    return (int)(r >> 33);
}

static void test_empty(void)
{
    ArrayQueue q;
    aq_init(&q);
    int out = 12345;
    CHECK(aq_empty(&q));
    CHECK(aq_size(&q) == 0);
    CHECK(!aq_pop(&q, &out));
    CHECK(!aq_front(&q, &out));
    CHECK(out == 12345);                   /* untouched on failure */
    CHECK(q.items == NULL && q.capacity == 0);
    aq_free(&q);

    RingQueue r;
    CHECK(!rq_init(&r, 0));                /* a ring needs at least one slot */
    CHECK(rq_init(&r, 4));
    CHECK(rq_empty(&r));
    CHECK(!rq_full(&r));
    CHECK(rq_size(&r) == 0);
    out = 12345;
    CHECK(!rq_pop(&r, &out));
    CHECK(!rq_front(&r, &out));
    CHECK(out == 12345);
    rq_free(&r);
}

/* Fill the ring, pop the head, push until the tail wraps, then push once more:
 * the block doubles and the copy must put the wrapped run back in FIFO order.
 * This is the test that the wrapped_growth pitfall fails. */
static void test_growth_after_wrap(void)
{
    enum { MODEL_MAX = 32 };
    int model[MODEL_MAX];
    size_t head = 0, count = 0;

    ArrayQueue q;
    aq_init(&q);
    for (int value = 1; value <= 8; ++value) {
        CHECK(aq_push(&q, value));
        model[head + count++] = value;
    }
    CHECK(q.capacity == 8);
    int out = 0;
    for (int i = 0; i < 3; ++i) {
        CHECK(aq_pop(&q, &out));
        CHECK(out == model[head++]);
        count--;
    }
    int value = 9;
    while (count < (size_t)8) {            /* the tail wraps to the front */
        CHECK(aq_push(&q, value));
        model[head + count++] = value++;
    }
    CHECK(aq_push(&q, 12));                /* count == capacity: grows */
    model[head + count++] = 12;
    CHECK(q.capacity == 16);
    CHECK(aq_size(&q) == 9);
    while (count > 0) {
        CHECK(aq_pop(&q, &out));
        CHECK(out == model[head++]);
        count--;
    }
    CHECK(aq_empty(&q));
    aq_free(&q);
}

/* 200,000 random pushes and pops on the growable queue, checked against a
 * plain array model. */
static void test_differential_array(void)
{
    enum { OPS = 200000, MODEL_MAX = 200000 };
    static int model[MODEL_MAX];
    size_t head = 0, count = 0;

    ArrayQueue q;
    aq_init(&q);
    for (int i = 0; i < OPS; ++i) {
        unsigned long long r = next_rand();
        if (r % 3 != 0) {
            int value = random_value(r);
            CHECK(aq_push(&q, value));
            model[head + count++] = value;
        } else {
            int out = 0;
            bool got = aq_pop(&q, &out);
            CHECK(got == (count > 0));
            if (count > 0) {
                CHECK(out == model[head++]);
                count--;
            }
        }
        CHECK(aq_size(&q) == count);
    }
    int out = 0;
    while (count > 0) {
        CHECK(aq_pop(&q, &out));
        CHECK(out == model[head++]);
        count--;
    }
    CHECK(aq_empty(&q));
    aq_free(&q);
}

/* The same random comparison for a capacity-8 ring: a failed push means the
 * ring is full. */
static void test_differential_ring(void)
{
    enum { OPS = 200000, RING = 8 };
    int model[RING];
    size_t head = 0, count = 0;

    RingQueue q;
    CHECK(rq_init(&q, RING));
    for (int i = 0; i < OPS; ++i) {
        unsigned long long r = next_rand();
        if (r % 3 != 0) {
            int value = random_value(r);
            bool pushed = rq_push(&q, value);
            CHECK(pushed == (count < (size_t)RING));
            if (pushed) {
                model[(head + count) % RING] = value;
                count++;
            }
        } else {
            int out = 0;
            bool got = rq_pop(&q, &out);
            CHECK(got == (count > 0));
            if (count > 0) {
                CHECK(out == model[head]);
                head = (head + 1) % RING;
                count--;
            }
        }
        CHECK(rq_size(&q) == count);
        CHECK(rq_size(&q) <= (size_t)RING);
        CHECK(rq_full(&q) == (count == (size_t)RING));
    }
    while (count > 0) {
        int out = 0;
        CHECK(rq_pop(&q, &out));
        CHECK(out == model[head]);
        head = (head + 1) % RING;
        count--;
    }
    CHECK(rq_empty(&q));
    rq_free(&q);
}

/* Capacity is the number of slots, not one less: all 8 fill. A full ring is
 * then drained and refilled 100,000 times. */
static void test_ring_capacity(void)
{
    RingQueue q;
    CHECK(rq_init(&q, 8));
    for (int value = 1; value <= 8; ++value)
        CHECK(rq_push(&q, value));
    CHECK(rq_full(&q));
    CHECK(rq_size(&q) == 8);
    CHECK(!rq_push(&q, 99));               /* full: push fails */

    int out = 0;
    CHECK(rq_pop(&q, &out));
    CHECK(out == 1);
    CHECK(!rq_full(&q));
    CHECK(rq_size(&q) == 7);
    CHECK(rq_push(&q, 9));
    CHECK(rq_full(&q));

    for (int i = 0; i < 100000; ++i) {
        /* The first eight pops drain 2 to 9, then the values pushed by the
         * loop itself come out in order. */
        int expected = i < 8 ? 2 + i : 992 + i;
        CHECK(rq_pop(&q, &out));
        CHECK(out == expected);
        CHECK(rq_push(&q, 1000 + i));
        CHECK(rq_size(&q) == 8);
    }
    rq_free(&q);
}

int main(void)
{
    test_empty();
    test_growth_after_wrap();
    test_differential_array();
    test_differential_ring();
    test_ring_capacity();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("array_queue: all tests passed");
    return EXIT_SUCCESS;
}
