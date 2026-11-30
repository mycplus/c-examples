/* Tests for src/linked_queue.c. The source file is included with main()
 * renamed, so the tests exercise the same file the article shows. */
#define main linked_queue_demo_main
#include "../src/linked_queue.c"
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

static unsigned long long rng_state = 88172645463325252ULL;
static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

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
    LinkedQueue q;
    lq_init(&q);
    int out = 12345;
    CHECK(lq_empty(&q));
    CHECK(lq_size(&q) == 0);
    CHECK(!lq_pop(&q, &out));
    CHECK(!lq_front(&q, &out));
    CHECK(out == 12345);                   /* untouched on failure */
    CHECK(q.head == NULL && q.tail == NULL);
    lq_free(&q);
}

static void test_fifo(void)
{
    LinkedQueue q;
    lq_init(&q);
    CHECK(lq_push(&q, 10));
    CHECK(lq_push(&q, 20));
    CHECK(lq_push(&q, 30));
    CHECK(lq_size(&q) == 3);
    int out = 0;
    CHECK(lq_front(&q, &out) && out == 10);
    CHECK(lq_pop(&q, &out) && out == 10);
    CHECK(lq_pop(&q, &out) && out == 20);
    CHECK(lq_front(&q, &out) && out == 30);
    CHECK(lq_push(&q, 40));
    CHECK(lq_pop(&q, &out) && out == 30);
    CHECK(lq_pop(&q, &out) && out == 40);
    CHECK(!lq_pop(&q, &out));
    CHECK(lq_empty(&q));
    CHECK(q.tail == NULL);
    lq_free(&q);
}

/* 200,000 random pushes and pops, checked against a plain array model. */
static void test_differential(void)
{
    enum { OPS = 200000, MODEL_MAX = 200000 };
    static int model[MODEL_MAX];
    size_t head = 0, count = 0;

    LinkedQueue q;
    lq_init(&q);
    for (int i = 0; i < OPS; ++i) {
        unsigned long long r = next_rand();
        if (r % 3 != 0) {
            int value = random_value(r);
            CHECK(lq_push(&q, value));
            model[head + count++] = value;
        } else {
            int out = 0;
            bool got = lq_pop(&q, &out);
            CHECK(got == (count > 0));
            if (count > 0) {
                CHECK(out == model[head++]);
                count--;
            }
        }
        CHECK(lq_size(&q) == count);
    }
    lq_free(&q);                           /* frees the remaining nodes */
    CHECK(lq_empty(&q) && q.head == NULL && q.tail == NULL);
}

/* One million nodes, then free: must not recurse and must not leak (the
 * sanitizer job runs this under LeakSanitizer). */
static void test_large_free(void)
{
    LinkedQueue q;
    lq_init(&q);
    for (int i = 0; i < 1000000; ++i)
        CHECK(lq_push(&q, i));
    CHECK(lq_size(&q) == 1000000);
    int out = 0;
    CHECK(lq_front(&q, &out) && out == 0);
    lq_free(&q);
    CHECK(q.head == NULL && q.tail == NULL && q.size == 0);
}

int main(void)
{
    test_empty();
    test_fifo();
    test_differential();
    test_large_free();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("linked_queue: all tests passed");
    return EXIT_SUCCESS;
}
