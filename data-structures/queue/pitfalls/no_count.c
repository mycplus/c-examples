/* no_count.c - the bug: a ring queue that tracks only head and tail. Empty
 * and full both mean head == tail, so after capacity pushes the queue reports
 * itself empty. The program prints what the wrong queue says.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic no_count.c -o no_count
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 4 };

typedef struct {
    int    items[CAPACITY];
    size_t head;
    size_t tail;
} HeadTailRing;

static void ring_init(HeadTailRing *q)
{
    q->head = 0;
    q->tail = 0;
}

static bool ring_empty(const HeadTailRing *q)
{
    return q->head == q->tail;
}

/* There is no count and no flag: the ring cannot tell full from empty. */
static void ring_push(HeadTailRing *q, int value)
{
    q->items[q->tail] = value;
    q->tail = (q->tail + 1) % CAPACITY;
}

static bool ring_pop(HeadTailRing *q, int *out)
{
    if (ring_empty(q))
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % CAPACITY;
    return true;
}

int main(void)
{
    HeadTailRing q;
    ring_init(&q);
    for (int value = 1; value <= CAPACITY; ++value)
        ring_push(&q, value);
    int out = 0;
    bool popped = ring_pop(&q, &out);
    printf("no_count: a ring that tracks only head and tail\n");
    printf("capacity %d, after %d pushes: empty %s, pop -> %s\n",
           CAPACITY, CAPACITY,
           ring_empty(&q) ? "true" : "false",
           popped ? "a value" : "false");
    return EXIT_SUCCESS;
}
