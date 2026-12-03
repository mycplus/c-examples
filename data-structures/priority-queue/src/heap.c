/* heap.c - a minimum binary heap of int priorities with stable handles.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic heap.c -o heap
 *
 * A smaller number is a higher priority. The heap is the complete binary tree
 * stored in a 0-based array: the children of slot i are 2 * i + 1 and
 * 2 * i + 2, and the parent of slot i is (i - 1) / 2. push returns a stable
 * integer handle for the new element, and change_priority takes that handle
 * and finds the element without searching the heap, because the index map
 * keeps the slot of every live handle up to date on every swap. The handle
 * stops being valid when its element is popped; using it afterwards is invalid
 * input and is rejected without touching the heap. Equal priorities are
 * allowed, but the order between equal priorities is unspecified.
 *
 * peek, pop, size and empty are the read operations, heap_build repairs an
 * existing array bottom-up in O(n), and change_priority moves an element in
 * either direction. main() prints the demo whose output the article checks
 * byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef size_t HeapHandle;

#define HEAP_HANDLE_NONE ((HeapHandle)-1)
#define HEAP_SLOT_NONE ((size_t)-1)

typedef struct {
    int        *priorities;   /* the heap array, priorities[0] is the minimum */
    HeapHandle *handles;      /* the handle that owns each slot */
    size_t     *slots;        /* live handle -> its slot, HEAP_SLOT_NONE if dead */
    size_t      size;         /* priorities stored, the top of the heap */
    size_t      capacity;     /* slots in priorities and handles */
    size_t      next_handle;  /* the next handle push will issue */
    size_t      slot_capacity;/* slots in the index map */
} Heap;

void heap_init(Heap *heap)
{
    heap->priorities = NULL;
    heap->handles = NULL;
    heap->slots = NULL;
    heap->size = 0;
    heap->capacity = 0;
    heap->next_handle = 0;
    heap->slot_capacity = 0;
}

void heap_free(Heap *heap)
{
    free(heap->priorities);
    free(heap->handles);
    free(heap->slots);
    heap_init(heap);
}

size_t heap_size(const Heap *heap)
{
    return heap->size;
}

bool heap_empty(const Heap *heap)
{
    return heap->size == 0;
}

bool heap_peek(const Heap *heap, int *out)
{
    if (heap->size == 0)
        return false;
    *out = heap->priorities[0];
    return true;
}

static bool grow_heap(Heap *heap)
{
    size_t capacity = heap->capacity == 0 ? 8 : heap->capacity * 2;
    int *priorities = NULL;
    HeapHandle *handles = NULL;
    if (capacity < heap->capacity)
        return false;                       /* size_t overflow */
    if (capacity > (size_t)-1 / sizeof *priorities ||
        capacity > (size_t)-1 / sizeof *handles)
        return false;
    priorities = realloc(heap->priorities, capacity * sizeof *priorities);
    if (priorities == NULL)
        return false;
    heap->priorities = priorities;
    handles = realloc(heap->handles, capacity * sizeof *handles);
    if (handles == NULL)
        return false;                       /* the old capacity is still valid */
    heap->handles = handles;
    heap->capacity = capacity;
    return true;
}

static bool grow_slots(Heap *heap)
{
    size_t capacity = heap->slot_capacity == 0 ? 16 : heap->slot_capacity * 2;
    size_t *slots = NULL;
    if (capacity < heap->slot_capacity)
        return false;                       /* size_t overflow */
    if (capacity > (size_t)-1 / sizeof *slots)
        return false;
    slots = realloc(heap->slots, capacity * sizeof *slots);
    if (slots == NULL)
        return false;
    heap->slots = slots;
    heap->slot_capacity = capacity;
    return true;
}

/* Swaps two slots and repairs both entries of the index map. Every swap in
 * this file goes through here, so the map never points at the wrong slot. */
