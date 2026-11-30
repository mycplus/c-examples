/* decrease_key.c - indexed change_priority against reinserting duplicates.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic decrease_key.c -o decrease_key
 *
 * 200,000 priorities are pushed, then 100,000 handles are chosen by a fixed
 * shuffe and their priorities are lowered to half their value. Method A uses
 * the handle and the index map: change_priority repairs the heap in place and
 * the heap holds 200,000 entries. Method B is the standard workaround when the
 * heap has no decrease-key: push a duplicate with the new priority, leave the
 * old entry stale, and skip a popped entry whose stored priority no longer
 * matches the element's current priority. It holds 300,000 entries and pops
 * all of them once.
 *
 * Both methods must return the same ascending sequence of effective
 * priorities; the change phase and the pop phase are timed, and the checksum
 * is FNV-1a 64 over the four bytes of every effective priority, low byte
 * first. Any disagreement fails the run.
 */
#define main heap_demo_main
#include "../src/heap.c"
#undef main

#include <string.h>
#include <time.h>

enum {
    PRIORITY_COUNT = 200000,
    CHANGE_COUNT = 100000
};

#define SEED_PRIORITIES 0x9e3779b97f4a7c15ULL
#define SEED_TARGETS    0xbf58476d1ce4e5b9ULL
#define FNV_OFFSET      1469598103934665603ULL
#define FNV_PRIME       1099511628211ULL

/* Method B needs the handle back from a pop so it can test the entry against
 * the current priority, so its entries carry both fields. */
typedef struct {
    int    priority;
    size_t handle;
} Entry;

typedef struct {
    Entry  *entries;
    size_t  size;
    size_t  capacity;
} EntryHeap;

