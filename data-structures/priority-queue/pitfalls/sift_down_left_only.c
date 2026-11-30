/* sift_down_left_only.c - the bug: sift-down compares only the left child, so
 * a smaller right child is never promoted and the pop order breaks. The heap
 * below stores 1, 5, 2, 9, 8, 7 in slots 0 to 5; slot 2 is the smaller right
 * child of the root. After the first pop the correct heap promotes 2, but this
 * one compares 8 with its left child 7 only and later pops 2 last.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic sift_down_left_only.c
 *        -o sift_down_left_only
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 16 };

typedef struct {
    int    priorities[CAPACITY];
    size_t size;
} Heap;

static void swap(Heap *heap, size_t a, size_t b)
{
    int swap = heap->priorities[a];
    heap->priorities[a] = heap->priorities[b];
    heap->priorities[b] = swap;
}

static void sift_up(Heap *heap, size_t slot)
{
    while (slot > 0) {
        size_t parent = (slot - 1) / 2;
        if (heap->priorities[parent] <= heap->priorities[slot])
            break;
        swap(heap, parent, slot);
        slot = parent;
    }
}

/* The bug: the right child is never compared with the left one. */
static void sift_down(Heap *heap, size_t slot)
{
    for (;;) {
        size_t left = 2 * slot + 1;
        if (left >= heap->size ||
            heap->priorities[left] >= heap->priorities[slot])
            break;
        swap(heap, slot, left);
        slot = left;
    }
}

static void push(Heap *heap, int priority)
{
    heap->priorities[heap->size] = priority;
    heap->size++;
    sift_up(heap, heap->size - 1);
}

static bool pop(Heap *heap, int *out)
{
    if (heap->size == 0)
        return false;
    *out = heap->priorities[0];
    heap->size--;
    if (heap->size > 0) {
        heap->priorities[0] = heap->priorities[heap->size];
        sift_down(heap, 0);
    }
    return true;
}

int main(void)
{
    static const int priorities[] = { 1, 5, 2, 9, 8, 7 };
    Heap heap = { { 0 }, 0 };
    size_t i;
    int value = 0;
    int first = 1;

    for (i = 0; i < sizeof priorities / sizeof priorities[0]; ++i)
        push(&heap, priorities[i]);
    printf("sift_down_left_only: sift-down compares only the left child\n");
    printf("push 1, 5, 2, 9, 8, 7 -> size %zu, peek %d\n", heap.size,
           heap.priorities[0]);
    printf("pop order: ");
    while (pop(&heap, &value)) {
        printf("%s%d", first ? "" : " ", value);
        first = 0;
    }
    printf(", expected 1 2 5 7 8 9\n");
    return EXIT_SUCCESS;
}
