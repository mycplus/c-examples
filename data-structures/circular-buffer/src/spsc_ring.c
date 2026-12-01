/* spsc_ring.c - a lock-free single-producer/single-consumer ring buffer of int
 * values over C11 atomics.
 * Build (with the bench or the test): gcc -std=c11 -O2 -Wall -Wextra
 * -pedantic -pthread spsc_bench.c -o spsc_bench
 *
 * There is no header: src/spsc_bench.c and tests/test_spsc.c include this file,
 * the way the repository's other experiments include the source they measure.
 *
 * The head and tail counters are free-running atomic_size_t values. The
 * producer increments head, the consumer increments tail, and neither wraps the
 * counter itself: unsigned arithmetic wraps at SIZE_MAX, which is defined, and
 * head - tail still gives the number of stored values. The array index is
 * head & mask or tail & mask, so the slot is chosen without a modulo.
 *
 * The producer writes data[head & mask] and then publishes head with a release
 * store; the consumer loads head with an acquire load before it reads the slot,
 * so the write is visible when the value is. The other direction is symmetric:
 * the consumer reads data[tail & mask], then release-stores tail, and the
 * producer acquire-loads tail before it reuses the slot. Each counter is
 * written by one thread only and loaded by both, so the atomics make the pair
 * race free and the acquire/release pairs make the data handoff safe without a
 * lock.
 *
 * The two counters are held on separate cache lines: the producer and the
 * consumer touch their own counter on every operation, and sharing one line
 * would move it back and forth between the two cores. The _Alignas spelling is
 * C11 and needs no library support.
 *
 * push and pop never block: push returns false when the ring is full, pop
 * returns false when it is empty, and the caller decides whether to spin, drop
 * or wait.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    int *data;
    size_t capacity;
    size_t mask;          /* capacity - 1, the ring's index mask */
    _Alignas(64) _Atomic size_t head;   /* producer side */
    _Alignas(64) _Atomic size_t tail;   /* consumer side */
} SpscRing;

/* Allocates capacity slots and starts the ring empty. Returns false for an
 * invalid capacity (not a nonzero power of two) or a failed allocation. */
bool spsc_init(SpscRing *ring, size_t capacity)
{
    ring->data = NULL;
    ring->capacity = 0;
    ring->mask = 0;
    atomic_init(&ring->head, 0);
    atomic_init(&ring->tail, 0);
    if (capacity == 0 || (capacity & (capacity - 1)) != 0)
        return false;
    if (capacity > SIZE_MAX / sizeof *ring->data)
        return false;
    ring->data = malloc(capacity * sizeof *ring->data);
    if (ring->data == NULL)
        return false;
    ring->capacity = capacity;
    ring->mask = capacity - 1;
    return true;
}

/* Releases the buffer and leaves a zeroed ring that can be reused. Must run
 * only when both threads have stopped using the ring. */
void spsc_free(SpscRing *ring)
{
    free(ring->data);
    ring->data = NULL;
    ring->capacity = 0;
    ring->mask = 0;
    atomic_store_explicit(&ring->head, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->tail, 0, memory_order_relaxed);
}

/* Producer side only. Writes value into the next free slot unless the ring is
 * full. Returns false when full. */
bool spsc_push(SpscRing *ring, int value)
{
    size_t head = atomic_load_explicit(&ring->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
    if (head - tail >= ring->capacity)
        return false;
    ring->data[head & ring->mask] = value;
    atomic_store_explicit(&ring->head, head + 1, memory_order_release);
    return true;
}

/* Consumer side only. Reads the oldest value into *value unless the ring is
 * empty. Returns false when empty and writes nothing then. */
bool spsc_pop(SpscRing *ring, int *value)
{
    size_t tail = atomic_load_explicit(&ring->tail, memory_order_relaxed);
    size_t head = atomic_load_explicit(&ring->head, memory_order_acquire);
    if (tail == head)
        return false;
    *value = ring->data[tail & ring->mask];
    atomic_store_explicit(&ring->tail, tail + 1, memory_order_release);
    return true;
}

/* A snapshot of the stored count. Both threads can call this, but the result
 * is already stale for a concurrent producer or consumer; it is meant for
 * single-threaded inspection. */
size_t spsc_size(const SpscRing *ring)
{
    size_t head = atomic_load_explicit(&ring->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&ring->tail, memory_order_relaxed);
    return head - tail;
}

size_t spsc_capacity(const SpscRing *ring)
{
    return ring->capacity;
}
