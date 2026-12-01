/* spsc_bench.c - timed handoff of int values through a lock-free SPSC ring and
 * through a pthread-mutex-protected ring.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic -pthread spsc_bench.c -o
 * spsc_bench
 *
 * One producer thread pushes 20,000,000 values and one consumer thread pops
 * them, once through the lock-free ring from src/spsc_ring.c and once through a
 * ring whose push and pop hold a pthread mutex. The timed region runs from just
 * before the threads start to just after both joins, so it covers the whole
 * handoff. Both runs carry the same values and must produce the same checksum
 * and the same order, which the program checks before it prints the table.
 */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "spsc_ring.c"

enum { CAPACITY = 1024, ITEMS = 20000000 };

typedef enum { LOCK_FREE, MUTEX_LOCKED } RingKind;

/* The pthread-mutex ring: the same count-based fixed ring as the article's
 * Ring, but push and pop run under a mutex instead of atomics. */
typedef struct {
    int *data;
    size_t capacity;
    size_t mask;
    size_t size;
    size_t head;
    size_t tail;
    pthread_mutex_t mutex;
} MutexRing;

typedef struct {
    SpscRing spsc;
    MutexRing mutex;
    RingKind kind;
    size_t items;
    unsigned long long checksum;   /* written by the consumer only */
    bool order_ok;                 /* written by the consumer only */
} Work;

static bool mutex_ring_init(MutexRing *ring, size_t capacity)
{
    ring->data = NULL;
    ring->capacity = 0;
    ring->mask = 0;
    ring->size = 0;
    ring->head = 0;
    ring->tail = 0;
    if (capacity == 0 || (capacity & (capacity - 1)) != 0)
        return false;
    ring->data = malloc(capacity * sizeof *ring->data);
    if (ring->data == NULL)
        return false;
    if (pthread_mutex_init(&ring->mutex, NULL) != 0) {
        free(ring->data);
        ring->data = NULL;
        return false;
    }
    ring->capacity = capacity;
    ring->mask = capacity - 1;
    return true;
}

static void mutex_ring_free(MutexRing *ring)
{
    (void)pthread_mutex_destroy(&ring->mutex);
    free(ring->data);
    ring->data = NULL;
    ring->capacity = 0;
    ring->mask = 0;
    ring->size = 0;
    ring->head = 0;
    ring->tail = 0;
}

static bool mutex_ring_push(MutexRing *ring, int value)
{
    bool pushed = false;

    (void)pthread_mutex_lock(&ring->mutex);
    if (ring->size < ring->capacity) {
        ring->data[ring->head] = value;
        ring->head = (ring->head + 1) & ring->mask;
        ring->size++;
        pushed = true;
    }
    (void)pthread_mutex_unlock(&ring->mutex);
    return pushed;
}

static bool mutex_ring_pop(MutexRing *ring, int *value)
{
    bool popped = false;

    (void)pthread_mutex_lock(&ring->mutex);
    if (ring->size > 0) {
        *value = ring->data[ring->tail];
        ring->tail = (ring->tail + 1) & ring->mask;
        ring->size--;
        popped = true;
    }
    (void)pthread_mutex_unlock(&ring->mutex);
    return popped;
}

/* Pushes 1 through items and spins while the chosen ring is full. */
static void *producer_main(void *argument)
{
    Work *work = argument;
    size_t index;

    for (index = 0; index < work->items; ++index) {
        int value = (int)(index + 1);

        if (work->kind == LOCK_FREE) {
            while (!spsc_push(&work->spsc, value)) {
                /* Spin: the consumer has not made room yet. */
            }
        } else {
            while (!mutex_ring_push(&work->mutex, value)) {
                /* Spin: the consumer has not made room yet. */
            }
        }
    }
    return NULL;
}

/* Pops exactly items values, checks they arrive in order and sums them. */
static void *consumer_main(void *argument)
{
    Work *work = argument;
    size_t received = 0;
    size_t expected = 0;
    bool order_ok = true;
    unsigned long long checksum = 0;

    while (received < work->items) {
        int value = 0;
        bool got;

        if (work->kind == LOCK_FREE)
            got = spsc_pop(&work->spsc, &value);
        else
            got = mutex_ring_pop(&work->mutex, &value);
        if (got) {
            expected++;
            if (value != (int)expected)
                order_ok = false;
            checksum += (unsigned long long)(unsigned)value;
            received++;
        }
    }
    work->checksum = checksum;
    work->order_ok = order_ok;
    return NULL;
}

