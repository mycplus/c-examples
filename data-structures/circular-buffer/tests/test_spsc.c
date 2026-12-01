/* test_spsc.c - tests for src/spsc_ring.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic -pthread test_spsc.c -o
 * test_spsc
 * ThreadSanitizer: gcc -std=c11 -g -fsanitize=thread -pthread test_spsc.c -o
 * test_spsc_tsan
 *
 * The source file is included, so the test exercises the same code the article
 * shows rather than a copy. The threaded test hands 1,000,000 values from one
 * pthread producer to one pthread consumer, checks that every value arrives in
 * order and that the checksum is the sum of 1 through 1,000,000, and is clean
 * under ThreadSanitizer: all the shared ring state is atomic and every publish
 * and read is ordered with release and acquire.
 */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "../src/spsc_ring.c"

enum {
    THREADED_ITEMS = 1000000,
    THREADED_CAPACITY = 1024,
    SMALL_CAPACITY = 4,
    LARGE_CAPACITY = 1024,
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

static void check_zeroed_at(const SpscRing *ring, int line)
{
    check(ring->data == NULL, "data is NULL", line);
    check(ring->capacity == 0, "capacity is 0", line);
    check(ring->mask == 0, "mask is 0", line);
    check(spsc_size(ring) == 0, "size is 0", line);
    check(spsc_capacity(ring) == 0, "capacity accessor is 0", line);
}

static void test_init_validation(void)
{
    SpscRing ring;
    size_t capacity;
    size_t huge = SIZE_MAX / 2 + 1;   /* a power of two whose bytes overflow */

    CHECK(!spsc_init(&ring, 0));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!spsc_init(&ring, 3));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!spsc_init(&ring, 6));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!spsc_init(&ring, SIZE_MAX / 2));
    check_zeroed_at(&ring, __LINE__);
    CHECK(!spsc_init(&ring, huge));
    check_zeroed_at(&ring, __LINE__);

    for (capacity = 1; capacity <= LARGE_CAPACITY; capacity *= 2) {
        CHECK(spsc_init(&ring, capacity));
        CHECK(spsc_capacity(&ring) == capacity);
        CHECK(ring.mask == capacity - 1);
        CHECK(spsc_size(&ring) == 0);
        spsc_free(&ring);
    }
}

/* The single-threaded contract: full and empty edges, order and wraparound. */
static void test_single_thread(void)
{
    SpscRing ring;
    int value = 777;
    size_t index;

    CHECK(spsc_init(&ring, SMALL_CAPACITY));
    CHECK(spsc_capacity(&ring) == SMALL_CAPACITY);
    CHECK(spsc_size(&ring) == 0);
    CHECK(!spsc_pop(&ring, &value));
    CHECK(value == 777);
    for (index = 0; index < (size_t)SMALL_CAPACITY; ++index) {
        CHECK(spsc_push(&ring, (int)(index + 1)));
        CHECK(spsc_size(&ring) == index + 1);
    }
    CHECK(!spsc_push(&ring, 99));
    CHECK(spsc_size(&ring) == SMALL_CAPACITY);
    for (index = 0; index < (size_t)SMALL_CAPACITY; ++index) {
        CHECK(spsc_pop(&ring, &value));
        CHECK(value == (int)(index + 1));
    }
    CHECK(!spsc_pop(&ring, &value));
    CHECK(spsc_size(&ring) == 0);

    /* A wrapped fill and drain: push, pop, push again until 10,000 values have
     * crossed the ring one at a time. */
    for (index = 0; index < 10000; ++index) {
        CHECK(spsc_push(&ring, (int)(index + 1)));
        CHECK(spsc_pop(&ring, &value));
        CHECK(value == (int)(index + 1));
    }
    CHECK(spsc_size(&ring) == 0);
    spsc_free(&ring);
    check_zeroed_at(&ring, __LINE__);
    spsc_free(&ring);
    CHECK(spsc_init(&ring, 2));
    CHECK(spsc_push(&ring, 42));
    CHECK(spsc_pop(&ring, &value) && value == 42);
    spsc_free(&ring);
}

typedef struct {
    SpscRing *ring;
    size_t items;
    size_t received;             /* written by the consumer only */
    unsigned long long checksum; /* written by the consumer only */
    bool order_ok;               /* written by the consumer only */
} ThreadedRun;

static void *producer_main(void *argument)
{
    ThreadedRun *run = argument;
    size_t index;

    for (index = 0; index < run->items; ++index) {
        int value = (int)(index + 1);

        while (!spsc_push(run->ring, value)) {
            /* Spin: the consumer has not made room yet. */
        }
    }
    return NULL;
}

static void *consumer_main(void *argument)
{
    ThreadedRun *run = argument;
    size_t expected = 0;
    unsigned long long checksum = 0;
    bool order_ok = true;

    while (expected < run->items) {
        int value = 0;

        if (spsc_pop(run->ring, &value)) {
            expected++;
            if (value != (int)expected)
                order_ok = false;
            checksum += (unsigned long long)(unsigned)value;
        }
    }
    run->received = expected;
    run->checksum = checksum;
    run->order_ok = order_ok;
    return NULL;
}

/* One producer and one consumer hand 1,000,000 values through the ring at the
 * same time; every value must arrive, in order, exactly once. This is the
 * program the workflow runs under ThreadSanitizer. */
static void test_threaded(void)
{
    SpscRing ring;
    ThreadedRun run;
    pthread_t producer;
    pthread_t consumer;
    unsigned long long expected_sum =
        (unsigned long long)THREADED_ITEMS * (THREADED_ITEMS + 1) / 2;

    CHECK(spsc_init(&ring, THREADED_CAPACITY));
    run.ring = &ring;
    run.items = THREADED_ITEMS;
    run.received = 0;
    run.checksum = 0;
    run.order_ok = false;
    if (pthread_create(&consumer, NULL, consumer_main, &run) != 0) {
        check(false, "pthread_create(consumer)", __LINE__);
        spsc_free(&ring);
        return;
    }
    if (pthread_create(&producer, NULL, producer_main, &run) != 0) {
        check(false, "pthread_create(producer)", __LINE__);
        (void)pthread_join(consumer, NULL);
        spsc_free(&ring);
        return;
    }
    CHECK(pthread_join(producer, NULL) == 0);
    CHECK(pthread_join(consumer, NULL) == 0);
    CHECK(run.received == (size_t)THREADED_ITEMS);
    CHECK(run.order_ok);
    CHECK(run.checksum == expected_sum);
    CHECK(spsc_size(&ring) == 0);
    spsc_free(&ring);
}

int main(void)
{
    test_init_validation();
    test_single_thread();
    test_threaded();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_spsc: all tests passed");
    return EXIT_SUCCESS;
}