static void swap_slots(Heap *heap, size_t a, size_t b)
{
    int priority = heap->priorities[a];
    HeapHandle handle = heap->handles[a];
    heap->priorities[a] = heap->priorities[b];
    heap->handles[a] = heap->handles[b];
    heap->priorities[b] = priority;
    heap->handles[b] = handle;
    heap->slots[heap->handles[a]] = a;
    heap->slots[heap->handles[b]] = b;
}

/* Moves slot up until its parent is not larger. */
static void sift_up(Heap *heap, size_t slot)
{
    while (slot > 0) {
        size_t parent = (slot - 1) / 2;
        if (heap->priorities[parent] <= heap->priorities[slot])
            break;
        swap_slots(heap, parent, slot);
        slot = parent;
    }
}

/* Moves slot down until it is not larger than either child. */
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
        swap_slots(heap, slot, smallest);
        slot = smallest;
    }
}

/* Inserts a priority and returns its handle, or HEAP_HANDLE_NONE when the
 * heap could not grow. */
HeapHandle heap_push(Heap *heap, int priority)
{
    HeapHandle handle;
    if (heap->next_handle == HEAP_HANDLE_NONE)
        return HEAP_HANDLE_NONE;            /* all handles issued */
    if (heap->size == heap->capacity && !grow_heap(heap))
        return HEAP_HANDLE_NONE;
    if (heap->next_handle == heap->slot_capacity && !grow_slots(heap))
        return HEAP_HANDLE_NONE;
    handle = heap->next_handle;
    heap->next_handle = handle + 1;
    heap->priorities[heap->size] = priority;
    heap->handles[heap->size] = handle;
    heap->slots[handle] = heap->size;
    heap->size++;
    sift_up(heap, heap->size - 1);
    return handle;
}

/* Removes the smallest priority. Returns false when the heap is empty; the
 * handle of the removed element stops being valid. */
bool heap_pop(Heap *heap, int *out)
{
    HeapHandle last;
    if (heap->size == 0)
        return false;
    *out = heap->priorities[0];
    heap->slots[heap->handles[0]] = HEAP_SLOT_NONE;
    heap->size--;
    if (heap->size > 0) {
        last = heap->handles[heap->size];
        heap->priorities[0] = heap->priorities[heap->size];
        heap->handles[0] = last;
        heap->slots[last] = 0;
        sift_down(heap, 0);
    }
    return true;
}

/* Moves the element behind handle to priority, in either direction. Returns
 * false for a dead or never-issued handle, leaving the heap unchanged. */
bool heap_change_priority(Heap *heap, HeapHandle handle, int priority)
{
    size_t slot;
    int old;
    if (handle >= heap->next_handle)
        return false;
    slot = heap->slots[handle];
    if (slot == HEAP_SLOT_NONE)
        return false;
    old = heap->priorities[slot];
    if (priority == old)
        return true;
    heap->priorities[slot] = priority;
    if (priority < old)
        sift_up(heap, slot);
    else
        sift_down(heap, slot);
    return true;
}

/* Replaces the contents with a heap over the copies of count priorities,
 * bottom-up in O(n). The old elements are discarded and their handles go dead;
 * priorities[i] gets the handle first + i, where first is the number of
 * handles issued before the call, so no old handle can reach a new element.
 * Returns false when memory runs out; the heap is then unchanged. count may be
 * 0 and priorities may be NULL in that case. */
