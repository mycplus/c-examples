/* wrapped_growth.c - the bug: growth copies the buffer in physical order
 * instead of the two wrapped runs, so the drain order is wrong once the tail
 * has wrapped. The program grows a capacity-8 ring to 16 after the wrap and
 * prints the order it drains.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic wrapped_growth.c -o wrapped_growth
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int   *items;
    size_t head;
    size_t count;
    size_t capacity;
} WrappedQueue;

static bool queue_init(WrappedQueue *q, size_t capacity)
{
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return false;
    q->head = 0;
    q->count = 0;
    q->capacity = capacity;
    return true;
}

static void queue_free(WrappedQueue *q)
{
    free(q->items);
    q->head = 0;
    q->count = 0;
    q->capacity = 0;
}

static bool queue_empty(const WrappedQueue *q)
{
    return q->count == 0;
}

/* The bug: items[0..count-1] is the physical layout, not the FIFO order.
 * The elements that wrapped past the end belong after the ones before them. */
static bool queue_grow(WrappedQueue *q)
{
    size_t new_capacity = q->capacity * 2;
    int *items = malloc(new_capacity * sizeof *items);
    if (items == NULL)
        return false;
    for (size_t i = 0; i < q->count; ++i)
        items[i] = q->items[i];
    free(q->items);
    q->items = items;
    q->head = 0;
    q->capacity = new_capacity;
    return true;
}

static bool queue_push(WrappedQueue *q, int value)
{
    if (q->count == q->capacity && !queue_grow(q))
        return false;
    q->items[(q->head + q->count) % q->capacity] = value;
    q->count++;
    return true;
}

static bool queue_pop(WrappedQueue *q, int *out)
{
    if (q->count == 0)
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    return true;
}

int main(void)
{
    WrappedQueue q;
    if (!queue_init(&q, 8)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    for (int value = 1; value <= 8; ++value)
        queue_push(&q, value);
    for (int i = 0; i < 3; ++i) {          /* pop 1, 2, 3: the head moves */
        int out = 0;
        queue_pop(&q, &out);
    }
    for (int value = 9; value <= 11; ++value)
        queue_push(&q, value);             /* the tail wraps to the front */
    queue_push(&q, 12);                    /* count == capacity: grow */

    printf("wrapped_growth: capacity 8, 12 pushes around the wrap\n");
    printf("drain ->");
    int out = 0;
    while (queue_pop(&q, &out))
        printf(" %d", out);
    printf("\n");
    printf("FIFO order should have been 4 5 6 7 8 9 10 11 12\n");
    printf("empty -> %s\n", queue_empty(&q) ? "true" : "false");
    queue_free(&q);
    return EXIT_SUCCESS;
}