/* Runs one full produce/consume handoff and times it. */
static bool run_kind(Work *work, RingKind kind, double *time_ms,
                     double *million_per_second)
{
    struct timespec start;
    struct timespec stop;
    pthread_t producer;
    pthread_t consumer;
    double elapsed;

    work->kind = kind;
    work->checksum = 0;
    work->order_ok = false;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0)
        return false;
    if (pthread_create(&consumer, NULL, consumer_main, work) != 0)
        return false;
    if (pthread_create(&producer, NULL, producer_main, work) != 0)
        return false;
    if (pthread_join(producer, NULL) != 0)
        return false;
    if (pthread_join(consumer, NULL) != 0)
        return false;
    if (clock_gettime(CLOCK_MONOTONIC, &stop) != 0)
        return false;
    elapsed = (double)(stop.tv_sec - start.tv_sec) * 1000.0 +
              (double)(stop.tv_nsec - start.tv_nsec) / 1000000.0;
    *time_ms = elapsed;
    *million_per_second = (double)work->items / (elapsed * 1000.0);
    return true;
}

int main(void)
{
    Work work;
    unsigned long long expected;
    unsigned long long lockfree_checksum;
    unsigned long long mutex_checksum;
    bool lockfree_order;
    bool mutex_order;
    double lockfree_ms = 0.0;
    double lockfree_rate = 0.0;
    double mutex_ms = 0.0;
    double mutex_rate = 0.0;

    work.items = ITEMS;
    work.kind = LOCK_FREE;
    work.checksum = 0;
    work.order_ok = false;
    if (!spsc_init(&work.spsc, CAPACITY)) {
        fputs("spsc_bench: could not allocate the lock-free ring\n", stderr);
        return EXIT_FAILURE;
    }
    if (!mutex_ring_init(&work.mutex, CAPACITY)) {
        spsc_free(&work.spsc);
        fputs("spsc_bench: could not allocate the mutex ring\n", stderr);
        return EXIT_FAILURE;
    }
    expected = (unsigned long long)ITEMS * (ITEMS + 1) / 2;

    if (!run_kind(&work, LOCK_FREE, &lockfree_ms, &lockfree_rate)) {
        spsc_free(&work.spsc);
        mutex_ring_free(&work.mutex);
        fputs("spsc_bench: the lock-free run failed\n", stderr);
        return EXIT_FAILURE;
    }
    lockfree_checksum = work.checksum;
    lockfree_order = work.order_ok;
    if (!run_kind(&work, MUTEX_LOCKED, &mutex_ms, &mutex_rate)) {
        spsc_free(&work.spsc);
        mutex_ring_free(&work.mutex);
        fputs("spsc_bench: the mutex run failed\n", stderr);
        return EXIT_FAILURE;
    }
    mutex_checksum = work.checksum;
    mutex_order = work.order_ok;
    spsc_free(&work.spsc);
    mutex_ring_free(&work.mutex);

    if (lockfree_checksum != expected || mutex_checksum != expected ||
        lockfree_checksum != mutex_checksum || !lockfree_order || !mutex_order) {
        fprintf(stderr,
                "spsc_bench: lock-free checksum %llu (order %s), mutex "
                "checksum %llu (order %s), expected %llu\n",
                lockfree_checksum, lockfree_order ? "ok" : "broken",
                mutex_checksum, mutex_order ? "ok" : "broken", expected);
        return EXIT_FAILURE;
    }

    puts("20,000,000 items, one producer and one consumer");
    puts("implementation  time_ms  million_items_per_second");
    printf("%-14s  %7.1f  %24.2f\n", "lock-free", lockfree_ms,
           lockfree_rate);
    printf("%-14s  %7.1f  %24.2f\n", "mutex", mutex_ms, mutex_rate);
    return EXIT_SUCCESS;
}