bool heap_build(Heap *heap, const int *priorities, size_t count)
{
    int *fresh_priorities = NULL;
    HeapHandle *fresh_handles = NULL;
    size_t *fresh_slots = NULL;
    const size_t first = heap->next_handle;
    size_t total;
    size_t i;
    size_t slot;

    if (count >= HEAP_HANDLE_NONE - first)
        return false;                       /* would run out of handles */
    total = first + count;
    if (count > (size_t)-1 / sizeof *fresh_priorities ||
        count > (size_t)-1 / sizeof *fresh_handles ||
        total > (size_t)-1 / sizeof *fresh_slots)
        return false;
    if (count > 0) {
        fresh_priorities = malloc(count * sizeof *fresh_priorities);
        fresh_handles = malloc(count * sizeof *fresh_handles);
        if (fresh_priorities == NULL || fresh_handles == NULL) {
            free(fresh_priorities);
            free(fresh_handles);
            return false;
        }
    }
    if (total > 0) {
        fresh_slots = malloc(total * sizeof *fresh_slots);
        if (fresh_slots == NULL) {
            free(fresh_priorities);
            free(fresh_handles);
            return false;
        }
    }
    for (i = 0; i < first; ++i)
        fresh_slots[i] = HEAP_SLOT_NONE;    /* every earlier handle is dead */
    for (i = 0; i < count; ++i) {
        fresh_priorities[i] = priorities[i];
        fresh_handles[i] = first + i;
        fresh_slots[first + i] = i;
    }
    free(heap->priorities);
    free(heap->handles);
    free(heap->slots);
    heap->priorities = fresh_priorities;
    heap->handles = fresh_handles;
    heap->slots = fresh_slots;
    heap->size = count;
    heap->capacity = count;
    heap->next_handle = total;
    heap->slot_capacity = total;
    for (slot = count / 2; slot-- > 0;)
        sift_down(heap, slot);
    return true;
}

static void demo_fail(Heap *heap, const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    heap_free(heap);
    exit(EXIT_FAILURE);
}

static HeapHandle demo_push(Heap *heap, int priority)
{
    HeapHandle handle = heap_push(heap, priority);
    if (handle == HEAP_HANDLE_NONE)
        demo_fail(heap, "push");
    return handle;
}

static int demo_peek(Heap *heap)
{
    int priority = 0;
    if (!heap_peek(heap, &priority))
        demo_fail(heap, "peek");
    return priority;
}

/* Prints the popped priorities separated by single spaces, without a trailing
 * space, and stops at the first empty pop. */
static void demo_pop_all(Heap *heap)
{
    int priority = 0;
    int first = 1;
    while (heap_pop(heap, &priority)) {
        printf("%s%d", first ? "" : " ", priority);
        first = 0;
    }
}

int main(void)
{
    static const int first_priorities[] = { 42, 17, 93, 8, 55, 23, 71 };
    static const int heapified[] = { 9, 3, 7, 1, 8, 2 };
    Heap heap;
    HeapHandle handle = HEAP_HANDLE_NONE;
    size_t i;

    heap_init(&heap);

    printf("binary heap priority queue, smaller number is higher priority\n");

    for (i = 0; i < sizeof first_priorities / sizeof first_priorities[0]; ++i)
        demo_push(&heap, first_priorities[i]);
    printf("push 42, 17, 93, 8, 55, 23, 71 -> size %zu, peek %d\n",
           heap_size(&heap), demo_peek(&heap));
    printf("pop until empty: ");
    demo_pop_all(&heap);
    printf(" -> size %zu\n", heap_size(&heap));

    demo_push(&heap, 4);
    handle = demo_push(&heap, 61);          /* the demo keeps the returned handle */
    demo_push(&heap, 19);
    demo_push(&heap, 88);
    printf("push 4, 61, 19, 88 -> peek %d\n", demo_peek(&heap));
    if (!heap_change_priority(&heap, handle, 2))
        demo_fail(&heap, "change 61 to 2");
    printf("change 61 to 2 -> peek %d, size %zu\n",
           demo_peek(&heap), heap_size(&heap));
    printf("pop until empty: ");
    demo_pop_all(&heap);
    printf(" -> size %zu\n", heap_size(&heap));

    if (!heap_build(&heap, heapified,
                    sizeof heapified / sizeof heapified[0]))
        demo_fail(&heap, "build 9, 3, 7, 1, 8, 2");
    printf("heapify 9, 3, 7, 1, 8, 2 -> peek %d, size %zu\n",
           demo_peek(&heap), heap_size(&heap));
    printf("pop until empty: ");
    demo_pop_all(&heap);
    printf(" -> size %zu\n", heap_size(&heap));

    heap_free(&heap);
    return EXIT_SUCCESS;
}