static unsigned long long rng_state = SEED_PRIORITIES;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static void seed_rng(unsigned long long seed)
{
    rng_state = seed;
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

static unsigned long long checksum_add(unsigned long long sum, int priority)
{
    unsigned long long value = (unsigned long long)(unsigned int)priority;
    int shift;
    for (shift = 0; shift < 32; shift += 8) {
        sum ^= (value >> shift) & 0xFFu;
        sum *= FNV_PRIME;
    }
    return sum;
}

/* A min heap of entries, only for method B. It allocates its full capacity up
 * front because the program knows it in advance. */
static bool entry_heap_init(EntryHeap *heap, size_t capacity)
{
    heap->entries = malloc(capacity * sizeof *heap->entries);
    heap->size = 0;
    heap->capacity = capacity;
    return heap->entries != NULL;
}

static void entry_heap_free(EntryHeap *heap)
{
    free(heap->entries);
    heap->entries = NULL;
    heap->size = 0;
    heap->capacity = 0;
}

static void entry_swap(EntryHeap *heap, size_t a, size_t b)
{
    Entry swap = heap->entries[a];
    heap->entries[a] = heap->entries[b];
    heap->entries[b] = swap;
}

static void entry_sift_up(EntryHeap *heap, size_t slot)
{
    while (slot > 0) {
        size_t parent = (slot - 1) / 2;
        if (heap->entries[parent].priority <= heap->entries[slot].priority)
            break;
        entry_swap(heap, parent, slot);
        slot = parent;
    }
}

static void entry_sift_down(EntryHeap *heap, size_t slot)
{
    for (;;) {
        size_t left = 2 * slot + 1;
        size_t right = left + 1;
        size_t smallest = slot;
        if (left < heap->size &&
            heap->entries[left].priority < heap->entries[smallest].priority)
            smallest = left;
        if (right < heap->size &&
            heap->entries[right].priority < heap->entries[smallest].priority)
            smallest = right;
        if (smallest == slot)
            break;
        entry_swap(heap, slot, smallest);
        slot = smallest;
    }
}

static bool entry_push(EntryHeap *heap, int priority, size_t handle)
{
    if (heap->size == heap->capacity)
        return false;
    heap->entries[heap->size].priority = priority;
    heap->entries[heap->size].handle = handle;
    heap->size++;
    entry_sift_up(heap, heap->size - 1);
    return true;
}

static Entry entry_pop(EntryHeap *heap)
{
    Entry top = heap->entries[0];
    heap->size--;
    if (heap->size > 0) {
        heap->entries[0] = heap->entries[heap->size];
        entry_sift_down(heap, 0);
    }
    return top;
}

static bool ascending(const int *values, size_t count)
{
    size_t i;
    for (i = 1; i < count; ++i) {
        if (values[i] < values[i - 1])
            return false;
    }
    return true;
}

int main(void)
{
    int *priorities = malloc((size_t)PRIORITY_COUNT * sizeof *priorities);
    int *shuffled = malloc((size_t)PRIORITY_COUNT * sizeof *shuffled);
    int *targets = malloc((size_t)CHANGE_COUNT * sizeof *targets);
    HeapHandle *handles = malloc((size_t)PRIORITY_COUNT * sizeof *handles);
    int *indexed_sequence = malloc((size_t)PRIORITY_COUNT *
                                   sizeof *indexed_sequence);
    int *reinsert_sequence = malloc((size_t)PRIORITY_COUNT *
                                    sizeof *reinsert_sequence);
    int *current = malloc((size_t)PRIORITY_COUNT * sizeof *current);
    EntryHeap entry_heap = { NULL, 0, 0 };
    Heap heap;
    unsigned long long checksum = FNV_OFFSET;
    long indexed_change_ms = 0;
    long indexed_pop_ms = 0;
    long reinsert_change_ms = 0;
    long reinsert_pop_ms = 0;
    size_t indexed_entries = 0;
    size_t reinsert_entries = 0;
    size_t target_count = 0;
    size_t i;
    size_t at = 0;
    double started = 0.0;
    bool ok = true;

    if (priorities == NULL || shuffled == NULL || targets == NULL ||
        handles == NULL || indexed_sequence == NULL ||
        reinsert_sequence == NULL || current == NULL) {
        fputs("out of memory\n", stderr);
        free(priorities);
        free(shuffled);
        free(targets);
        free(handles);
        free(indexed_sequence);
        free(reinsert_sequence);
        free(current);
        return EXIT_FAILURE;
    }

    /* A shuffled permutation of 0..199,999, then 100,000 distinct handles to
     * lower. priority 0 has no lower value, so it is skipped. */
    for (i = 0; i < (size_t)PRIORITY_COUNT; ++i)
        priorities[i] = (int)i;
    seed_rng(SEED_PRIORITIES);
    shuffle(priorities, (size_t)PRIORITY_COUNT);

    for (i = 0; i < (size_t)PRIORITY_COUNT; ++i)
        shuffled[i] = (int)i;
    seed_rng(SEED_TARGETS);
    shuffle(shuffled, (size_t)PRIORITY_COUNT);
    for (i = 0; i < (size_t)PRIORITY_COUNT && target_count < (size_t)CHANGE_COUNT;
         ++i) {
        int id = shuffled[i];
        if (priorities[id] > 0)
            targets[target_count++] = id;
    }
    if (target_count != (size_t)CHANGE_COUNT) {
        fputs("not enough handles to lower\n", stderr);
        ok = false;
    }
    memcpy(current, priorities, (size_t)PRIORITY_COUNT * sizeof *current);

    /* Method A: the indexed heap, change_priority in place. */
    heap_init(&heap);
    for (i = 0; ok && i < (size_t)PRIORITY_COUNT; ++i) {
        handles[i] = heap_push(&heap, priorities[i]);
        if (handles[i] == HEAP_HANDLE_NONE)
            ok = false;
    }
    started = now_ms();
    for (i = 0; ok && i < (size_t)CHANGE_COUNT; ++i) {
        int id = targets[i];
        int fresh = priorities[id] / 2;
        if (!heap_change_priority(&heap, handles[id], fresh))
            ok = false;
    }
    indexed_change_ms = elapsed_ms(started);
    indexed_entries = heap_size(&heap);
    started = now_ms();
    for (i = 0; ok && i < (size_t)PRIORITY_COUNT; ++i) {
        if (!heap_pop(&heap, &indexed_sequence[i]))
            ok = false;
    }
    indexed_pop_ms = elapsed_ms(started);
    if (heap_size(&heap) != 0)
        ok = false;
    heap_free(&heap);

    /* Method B: duplicate entries, stale entries skipped on the way out. */
    if (ok && !entry_heap_init(&entry_heap, (size_t)PRIORITY_COUNT +
                                             (size_t)CHANGE_COUNT)) {
        fputs("out of memory\n", stderr);
        ok = false;
    }
    for (i = 0; ok && i < (size_t)PRIORITY_COUNT; ++i) {
        if (!entry_push(&entry_heap, priorities[i], i))
            ok = false;
    }
    started = now_ms();
    for (i = 0; ok && i < (size_t)CHANGE_COUNT; ++i) {
        int id = targets[i];
        int fresh = current[id] / 2;
        current[id] = fresh;
        if (!entry_push(&entry_heap, fresh, (size_t)id))
            ok = false;
    }
    reinsert_change_ms = elapsed_ms(started);
    reinsert_entries = entry_heap.size;
    at = 0;
    started = now_ms();
    while (ok && entry_heap.size > 0) {
        Entry entry = entry_pop(&entry_heap);
        if (entry.priority != current[entry.handle])
            continue;                       /* the old entry for this element */
        reinsert_sequence[at++] = entry.priority;
    }
    reinsert_pop_ms = elapsed_ms(started);
    if (at != (size_t)PRIORITY_COUNT)
        ok = false;
    entry_heap_free(&entry_heap);

    /* Both methods must agree on every effective priority, and the sequence
     * must be ascending. */
    if (ok) {
        if (!ascending(indexed_sequence, (size_t)PRIORITY_COUNT) ||
            !ascending(reinsert_sequence, (size_t)PRIORITY_COUNT)) {
            fputs("an effective sequence is not ascending\n", stderr);
            ok = false;
        }
        for (i = 0; ok && i < (size_t)PRIORITY_COUNT; ++i) {
            if (indexed_sequence[i] != reinsert_sequence[i]) {
                fputs("the two methods return different sequences\n", stderr);
                ok = false;
            }
        }
        if (ok) {
            for (i = 0; i < (size_t)PRIORITY_COUNT; ++i)
                checksum = checksum_add(checksum, indexed_sequence[i]);
        }
    }

    printf("200,000 priorities, 100,000 decreases\n");
    printf("%-23s %9s  %6s  %s\n", "method", "change_ms", "pop_ms",
           "heap_entries");
    printf("%-23s %9ld  %6ld  %zu\n", "indexed change_priority",
           indexed_change_ms, indexed_pop_ms, indexed_entries);
    printf("%-23s %9ld  %6ld  %zu\n", "reinsert duplicates", reinsert_change_ms,
           reinsert_pop_ms, reinsert_entries);
    printf("checksum: %llu\n", checksum);

    free(priorities);
    free(shuffled);
    free(targets);
    free(handles);
    free(indexed_sequence);
    free(reinsert_sequence);
    free(current);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
