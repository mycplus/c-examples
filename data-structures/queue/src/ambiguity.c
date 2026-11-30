/* ambiguity.c - the full/empty experiment: three correct fixed capacity ring
 * designs (a count, one open slot, and a full flag) and one broken design
 * that tracks head and tail only, plus the timing of the three correct ones.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic ambiguity.c -o ambiguity
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static void fail_alloc(void)
{
    fputs("out of memory\n", stderr);
    exit(EXIT_FAILURE);
}

/* Design 1: keep a count. Empty means count == 0, full means count == capacity. */
typedef struct {
    int   *items;
    size_t capacity;
    size_t head;
    size_t count;
} CountRing;

static bool count_init(CountRing *q, size_t capacity)
{
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return false;
    q->capacity = capacity;
    q->head = 0;
    q->count = 0;
    return true;
}

static void count_free(CountRing *q)
{
    free(q->items);
}

static bool count_push(void *self, int value)
{
    CountRing *q = self;
    if (q->count == q->capacity)
        return false;
    q->items[(q->head + q->count) % q->capacity] = value;
    q->count++;
    return true;
}

static bool count_pop(void *self, int *out)
{
    CountRing *q = self;
    if (q->count == 0)
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    return true;
}

static bool count_empty(const void *self)
{
    const CountRing *q = self;
    return q->count == 0;
}

/* Design 2: leave one slot open. head == tail means empty and tail + 1 == head
 * means full, so the ring holds capacity - 1 elements. */
typedef struct {
    int   *items;
    size_t capacity;
    size_t head;
    size_t tail;
} SlotRing;

static bool slot_init(SlotRing *q, size_t capacity)
{
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return false;
    q->capacity = capacity;
    q->head = 0;
    q->tail = 0;
    return true;
}

static void slot_free(SlotRing *q)
{
    free(q->items);
}

static bool slot_push(void *self, int value)
{
    SlotRing *q = self;
    size_t next = (q->tail + 1) % q->capacity;
    if (next == q->head)
        return false;                      /* one slot stays open */
    q->items[q->tail] = value;
    q->tail = next;
    return true;
}

static bool slot_pop(void *self, int *out)
{
    SlotRing *q = self;
    if (q->head == q->tail)
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    return true;
}

static bool slot_empty(const void *self)
{
    const SlotRing *q = self;
    return q->head == q->tail;
}

/* Design 3: keep a full flag, so head == tail alone no longer means empty. */
typedef struct {
    int   *items;
    size_t capacity;
    size_t head;
    size_t tail;
    bool   full;
} FlagRing;

static bool flag_init(FlagRing *q, size_t capacity)
{
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return false;
    q->capacity = capacity;
    q->head = 0;
    q->tail = 0;
    q->full = false;
    return true;
}

static void flag_free(FlagRing *q)
{
    free(q->items);
}

static bool flag_push(void *self, int value)
{
    FlagRing *q = self;
    if (q->full)
        return false;
    q->items[q->tail] = value;
    q->tail = (q->tail + 1) % q->capacity;
    if (q->tail == q->head)
        q->full = true;
    return true;
}

static bool flag_pop(void *self, int *out)
{
    FlagRing *q = self;
    if (q->head == q->tail && !q->full)
        return false;
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->full = false;
    return true;
}

static bool flag_empty(const void *self)
{
    const FlagRing *q = self;
    return q->head == q->tail && !q->full;
}

/* The broken design: head and tail only. Full and empty both mean head == tail. */
typedef struct {
    int   *items;
    size_t capacity;
    size_t head;
    size_t tail;
} BrokenRing;

static bool broken_init(BrokenRing *q, size_t capacity)
{
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return false;
    q->capacity = capacity;
    q->head = 0;
    q->tail = 0;
    return true;
}

static void broken_free(BrokenRing *q)
{
    free(q->items);
}

static bool broken_push(void *self, int value)
{
    BrokenRing *q = self;
    q->items[q->tail] = value;
    q->tail = (q->tail + 1) % q->capacity;
    return true;
}

static bool broken_pop(void *self, int *out)
{
    BrokenRing *q = self;
    if (q->head == q->tail)
        return false;                      /* a full ring looks empty */
    *out = q->items[q->head];
    q->head = (q->head + 1) % q->capacity;
    return true;
}

static bool broken_empty(const void *self)
{
    const BrokenRing *q = self;
    return q->head == q->tail;
}

typedef struct {
    const char *name;
    void       *state;
    bool      (*push)(void *state, int value);
    bool      (*pop)(void *state, int *out);
    bool      (*empty)(const void *state);
} RingDesign;

