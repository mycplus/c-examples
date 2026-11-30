/* stale_index.c - the bug: the index map is not updated after the swaps that
 * sift-up makes, so it points at the slot an element used to occupy. The heap
 * below pushes 30, 20, 10; the pushes swap handles twice and the map still
 * says handle 0 is in slot 0 although handle 0 now sits in slot 1. Changing
 * the element behind handle 0 to priority 5 then writes over the element in
 * slot 0 (priority 10) instead. The size and the peek still look right, and
 * only the pops reveal that the wrong element was changed.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic stale_index.c -o stale_index
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 16 };

typedef struct {
    int    priorities[CAPACITY];
    size_t handles[CAPACITY];    /* the handle that owns each slot */
    size_t slots[CAPACITY];      /* live handle -> its slot */
    size_t size;
    size_t next_handle;
} Heap;

static void swap(Heap *heap, size_t a, size_t b)
{
    int priority = heap->priorities[a];
    size_t handle = heap->handles[a];
    heap->priorities[a] = heap->priorities[b];
    heap->handles[a] = heap->handles[b];
    heap->priorities[b] = priority;
    heap->handles[b] = handle;
    /* The bug: the slots map is not repaired here. */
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

static size_t push(Heap *heap, int priority)
{
    size_t handle = heap->next_handle++;
    heap->priorities[heap->size] = priority;
    heap->handles[heap->size] = handle;
    heap->slots[handle] = heap->size;
    heap->size++;
    sift_up(heap, heap->size - 1);
    return handle;
}

static bool change_priority(Heap *heap, size_t handle, int priority)
{
    size_t slot;
    int old;
    if (handle >= heap->next_handle)
        return false;
    slot = heap->slots[handle];             /* the stale slot */
    if (slot >= heap->size)
        return false;
    old = heap->priorities[slot];
    if (priority == old)
        return true;
    heap->priorities[slot] = priority;
    if (priority < old)
        sift_up(heap, slot);
    return true;
}

static bool pop(Heap *heap, int *out)
{
    if (heap->size == 0)
        return false;
    *out = heap->priorities[0];
    heap->size--;
    if (heap->size > 0) {
        size_t slot = 0;
        heap->priorities[0] = heap->priorities[heap->size];
        heap->handles[0] = heap->handles[heap->size];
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
    return true;
}

int main(void)
{
    Heap heap = { { 0 }, { 0 }, { 0 }, 0, 0 };
    int value = 0;
    int first = 1;

    push(&heap, 30);                    /* handle 0 */
    push(&heap, 20);                    /* handle 1 */
    push(&heap, 10);                    /* handle 2 */
    printf("stale_index: the index map is not updated after swaps\n");
    printf("push 30, 20, 10 -> size %zu, peek %d\n", heap.size,
           heap.priorities[0]);

    /* The caller asks for the element that was 30. */
    change_priority(&heap, 0, 5);
    printf("change 30 to 5 -> size %zu, peek %d\n", heap.size,
           heap.priorities[0]);

    printf("pop order: ");
    while (pop(&heap, &value)) {
        printf("%s%d", first ? "" : " ", value);
        first = 0;
    }
    printf(", expected 5 10 20\n");
    return EXIT_SUCCESS;
}
