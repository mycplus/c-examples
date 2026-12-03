/* test_heap.c - tests for src/heap.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_heap.c -o test_heap
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The differential test keeps a sorted array as the model and checks every
 * operation against it over 200,000 random push, pop and change_priority
 * calls. After every 1,000 operations it checks the heap property, the index
 * map both ways, and the live count. Separate tests cover handling of invalid
 * handles, duplicates, changes in both directions, heapify against repeated
 * push, growth, and an empty heap. A 100,000-round churn pushes and pops one
 * element at a time and checks the structure every 1,000 rounds.
 */
#define main heap_demo_main
#include "../src/heap.c"
#undef main

#include <limits.h>
#include <string.h>

enum {
    OPS = 200000,
    CHECK_EVERY = 1000,
    MODEL_MAX = 4096,
    LIVE_LIMIT = 1500,      /* the differential test pops before it grows past this */
    PRIORITY_RANGE = 1000,
    CHURN_ROUNDS = 100000,
    HANDLE_OPS = 2000,
    HEAPIFY_TRIALS = 100,
    HEAPIFY_MAX = 2000,
    GROWTH_COUNT = 1000,
    HANDLE_ARRAY = OPS + 2  /* one entry per handle the differential test can issue */
};

static int failures = 0;

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* A small deterministic generator so every platform sees the same sequence. */
static unsigned long long rng_state = 88172645463325252ULL;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

/* The model: a sorted plain array of the priorities that are live. */
static int model[MODEL_MAX];
static size_t model_size;

