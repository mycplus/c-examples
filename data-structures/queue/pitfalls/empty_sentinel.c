/* empty_sentinel.c - the bug: pop returns -1 for an empty queue, so a stored
 * -1 and an empty queue look the same to the caller. The program shows the
 * two pops that cannot be told apart.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic empty_sentinel.c -o empty_sentinel
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 4, EMPTY = -1 };

typedef struct {
    int    items[CAPACITY];
    size_t head;
    size_t count;
} SentinelRing;

static void ring_init(SentinelRing *q)
{
    q->head = 0;
    q->count = 0;
}

static void ring_push(SentinelRing *q, int value)
{
    q->items[(q->head + q->count) % CAPACITY] = value;
    q->count++;
}

/* No bool: the caller gets a value, and -1 is both the sentinel and a legal
 * element, so an empty queue and a stored -1 are indistinguishable. */
static int ring_pop(SentinelRing *q)
{
    if (q->count == 0)
        return EMPTY;
    int value = q->items[q->head];
    q->head = (q->head + 1) % CAPACITY;
    q->count--;
    return value;
}

int main(void)
{
    SentinelRing q;
    ring_init(&q);
    printf("empty_sentinel: pop returns %d for an empty queue\n", EMPTY);

    ring_push(&q, EMPTY);                  /* a real element: -1 */
    int stored = ring_pop(&q);
    int missing = ring_pop(&q);

    printf("stored %d: pop -> %d, empty now %s\n",
           EMPTY, stored, stored == EMPTY ? "true" : "false");
    printf("empty queue: pop -> %d\n", missing);
    printf("cannot tell the two apart: %s\n",
           stored == missing ? "true" : "false");
    return EXIT_SUCCESS;
}
