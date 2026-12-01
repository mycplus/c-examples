/* ring.c - a fixed-capacity ring buffer of int values with mask indexing.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic ring.c -o ring
 *
 * A Ring owns one heap buffer of a power-of-two capacity. head is the next
 * slot to write, tail is the next slot to read, and size counts the values
 * stored, so a full ring (size == capacity) is different from an empty one
 * (size == 0). The index wraps with index & (capacity - 1): for a power of
 * two that AND is a bit-for-bit shortcut for the modulo, and init rejects any
 * other capacity so the shortcut always holds.
 *
 * There is no allocation after init: push fails when the ring is full and pop
 * fails when it is empty. front and back report the oldest and the newest
 * values and fail on the empty ring. clear drops every value and puts both
 * indexes back to zero; the buffer and the capacity stay for reuse.
 *
 * main() prints the demo whose output the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int *data;
    size_t capacity;
    size_t mask;   /* capacity - 1: index & mask replaces index % capacity */
    size_t head;   /* next slot to write */
    size_t tail;   /* next slot to read */
    size_t size;   /* stored values */
} Ring;

/* A capacity is usable only when it is a nonzero power of two. Zero has no
 * valid mask (capacity - 1 underflows to SIZE_MAX) and any other value makes
 * the mask collide slots. */
static bool is_power_of_two(size_t capacity)
{
    return capacity != 0 && (capacity & (capacity - 1)) == 0;
}

/* Allocates capacity slots and starts the ring empty. Returns false for an
 * invalid capacity or a failed allocation and leaves a zeroed structure. */
bool ring_init(Ring *ring, size_t capacity)
{
    ring->data = NULL;
    ring->capacity = 0;
    ring->mask = 0;
    ring->head = 0;
    ring->tail = 0;
    ring->size = 0;
    if (!is_power_of_two(capacity))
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

/* Releases the buffer and leaves a zeroed structure that can be reused. */
void ring_free(Ring *ring)
{
    free(ring->data);
    ring->data = NULL;
    ring->capacity = 0;
    ring->mask = 0;
    ring->head = 0;
    ring->tail = 0;
    ring->size = 0;
}

/* Writes value at head and advances head. Returns false when the ring is full
 * and changes nothing then. */
bool ring_push(Ring *ring, int value)
{
    if (ring->size == ring->capacity)
        return false;
    ring->data[ring->head] = value;
    ring->head = (ring->head + 1) & ring->mask;
    ring->size++;
    return true;
}

/* Reads the oldest value into *value and advances tail. Returns false when the
 * ring is empty and writes nothing then. */
bool ring_pop(Ring *ring, int *value)
{
    if (ring->size == 0)
        return false;
    *value = ring->data[ring->tail];
    ring->tail = (ring->tail + 1) & ring->mask;
    ring->size--;
    return true;
}

/* Oldest value, absent on the empty ring. */
bool ring_front(const Ring *ring, int *value)
{
    if (ring->size == 0)
        return false;
    *value = ring->data[ring->tail];
    return true;
}

/* Newest value, absent on the empty ring. */
bool ring_back(const Ring *ring, int *value)
{
    if (ring->size == 0)
        return false;
    *value = ring->data[(ring->head + ring->capacity - 1) & ring->mask];
    return true;
}

/* The maintained count of stored values, never a scan of the buffer. */
size_t ring_size(const Ring *ring)
{
    return ring->size;
}

size_t ring_capacity(const Ring *ring)
{
    return ring->capacity;
}

bool ring_empty(const Ring *ring)
{
    return ring->size == 0;
}

bool ring_full(const Ring *ring)
{
    return ring->size == ring->capacity;
}

/* Drops every value and resets both indexes; the buffer is kept for reuse. */
void ring_clear(Ring *ring)
{
    ring->head = 0;
    ring->tail = 0;
    ring->size = 0;
}

static void demo_fail(const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    exit(EXIT_FAILURE);
}

static int demo_front(const Ring *ring)
{
    int value = 0;
    if (!ring_front(ring, &value))
        demo_fail("front");
    return value;
}

static int demo_back(const Ring *ring)
{
    int value = 0;
    if (!ring_back(ring, &value))
        demo_fail("back");
    return value;
}

int main(void)
{
    Ring ring;
    int value = 0;

    if (!ring_init(&ring, 4))
        demo_fail("init");
    puts("circular buffer, capacity 4, mask indexing");

    if (!ring_push(&ring, 10) || !ring_push(&ring, 20) ||
        !ring_push(&ring, 30))
        demo_fail("push 10, 20, 30");
    printf("push 10, 20, 30 -> size %zu, front %d, back %d\n",
           ring_size(&ring), demo_front(&ring), demo_back(&ring));

    if (!ring_pop(&ring, &value))
        demo_fail("pop");
    printf("pop -> %d, size %zu, front %d\n", value, ring_size(&ring),
           demo_front(&ring));

    if (!ring_push(&ring, 40) || !ring_push(&ring, 50))
        demo_fail("push 40, 50");
    printf("push 40, 50 -> size %zu, full %s\n", ring_size(&ring),
           ring_full(&ring) ? "true" : "false");

    if (ring_push(&ring, 60))
        demo_fail("push 60 should be rejected");
    printf("push 60 -> rejected, size %zu, front %d\n", ring_size(&ring),
           demo_front(&ring));

    if (!ring_pop(&ring, &value))
        demo_fail("pop");
    printf("pop -> %d, size %zu, front %d\n", value, ring_size(&ring),
           demo_front(&ring));

    if (!ring_push(&ring, 60))
        demo_fail("push 60");
    printf("push 60 -> size %zu, back %d\n", ring_size(&ring),
           demo_back(&ring));

    fputs("pop all:", stdout);
    while (ring_pop(&ring, &value))
        printf(" %d", value);
    printf(" -> size %zu, empty %s\n", ring_size(&ring),
           ring_empty(&ring) ? "true" : "false");

    ring_free(&ring);
    return EXIT_SUCCESS;
}