static void demo_count(void)
{
    CountRing q;
    if (!count_init(&q, 8))
        fail_alloc();
    for (int value = 1; value <= 5; ++value)
        count_push(&q, value);
    printf("%-14s drained", "count:");
    int value = 0;
    while (count_pop(&q, &value))
        printf(" %d", value);
    printf(", empty %s\n", count_empty(&q) ? "true" : "false");
    count_free(&q);
}

static void demo_one_slot(void)
{
    SlotRing q;
    if (!slot_init(&q, 8))
        fail_alloc();
    for (int value = 1; value <= 5; ++value)
        slot_push(&q, value);
    printf("%-14s drained", "one-slot-open:");
    int value = 0;
    while (slot_pop(&q, &value))
        printf(" %d", value);
    printf(", empty %s", slot_empty(&q) ? "true" : "false");
    size_t held = 0;
    while (slot_push(&q, 0))
        held++;
    printf(", holds %zu of capacity %zu\n", held, q.capacity);
    slot_free(&q);
}

static void demo_flag(void)
{
    FlagRing q;
    if (!flag_init(&q, 8))
        fail_alloc();
    for (int value = 1; value <= 5; ++value)
        flag_push(&q, value);
    printf("%-14s drained", "flag:");
    int value = 0;
    while (flag_pop(&q, &value))
        printf(" %d", value);
    printf(", empty %s\n", flag_empty(&q) ? "true" : "false");
    flag_free(&q);
}

static void demo_broken(void)
{
    BrokenRing q;
    if (!broken_init(&q, 4))
        fail_alloc();
    for (int value = 1; value <= 4; ++value)
        broken_push(&q, value);
    int value = 0;
    bool popped = broken_pop(&q, &value);
    printf("%-14s capacity %d, %d pushes -> empty %s, pop -> %s\n",
           "broken ring:", 4, 4,
           broken_empty(&q) ? "true" : "false",
           popped ? "a value" : "false");
    broken_free(&q);
}

enum {
    TIMED_CAPACITY = 1024,
    TIMED_PAIRS = 100000000,
    TIMED_RUNS = 5
};

/* Runs one design five times and returns the median time in milliseconds.
 * Each run pushes and pops in turn; the checksum sink stops the optimizer
 * from removing the loop. */
static long time_design(RingDesign *design, unsigned long long *checksum)
{
    double samples[TIMED_RUNS];
    for (int run = 0; run < TIMED_RUNS; ++run) {
        volatile unsigned long long sum = 0;
        clock_t start = clock();
        for (size_t i = 0; i < (size_t)TIMED_PAIRS; ++i) {
            int value = (int)(i & (size_t)(TIMED_CAPACITY - 1));
            design->push(design->state, value);
            int out = 0;
            design->pop(design->state, &out);
            sum += (unsigned long long)(unsigned int)out;
        }
        clock_t stop = clock();
        samples[run] = (double)(stop - start) * 1000.0 / (double)CLOCKS_PER_SEC;
        *checksum = sum;
    }
    for (int i = 1; i < TIMED_RUNS; ++i) {
        double key = samples[i];
        int j = i - 1;
        while (j >= 0 && samples[j] > key) {
            samples[j + 1] = samples[j];
            j--;
        }
        samples[j + 1] = key;
    }
    return (long)(samples[TIMED_RUNS / 2] + 0.5);
}

int main(void)
{
    demo_count();
    demo_one_slot();
    demo_flag();
    demo_broken();

    CountRing count_q;
    SlotRing slot_q;
    FlagRing flag_q;
    if (!count_init(&count_q, TIMED_CAPACITY) ||
        !slot_init(&slot_q, TIMED_CAPACITY) ||
        !flag_init(&flag_q, TIMED_CAPACITY))
        fail_alloc();

    RingDesign designs[3] = {
        { "count",         &count_q, count_push, count_pop, count_empty },
        { "one-slot-open", &slot_q,  slot_push,  slot_pop,  slot_empty  },
        { "flag",          &flag_q,  flag_push,  flag_pop,  flag_empty  }
    };
    long milliseconds[3];
    unsigned long long checksums[3];
    for (int i = 0; i < 3; ++i)
        milliseconds[i] = time_design(&designs[i], &checksums[i]);

    printf("100,000,000 push + pop pairs, median of 5 runs (ms)\n");
    for (int i = 0; i < 3; ++i)
        printf("%-14s %ld\n", designs[i].name, milliseconds[i]);

    int status = EXIT_SUCCESS;
    if (checksums[0] != checksums[1] || checksums[0] != checksums[2]) {
        fputs("checksum differs between the three designs\n", stderr);
        status = EXIT_FAILURE;
    }
    printf("checksum: %llu\n", checksums[0]);

    count_free(&count_q);
    slot_free(&slot_q);
    flag_free(&flag_q);
    return status;
}
