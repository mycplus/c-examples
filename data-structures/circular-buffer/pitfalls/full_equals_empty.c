/* full_equals_empty.c - the bug: a ring with head and tail counters but no
 * count cannot tell full from empty.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic full_equals_empty.c -o
 * full_equals_empty
 *
 * Four pushes into a four-slot ring leave head == tail, the condition the ring
 * reads as empty, so a full ring reports empty and pop refuses to return the
 * four stored values. The next push then treats the ring as writable and
 * overwrites the oldest value, which is silently lost: head == tail is
 * ambiguous, and only a counter (or one reserved slot) resolves it.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

enum { CAPACITY = 4 };

typedef struct {
    int data[CAPACITY];
    size_t head;
    size_t tail;
} BrokenRing;

static bool ring_empty(const BrokenRing *ring)
{
    return ring->head == ring->tail;
}

/* The bug: push never checks whether the ring is full. */
static void ring_push(BrokenRing *ring, int value)
{
    ring->data[ring->head] = value;
    ring->head = (ring->head + 1) & (CAPACITY - 1);
}

static bool ring_pop(BrokenRing *ring, int *value)
{
    if (ring_empty(ring))
        return false;
    *value = ring->data[ring->tail];
    ring->tail = (ring->tail + 1) & (CAPACITY - 1);
    return true;
}

int main(void)
{
    BrokenRing ring = {{0}, 0, 0};
    int value = 0;
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("full_equals_empty: no count, so head == tail means full and empty");
    for (index = 0; index < (size_t)CAPACITY; ++index)
        ring_push(&ring, (int)(10 * (index + 1)));
    printf("capacity %d, after %d pushes: empty %s, pop -> %s\n", CAPACITY,
           CAPACITY, ring_empty(&ring) ? "true" : "false",
           ring_pop(&ring, &value) ? "true" : "false");
    ring_push(&ring, 50);
    fputs("push 50 overwrites 10, the oldest value:", stdout);
    for (index = 0; index < (size_t)CAPACITY; ++index)
        printf(" %d", ring.data[index]);
    putchar('\n');
    return 0;
}
