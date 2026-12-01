/* mask_non_power_two.c - the bug: a six-slot ring indexed with & 5.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic mask_non_power_two.c -o
 * mask_non_power_two
 *
 * The mask shortcut index & (capacity - 1) is a modulo only when the capacity
 * is a power of two. With capacity 6 the mask is 5 and the write indexes for
 * head 0, 1, 2, 3, 4, 5 are 0, 1, 0, 1, 4, 5: heads 2 and 3 collide with heads
 * 0 and 1, and the drain repeats values and loses others. The ring prints the
 * wrong FIFO order instead of the pushed sequence.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

enum { CAPACITY = 6, VALUES = 6 };

typedef struct {
    int data[CAPACITY];
    size_t head;
    size_t tail;
    size_t size;
} BrokenRing;

/* head stays free-running and only the array index is masked, so the collision
 * is the mask's fault and not an artifact of masking the counter as well. */
static void ring_push(BrokenRing *ring, int value)
{
    ring->data[ring->head & (CAPACITY - 1)] = value;
    ring->head++;
    ring->size++;
}

static bool ring_pop(BrokenRing *ring, int *value)
{
    if (ring->size == 0)
        return false;
    *value = ring->data[ring->tail & (CAPACITY - 1)];
    ring->tail++;
    ring->size--;
    return true;
}

int main(void)
{
    const int pushed[VALUES] = {10, 20, 30, 40, 50, 60};
    BrokenRing ring = {{0}, 0, 0, 0};
    int value = 0;
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("mask_non_power_two: capacity 6 indexed with & 5 collides slots");
    for (index = 0; index < (size_t)VALUES; ++index)
        ring_push(&ring, pushed[index]);
    printf("push 10 20 30 40 50 60 -> size %zu, full %s\n", ring.size,
           ring.size == (size_t)CAPACITY ? "true" : "false");
    fputs("pop all ->", stdout);
    while (ring_pop(&ring, &value))
        printf(" %d", value);
    putchar('\n');
    fputs("expected ->", stdout);
    for (index = 0; index < (size_t)VALUES; ++index)
        printf(" %d", pushed[index]);
    putchar('\n');
    return 0;
}