static size_t model_lower_bound(int priority)
{
    size_t lo = 0;
    size_t hi = model_size;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (model[mid] < priority)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static bool model_insert(int priority)
{
    size_t at = model_lower_bound(priority);
    if (model_size >= (size_t)MODEL_MAX) {
        fprintf(stderr, "%s: model full\n", __FILE__);
        failures++;
        return false;
    }
    memmove(&model[at + 1], &model[at], (model_size - at) * sizeof model[0]);
    model[at] = priority;
    model_size++;
    return true;
}

static void model_remove_at(size_t at)
{
    memmove(&model[at], &model[at + 1],
            (model_size - at - 1) * sizeof model[0]);
    model_size--;
}

/* Removes one copy of old, which must be present, then inserts new. */
static void model_change(int old, int fresh)
{
    size_t at = model_lower_bound(old);
    if (at == model_size || model[at] != old) {
        fprintf(stderr, "%s: model lost priority %d\n", __FILE__, old);
        failures++;
        return;
    }
    model_remove_at(at);
    model_insert(fresh);
}

/* The heap property, the index map both ways, and the live handle count. */
static void check_consistent(const Heap *heap)
{
    size_t slot;
    size_t live = 0;
    CHECK(heap->size <= heap->capacity);
    CHECK(heap->next_handle <= heap->slot_capacity);
    for (slot = 0; slot < heap->size; ++slot) {
        CHECK(heap->handles[slot] < heap->next_handle);
        CHECK(heap->slots[heap->handles[slot]] == slot);
        if (slot > 0) {
            size_t parent = (slot - 1) / 2;
            CHECK(heap->priorities[parent] <= heap->priorities[slot]);
        }
    }
    for (slot = 0; slot < heap->next_handle; ++slot) {
        if (heap->slots[slot] != HEAP_SLOT_NONE) {
            CHECK(heap->slots[slot] < heap->size);
            live++;
        }
    }
    CHECK(live == heap->size);
}

static void test_empty(void)
{
    Heap heap;
    int priority = 12345;
    int value = 0;
    HeapHandle handle = HEAP_HANDLE_NONE;

    heap_init(&heap);
    CHECK(heap_size(&heap) == 0);
    CHECK(heap_empty(&heap));
    CHECK(!heap_peek(&heap, &priority));
    CHECK(priority == 12345);
    CHECK(!heap_pop(&heap, &value));
    CHECK(!heap_change_priority(&heap, 0, 1));
    CHECK(!heap_change_priority(&heap, HEAP_HANDLE_NONE, 1));
    check_consistent(&heap);
    CHECK(heap_build(&heap, NULL, 0));
    CHECK(heap_size(&heap) == 0);
    CHECK(heap_empty(&heap));
    CHECK(!heap_peek(&heap, &priority));
    heap_free(&heap);
    heap_free(&heap);                       /* freeing twice is harmless */
    CHECK(heap_size(&heap) == 0);

    handle = heap_push(&heap, INT_MIN);
    CHECK(handle != HEAP_HANDLE_NONE);
    CHECK(heap_peek(&heap, &priority) && priority == INT_MIN);
    CHECK(heap_pop(&heap, &value) && value == INT_MIN);
    CHECK(heap_empty(&heap));
    heap_free(&heap);
}

static void test_order_and_duplicates(void)
{
    static const int priorities[] = { 4, 2, 4, 2, 4 };
    static const int expected[] = { 2, 2, 4, 4, 4 };
    Heap heap;
    size_t i;

    heap_init(&heap);
    for (i = 0; i < sizeof priorities / sizeof priorities[0]; ++i) {
        HeapHandle handle = heap_push(&heap, priorities[i]);
        CHECK(handle != HEAP_HANDLE_NONE);
        CHECK(handle == (HeapHandle)i);
    }
    check_consistent(&heap);
    CHECK(heap_size(&heap) == 5);
    for (i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        int value = 0;
        CHECK(heap_pop(&heap, &value));
        CHECK(value == expected[i]);
    }
    CHECK(heap_empty(&heap));
    CHECK(!heap_pop(&heap, NULL));
    heap_free(&heap);
}

static void test_growth(void)
{
    Heap heap;
    int value = 0;
    int i;

    heap_init(&heap);
    for (i = 0; i < GROWTH_COUNT; ++i) {
        HeapHandle handle = heap_push(&heap, GROWTH_COUNT - 1 - i);
        CHECK(handle != HEAP_HANDLE_NONE);
    }
    CHECK(heap_size(&heap) == (size_t)GROWTH_COUNT);
    check_consistent(&heap);
    for (i = 0; i < GROWTH_COUNT; ++i) {
        CHECK(heap_pop(&heap, &value));
        CHECK(value == i);
    }
    CHECK(heap_empty(&heap));
    heap_free(&heap);
}

static void test_change_directions(void)
{
    Heap heap;
    HeapHandle low = HEAP_HANDLE_NONE;
    HeapHandle middle = HEAP_HANDLE_NONE;
    HeapHandle high = HEAP_HANDLE_NONE;
    int value = 0;

    heap_init(&heap);
    low = heap_push(&heap, 10);
    middle = heap_push(&heap, 20);
    high = heap_push(&heap, 30);
    CHECK(low != HEAP_HANDLE_NONE && middle != HEAP_HANDLE_NONE &&
          high != HEAP_HANDLE_NONE);
    check_consistent(&heap);

    /* Raising the minimum and lowering the maximum in both directions. */
    CHECK(heap_change_priority(&heap, low, 40));
    CHECK(heap_peek(&heap, &value) && value == 20);
    check_consistent(&heap);
    CHECK(heap_change_priority(&heap, high, 5));
    CHECK(heap_peek(&heap, &value) && value == 5);
    check_consistent(&heap);
    CHECK(heap_change_priority(&heap, middle, 50));
    CHECK(heap_peek(&heap, &value) && value == 5);
    check_consistent(&heap);
    CHECK(heap_change_priority(&heap, high, 5));   /* same priority is fine */
    CHECK(heap_size(&heap) == 3);
    check_consistent(&heap);

    CHECK(heap_pop(&heap, &value) && value == 5);
    CHECK(heap_pop(&heap, &value) && value == 40);
    CHECK(heap_pop(&heap, &value) && value == 50);
    CHECK(heap_empty(&heap));
    heap_free(&heap);
}

static void test_invalid_handles(void)
{
    Heap heap;
    HeapHandle first = HEAP_HANDLE_NONE;
    HeapHandle second = HEAP_HANDLE_NONE;
    HeapHandle third = HEAP_HANDLE_NONE;
    int value = 0;
    int peek = 0;

    heap_init(&heap);
    first = heap_push(&heap, 10);
    second = heap_push(&heap, 20);
    third = heap_push(&heap, 30);
    CHECK(first != HEAP_HANDLE_NONE && second != HEAP_HANDLE_NONE &&
          third != HEAP_HANDLE_NONE);
    CHECK(heap_pop(&heap, &value) && value == 10);  /* first is now dead */
    CHECK(heap_peek(&heap, &peek) && peek == 20);
    check_consistent(&heap);

    /* A dead handle is rejected and the heap is untouched. */
    CHECK(!heap_change_priority(&heap, first, 0));
    CHECK(heap_peek(&heap, &peek) && peek == 20);
    CHECK(heap_size(&heap) == 2);
    check_consistent(&heap);

    /* A handle that was never issued is rejected too. */
    CHECK(!heap_change_priority(&heap, heap.next_handle, 0));
    CHECK(!heap_change_priority(&heap, heap.next_handle + 1000, 0));
    CHECK(!heap_change_priority(&heap, HEAP_HANDLE_NONE, 0));
    CHECK(heap_peek(&heap, &peek) && peek == 20);
    CHECK(heap_size(&heap) == 2);
    check_consistent(&heap);

    /* The live handles still work after the rejections. */
    CHECK(heap_change_priority(&heap, third, 15));
    CHECK(heap_peek(&heap, &peek) && peek == 15);
    check_consistent(&heap);
    CHECK(heap_pop(&heap, &value) && value == 15);
    CHECK(heap_pop(&heap, &value) && value == 20);
    CHECK(heap_empty(&heap));
    heap_free(&heap);
}

/* Pushes and changes below move elements through every kind of swap; the
 * index map is checked after each one, so a handle always finds its element. */
static void test_handle_resolution(void)
{
    static int priorities[HANDLE_OPS];
    Heap heap;
    HeapHandle handles[HANDLE_OPS];
    size_t i;

    for (i = 0; i < (size_t)HANDLE_OPS; ++i)
        priorities[i] = (int)(next_rand() % PRIORITY_RANGE);
    heap_init(&heap);
    for (i = 0; i < (size_t)HANDLE_OPS; ++i) {
        handles[i] = heap_push(&heap, priorities[i]);
        CHECK(handles[i] != HEAP_HANDLE_NONE);
        check_consistent(&heap);
    }
    for (i = 0; i < (size_t)HANDLE_OPS; ++i) {
        int fresh = (int)(next_rand() % PRIORITY_RANGE);
        CHECK(heap_change_priority(&heap, handles[i], fresh));
        check_consistent(&heap);
    }
    heap_free(&heap);
}

static void test_heapify_matches_push(void)
{
    int priorities[HEAPIFY_MAX];
    size_t trial;
    size_t i;

    for (trial = 0; trial < (size_t)HEAPIFY_TRIALS; ++trial) {
        size_t count = (size_t)(next_rand() % (HEAPIFY_MAX + 1));
        Heap built;
        Heap pushed;
        heap_init(&built);
        heap_init(&pushed);
        for (i = 0; i < count; ++i)
            priorities[i] = (int)(next_rand() % PRIORITY_RANGE);
        CHECK(heap_build(&built, priorities, count));
        for (i = 0; i < count; ++i)
            CHECK(heap_push(&pushed, priorities[i]) != HEAP_HANDLE_NONE);
        CHECK(heap_size(&built) == count);
        CHECK(heap_size(&pushed) == count);
        check_consistent(&built);
        for (i = 0; i < count; ++i) {
            int a = 0;
            int b = 0;
            CHECK(heap_pop(&built, &a));
            CHECK(heap_pop(&pushed, &b));
            CHECK(a == b);
        }
        CHECK(heap_empty(&built));
        CHECK(heap_empty(&pushed));
        heap_free(&built);
        heap_free(&pushed);
    }
}

static void test_heapify_replaces_contents(void)
{
    static const int first[] = { 5, 4, 3, 2, 1 };
    static const int second[] = { 20, 10, 30 };
    Heap heap;
    int value = 0;
    size_t i;

    HeapHandle old[sizeof first / sizeof first[0]];

    heap_init(&heap);
    for (i = 0; i < sizeof first / sizeof first[0]; ++i) {
        old[i] = heap_push(&heap, first[i]);
        CHECK(old[i] != HEAP_HANDLE_NONE);
    }
    CHECK(heap_build(&heap, second, sizeof second / sizeof second[0]));
    CHECK(heap_size(&heap) == 3);
    check_consistent(&heap);
    /* The handles from before the build are dead, so none of them reaches a
     * new element; the new ones are numbered after them. */
    for (i = 0; i < sizeof old / sizeof old[0]; ++i)
        CHECK(!heap_change_priority(&heap, old[i], -1));
    CHECK(heap_peek(&heap, &value) && value == 10);
    check_consistent(&heap);
    CHECK(heap_pop(&heap, &value) && value == 10);
    CHECK(heap_pop(&heap, &value) && value == 20);
    CHECK(heap_pop(&heap, &value) && value == 30);
    CHECK(heap_build(&heap, NULL, 0));
    CHECK(heap_empty(&heap));
    heap_free(&heap);
}

/* 200,000 random operations against the sorted-array model. */
static int current[HANDLE_ARRAY];
static HeapHandle live_handles[HANDLE_ARRAY];
static size_t live_index[HANDLE_ARRAY];
static size_t live_count;

static void live_add(HeapHandle handle)
{
    live_index[handle] = live_count;
    live_handles[live_count++] = handle;
}

static void live_remove(HeapHandle handle)
{
    size_t at = live_index[handle];
    HeapHandle last = live_handles[--live_count];
    live_handles[at] = last;
    live_index[last] = at;
}

static void test_differential(void)
{
    Heap heap;
    HeapHandle handle = HEAP_HANDLE_NONE;
    int step;

    heap_init(&heap);
    model_size = 0;
    live_count = 0;
    for (step = 0; step < OPS; ++step) {
        unsigned long long r = next_rand();
        unsigned action = (unsigned)((r >> 33) % 100u);
        int priority = (int)((r >> 8) % PRIORITY_RANGE);

        if (model_size < LIVE_LIMIT && (action < 45 || model_size < 400)) {
            handle = heap_push(&heap, priority);
            CHECK(handle != HEAP_HANDLE_NONE);
            if (handle == HEAP_HANDLE_NONE)
                break;
            current[handle] = priority;
            live_add(handle);
            CHECK(model_insert(priority));
        } else if (action < 70) {
            int value = 0;
            if (model_size == 0) {
                CHECK(!heap_pop(&heap, &value));
            } else {
                handle = heap.handles[0];   /* the root handle, before the pop */
                CHECK(heap_pop(&heap, &value));
                CHECK(value == model[0]);
                model_remove_at(0);
                live_remove(handle);
            }
        } else {
            if (live_count > 0) {
                size_t at = (size_t)((r >> 15) % (unsigned long long)live_count);
                int old = 0;
                int fresh = (int)((r >> 24) % PRIORITY_RANGE);
                handle = live_handles[at];
                old = current[handle];
                CHECK(heap_change_priority(&heap, handle, fresh));
                model_change(old, fresh);
                current[handle] = fresh;
            }
        }
        CHECK(heap_size(&heap) == model_size);
        if ((step + 1) % CHECK_EVERY == 0)
            check_consistent(&heap);
    }

    /* Emptied one at a time, the heap prints the model's sorted order. */
    {
        size_t i;
        for (i = 0; i < model_size; ++i) {
            int value = 0;
            CHECK(heap_pop(&heap, &value));
            CHECK(value == model[i]);
        }
    }
    CHECK(heap_empty(&heap));
    check_consistent(&heap);
    heap_free(&heap);
}

/* 100,000 rounds that each pop the minimum and push a new priority, so the
 * heap keeps a fixed population and the index map churns. */
static void test_churn(void)
{
    enum { CHURN_SIZE = 100 };
    Heap heap;
    int round;
    int i;
    int previous = 0;

    heap_init(&heap);
    for (i = 0; i < CHURN_SIZE; ++i)
        CHECK(heap_push(&heap, (int)(next_rand() % PRIORITY_RANGE)) !=
              HEAP_HANDLE_NONE);
    for (round = 0; round < CHURN_ROUNDS; ++round) {
        int value = 0;
        int fresh = (int)(next_rand() % PRIORITY_RANGE);
        CHECK(heap_pop(&heap, &value));
        CHECK(heap_push(&heap, fresh) != HEAP_HANDLE_NONE);
        CHECK(heap_size(&heap) == (size_t)CHURN_SIZE);
        if (round % CHECK_EVERY == 0)
            check_consistent(&heap);
    }
    check_consistent(&heap);
    for (i = 0; i < CHURN_SIZE; ++i) {
        int value = 0;
        CHECK(heap_pop(&heap, &value));
        if (i > 0)
            CHECK(previous <= value);
        previous = value;
    }
    CHECK(heap_empty(&heap));
    heap_free(&heap);
}

int main(void)
{
    test_empty();
    test_order_and_duplicates();
    test_growth();
    test_change_directions();
    test_invalid_handles();
    test_handle_resolution();
    test_heapify_matches_push();
    test_heapify_replaces_contents();
    test_differential();
    test_churn();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("heap: all tests passed");
    return EXIT_SUCCESS;
}
