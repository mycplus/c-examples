/* zero_based_parent.c - the bug: the parent is computed as slot / 2 on a
 * 0-based array instead of (slot - 1) / 2. For an even slot that is the left
 * sibling, not the parent, so a pushed priority is compared with the wrong
 * element. The sequence below pushes 4 into slot 6: the buggy code compares it
 * with slot 3 (3) and stops, although its real parent is slot 2 (5). The pushes
 * still end with the smallest priority at the root, but 4 sits below a larger
 * element, so the fourth pop returns 5 while 4 is still stored: the minimum is
 * not at the root.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic zero_based_parent.c
 *        -o zero_based_parent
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

/* The bug: parent = slot / 2 is the 1-based formula. On a 0-based array the
 * parent of an even slot is slot / 2 - 1. */
static void sift_up(Heap *heap, size_t slot)
{
    while (slot > 0) {
        size_t parent = slot / 2;
        if (heap->priorities[parent] <= heap->priorities[slot])
            break;
        swap(heap, parent, slot);
        slot = parent;
    }
}

static void sift_down(Heap *heap, size_t slot)
{
    for (;;) {
        size_t left = 2 * slot + 1;
        size_t right = left + 1;
        size_t smallest = slot;
        if (left < heap->size &&
            heap->priorities[left] < heap->priorities[smallest])
            smallest = left;
        if (right < heap->size &&
            heap->priorities[right] < heap->priorities[smallest])
            smallest = right;
        if (smallest == slot)
            break;
        swap(heap, slot, smallest);
        slot = smallest;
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

static int smallest_stored(const Heap *heap)
{
    size_t slot;
    int smallest = heap->priorities[0];
    for (slot = 1; slot < heap->size; ++slot) {
        if (heap->priorities[slot] < smallest)
            smallest = heap->priorities[slot];
    }
    return smallest;
}

int main(void)
{
    static const int priorities[] = { 2, 3, 8, 1, 9, 10, 4, 6, 7, 5 };
    int popped[CAPACITY];
    Heap heap = { { 0 }, 0 };
    size_t i;
    int count = 0;
    int first_wrong_pop = 0;
    int root_then = 0;
    int minimum_then = 0;
    int first = 1;

    for (i = 0; i < sizeof priorities / sizeof priorities[0]; ++i)
        push(&heap, priorities[i]);
    printf("zero_based_parent: parent computed as i / 2 on a 0-based array\n");
    printf("push 2, 3, 8, 1, 9, 10, 4, 6, 7, 5 -> size %zu, peek %d\n",
           heap.size, heap.priorities[0]);

    while (heap.size > 0) {
        int expected = smallest_stored(&heap);
        if (first_wrong_pop == 0 && heap.priorities[0] != expected) {
            first_wrong_pop = count + 1;
            root_then = heap.priorities[0];
            minimum_then = expected;
        }
        pop(&heap, &popped[count]);
        count++;
    }

    if (first_wrong_pop != 0)
        printf("pop %d: the root holds %d while the minimum is %d\n",
               first_wrong_pop, root_then, minimum_then);
    printf("pop order: ");
    for (i = 0; i < (size_t)count; ++i) {
        printf("%s%d", first ? "" : " ", popped[i]);
        first = 0;
    }
    printf(", expected 1 2 3 4 5 6 7 8 9 10\n");
    return EXIT_SUCCESS;
}
