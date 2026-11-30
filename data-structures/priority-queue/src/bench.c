/* bench.c - a binary heap against a sorted array at 100,000 priorities.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic bench.c -o bench
 *
 * Both structures insert a shuffled permutation of 0..99,999 and then extract
 * the minimum until empty; the insert phase and the extract phase are timed
 * separately. The sorted array keeps its values ascending with a binary search
 * plus memmove on the way in and a memmove from the front on the way out, so
 * its insert and extract phases are both quadratic. That is the baseline the
 * heap's O(log n) repair is measured against.
 *
 * The checksum is FNV-1a 64 over the four bytes of every extracted priority,
 * low byte first, seeded with the FNV offset basis. It must agree between the
 * two structures: both return the same ascending sequence. Any disagreement,
 * or an extracted sequence that is not ascending, fails the run.
 */
#define main heap_demo_main
#include "../src/heap.c"
#undef main

#include <string.h>
#include <time.h>

enum { PRIORITY_COUNT = 100000 };

#define SEED_SHUFFLE 0x9e3779b97f4a7c15ULL
#define FNV_OFFSET   1469598103934665603ULL
#define FNV_PRIME    1099511628211ULL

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

/* Pushes every priority, then pops every priority. Returns true when the
 * extraction is ascending and meets the permutation's ends. */
static bool run_heap(const int *priorities, size_t count, long *insert_ms,
                     long *extract_ms, unsigned long long *sum)
{
    Heap heap;
    double started = 0.0;
    size_t i;
    int previous = 0;
    bool ascending = true;

    heap_init(&heap);
    *sum = FNV_OFFSET;
    started = now_ms();
    for (i = 0; i < count; ++i) {
        if (heap_push(&heap, priorities[i]) == HEAP_HANDLE_NONE) {
            heap_free(&heap);
            return false;
        }
    }
    *insert_ms = elapsed_ms(started);
    started = now_ms();
    for (i = 0; i < count; ++i) {
        int value = 0;
        if (!heap_pop(&heap, &value)) {
            ascending = false;
            break;
        }
        if (i == 0) {
            if (value != 0)
                ascending = false;
        } else if (value <= previous) {
            ascending = false;
        }
        previous = value;
        *sum = checksum_add(*sum, value);
    }
    *extract_ms = elapsed_ms(started);
    if (heap_size(&heap) != 0)
        ascending = false;
    heap_free(&heap);
    return ascending && previous == (int)count - 1;
}

/* The sorted-array baseline: keep an ascending array, binary search plus a
 * memmove in, a memmove from the front out. */
static bool run_sorted_array(const int *priorities, size_t count,
                             long *insert_ms, long *extract_ms,
                             unsigned long long *sum)
{
    int *values = malloc(count * sizeof *values);
    size_t size = 0;
    size_t i;
    double started = 0.0;
    int previous = 0;
    bool ascending = true;

    if (values == NULL)
        return false;
    *sum = FNV_OFFSET;
    started = now_ms();
    for (i = 0; i < count; ++i) {
        size_t lo = 0;
        size_t hi = size;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (values[mid] < priorities[i])
                lo = mid + 1;
            else
                hi = mid;
        }
        memmove(&values[lo + 1], &values[lo], (size - lo) * sizeof *values);
        values[lo] = priorities[i];
        size++;
    }
    *insert_ms = elapsed_ms(started);
    started = now_ms();
    for (i = 0; i < count; ++i) {
        int value = values[0];
        if (i == 0) {
            if (value != 0)
                ascending = false;
        } else if (value <= previous) {
            ascending = false;
        }
        previous = value;
        *sum = checksum_add(*sum, value);
        memmove(&values[0], &values[1], (size - 1) * sizeof *values);
        size--;
    }
    *extract_ms = elapsed_ms(started);
    free(values);
    return ascending && size == 0 && previous == (int)count - 1;
}

int main(void)
{
    int *priorities = malloc((size_t)PRIORITY_COUNT * sizeof *priorities);
    long heap_insert = 0;
    long heap_extract = 0;
    long array_insert = 0;
    long array_extract = 0;
    unsigned long long heap_sum = 0;
    unsigned long long array_sum = 0;
    bool heap_ok;
    bool array_ok;
    int i;

    if (priorities == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (i = 0; i < PRIORITY_COUNT; ++i)
        priorities[i] = i;
    rng_state = SEED_SHUFFLE;
    shuffle(priorities, (size_t)PRIORITY_COUNT);

    printf("100,000 priorities, insert all then extract until empty\n");
    printf("%-14s %9s  %10s  %8s  %s\n", "structure", "insert_ms",
           "extract_ms", "total_ms", "checksum");

    heap_ok = run_heap(priorities, (size_t)PRIORITY_COUNT, &heap_insert,
                       &heap_extract, &heap_sum);
    printf("%-14s %9ld  %10ld  %8ld  %llu\n", "binary heap", heap_insert,
           heap_extract, heap_insert + heap_extract, heap_sum);

    array_ok = run_sorted_array(priorities, (size_t)PRIORITY_COUNT,
                                &array_insert, &array_extract, &array_sum);
    printf("%-14s %9ld  %10ld  %8ld  %llu\n", "sorted array", array_insert,
           array_extract, array_insert + array_extract, array_sum);

    free(priorities);
    if (!heap_ok || !array_ok) {
        fputs("the extracted sequence is not the ascending permutation\n",
              stderr);
        return EXIT_FAILURE;
    }
    if (heap_sum != array_sum) {
        fputs("the two structures disagree on the checksum\n", stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
