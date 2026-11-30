/* build_heap_off_by_one.c - the bug: heapify starts its bottom-up loop at
 * n / 2 instead of n / 2 - 1, so slot 0 is never repaired. The array
 * { 9, 1, 2 } breaks the heap property at the root and the peek stays 9
 * instead of 1.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic build_heap_off_by_one.c
 *        -o build_heap_off_by_one
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 16 };

static void swap(int priorities[], size_t a, size_t b)
{
    int swap = priorities[a];
    priorities[a] = priorities[b];
    priorities[b] = swap;
}

static void sift_down(int priorities[], size_t size, size_t slot)
{
    for (;;) {
        size_t left = 2 * slot + 1;
        size_t right = left + 1;
        size_t smallest = slot;
        if (left < size && priorities[left] < priorities[smallest])
            smallest = left;
        if (right < size && priorities[right] < priorities[smallest])
            smallest = right;
        if (smallest == slot)
            break;
        swap(priorities, slot, smallest);
        slot = smallest;
    }
}

/* The bug: the last internal slot is n / 2 - 1, so starting at n / 2 skips
 * the root and the root is never repaired. */
static void heapify(int priorities[], size_t size)
{
    size_t slot;
    for (slot = size / 2; slot > 0; --slot)
        sift_down(priorities, size, slot);
}

int main(void)
{
    static const int values[] = { 9, 1, 2 };
    int priorities[CAPACITY];
    size_t i;

    for (i = 0; i < sizeof values / sizeof values[0]; ++i)
        priorities[i] = values[i];
    printf("build_heap_off_by_one: heapify starts at n / 2 instead of n / 2 - 1\n");
    heapify(priorities, sizeof values / sizeof values[0]);
    printf("heapify 9, 1, 2 -> peek %d, expected 1\n", priorities[0]);
    if (priorities[0] > priorities[1])
        printf("parent %d > child %d at slot 0: heap property broken\n",
               priorities[0], priorities[1]);
    return EXIT_SUCCESS;
}
