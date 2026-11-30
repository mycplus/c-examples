/* array_queue.c - a growable circular array queue of int (ArrayQueue) and a
 * fixed capacity ring queue of int (RingQueue), both FIFO. main() prints the
 * array_queue demo.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic array_queue.c -o array_queue
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int   *items;     /* heap block used as a ring: slot i sits at (head+i)%capacity */
    size_t head;      /* index of the oldest element                                */
    size_t count;     /* elements stored; the next free slot is head + count        */
    size_t capacity;  /* slots allocated                                            */
} ArrayQueue;

void aq_init(ArrayQueue *q)
{
    q->items = NULL;
    q->head = 0;
    q->count = 0;
    q->capacity = 0;
}

void aq_free(ArrayQueue *q)
{
    free(q->items);
    aq_init(q);
}

bool aq_empty(const ArrayQueue *q)
{
    return q->count == 0;
}

size_t aq_size(const ArrayQueue *q)
{
    return q->count;
}

/* Doubles the block and copies the elements in FIFO order. The copy is what
 * straightens a buffer whose elements have wrapped past the end. Returns
 * false if the new block cannot be allocated; the queue is unchanged. */
static bool aq_grow(ArrayQueue *q)
{
    if (q->capacity > SIZE_MAX / 2 / sizeof *q->items)
        return false;                      /* byte count would overflow */
    size_t new_capacity = q->capacity ? q->capacity * 2 : 8;
    int *items = malloc(new_capacity * sizeof *items);
    if (items == NULL)
        return false;                      /* old block is still valid  */
    for (size_t i = 0; i < q->count; ++i)
        items[i] = q->items[(q->head + i) % q->capacity];
    free(q->items);
    q->items = items;
    q->head = 0;
    q->capacity = new_capacity;
    return true;
}

/* Returns false if the queue could not grow; the queue is unchanged. */
bool aq_push(ArrayQueue *q, int value)
{
    if (q->count == q->capacity && !aq_grow(q))
        return false;
    q->items[(q->head + q->count) % q->capacity] = value;
    q->count++;
    return true;
}

/* Returns false on an empty queue and leaves *out untouched. */
bool aq_pop(ArrayQueue *q, int *out)
{
    if (q->count == 0)
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    return true;
}

bool aq_front(const ArrayQueue *q, int *out)
{
    if (q->count == 0)
        return false;
    *out = q->items[q->head];
    return true;
}

typedef struct {
    int   *items;     /* heap block of capacity slots; capacity is slots, no gap */
    size_t head;      /* index of the oldest element                            */
    size_t count;     /* elements stored                                        */
    size_t capacity;  /* slots allocated                                        */
} RingQueue;

/* A ring needs at least one slot. Returns false if the block cannot be
 * allocated; the queue is left empty and safe to free. */
bool rq_init(RingQueue *q, size_t capacity)
{
    q->items = NULL;
    q->head = 0;
    q->count = 0;
    q->capacity = 0;
    if (capacity == 0 || capacity > SIZE_MAX / sizeof *q->items)
        return false;
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return false;
    q->capacity = capacity;
    return true;
}

void rq_free(RingQueue *q)
{
    free(q->items);
    q->items = NULL;
    q->head = 0;
    q->count = 0;
    q->capacity = 0;
}

bool rq_full(const RingQueue *q)
{
    return q->count == q->capacity;
}

bool rq_empty(const RingQueue *q)
{
    return q->count == 0;
}

size_t rq_size(const RingQueue *q)
{
    return q->count;
}

bool rq_push(RingQueue *q, int value)
{
    if (q->count == q->capacity)
        return false;
    q->items[(q->head + q->count) % q->capacity] = value;
    q->count++;
    return true;
}

bool rq_pop(RingQueue *q, int *out)
{
    if (q->count == 0)
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    return true;
}

bool rq_front(const RingQueue *q, int *out)
{
    if (q->count == 0)
        return false;
    *out = q->items[q->head];
    return true;
}

int main(void)
{
    int value = 0;
    int popped = 0;

    ArrayQueue q;
    aq_init(&q);
    printf("growable array queue\n");
    if (!aq_push(&q, 10) || !aq_push(&q, 20) || !aq_push(&q, 30)) {
        fputs("out of memory\n", stderr);
        aq_free(&q);
        return EXIT_FAILURE;
    }
    aq_front(&q, &value);
    printf("push 10, 20, 30 -> front %d, size %zu\n", value, aq_size(&q));
    aq_pop(&q, &popped);
    aq_front(&q, &value);
    printf("pop -> %d, front %d\n", popped, value);
    if (!aq_push(&q, 40)) {
        fputs("out of memory\n", stderr);
        aq_free(&q);
        return EXIT_FAILURE;
    }
    aq_front(&q, &value);
    printf("push 40 -> front %d, size %zu\n", value, aq_size(&q));
    printf("drain ->");
    while (aq_pop(&q, &popped))
        printf(" %d", popped);
    printf("\n");
    printf("empty -> %s\n", aq_empty(&q) ? "true" : "false");
    aq_free(&q);

    RingQueue ring;
    if (!rq_init(&ring, 8)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    printf("ring queue, capacity 8\n");
    for (int i = 1; i <= 8; ++i) {
        if (!rq_push(&ring, i)) {
            fputs("ring queue push failed\n", stderr);
            rq_free(&ring);
            return EXIT_FAILURE;
        }
    }
    rq_front(&ring, &value);
    printf("push 1 to 8 -> full %s, size %zu, front %d\n",
           rq_full(&ring) ? "true" : "false", rq_size(&ring), value);
    rq_pop(&ring, &popped);
    rq_front(&ring, &value);
    printf("pop -> %d, front %d, size %zu\n", popped, value, rq_size(&ring));
    if (!rq_push(&ring, 9)) {
        fputs("ring queue push failed\n", stderr);
        rq_free(&ring);
        return EXIT_FAILURE;
    }
    rq_front(&ring, &value);
    printf("push 9 -> full %s, size %zu, front %d\n",
           rq_full(&ring) ? "true" : "false", rq_size(&ring), value);
    printf("drain ->");
    while (rq_pop(&ring, &popped))
        printf(" %d", popped);
    printf("\n");
    printf("empty -> %s\n", rq_empty(&ring) ? "true" : "false");
    rq_free(&ring);
    return EXIT_SUCCESS;
}
