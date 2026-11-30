/* build_heap.c - O(n) bottom-up heapify against one push at a time.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic build_heap.c -o build_heap
 *
 * Both methods build a min heap over the same shuffled permutation of
 * 0..999,999 from a fixed seed, and only the build is timed. Method A pushes
 * one priority at a time, which is O(n log n); method B copies the array and
 * repairs it bottom-up from the last internal slot, which is O(n). The heap
 * property is then checked by scanning every parent-child pair, and the peek
 * is recorded. A heap that fails the scan, the size, or the peek fails the run.
 */
#define main heap_demo_main
#include "../src/heap.c"
#undef main

#include <time.h>

enum { PRIORITY_COUNT = 1000000 };

#define SEED_SHUFFLE 0x2545f4914f6cdd1dULL

static unsigned long long rng_state = SEED_SHUFFLE;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static void shuffle(int *items, size_t count)
{
    size_t i;
    for (i = count; i > 1; --i) {
        size_t j = (size_t)(next_rand() % (unsigned long long)i);
        int swap = items[i - 1];
        items[i - 1] = items[j];
        items[j] = swap;
    }
}

static double now_ms(void)
{
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static long elapsed_ms(double started)
{
    return (long)(now_ms() - started + 0.5);
}

/* Every parent is not larger than both of its children. */
static bool heap_property_holds(const Heap *heap, size_t count)
{
    size_t slot;
    if (heap->size != count)
        return false;
    for (slot = 1; slot < heap->size; ++slot) {
        if (heap->priorities[(slot - 1) / 2] > heap->priorities[slot])
            return false;
    }
    return true;
}

int main(void)
{
    int *priorities = malloc((size_t)PRIORITY_COUNT * sizeof *priorities);
    Heap heap;
    long push_ms = 0;
    long heapify_ms = 0;
    bool push_valid = false;
    bool heapify_valid = false;
    bool peek_valid = true;
    int push_peek = 0;
    int heapify_peek = 0;
    double started = 0.0;
    size_t i;

    if (priorities == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (i = 0; i < (size_t)PRIORITY_COUNT; ++i)
        priorities[i] = (int)i;
    rng_state = SEED_SHUFFLE;
    shuffle(priorities, (size_t)PRIORITY_COUNT);

    printf("1,000,000 priorities, build only\n");
    printf("%-15s %8s  %5s  %s\n", "method", "build_ms", "valid", "peek");

    /* Method A: one push at a time into an empty heap. */
    heap_init(&heap);
    started = now_ms();
    for (i = 0; i < (size_t)PRIORITY_COUNT; ++i) {
        if (heap_push(&heap, priorities[i]) == HEAP_HANDLE_NONE) {
            fputs("push failed\n", stderr);
            heap_free(&heap);
            free(priorities);
            return EXIT_FAILURE;
        }
    }
    push_ms = elapsed_ms(started);
    push_valid = heap_property_holds(&heap, (size_t)PRIORITY_COUNT);
    if (!heap_peek(&heap, &push_peek))
        peek_valid = false;
    printf("%-15s %8ld  %5s  %d\n", "push one by one", push_ms,
           push_valid ? "true" : "false", push_peek);
    heap_free(&heap);

    /* Method B: copy the array and repair it bottom-up. */
    heap_init(&heap);
    started = now_ms();
    if (!heap_build(&heap, priorities, (size_t)PRIORITY_COUNT)) {
        fputs("heapify failed\n", stderr);
        free(priorities);
        return EXIT_FAILURE;
    }
    heapify_ms = elapsed_ms(started);
    heapify_valid = heap_property_holds(&heap, (size_t)PRIORITY_COUNT);
    if (!heap_peek(&heap, &heapify_peek))
        peek_valid = false;
    printf("%-15s %8ld  %5s  %d\n", "bottom-up build", heapify_ms,
           heapify_valid ? "true" : "false", heapify_peek);
    heap_free(&heap);

    free(priorities);
    if (!push_valid || !heapify_valid || !peek_valid ||
        push_peek != 0 || heapify_peek != 0) {
        fputs("a built heap is not a valid min heap\n", stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
