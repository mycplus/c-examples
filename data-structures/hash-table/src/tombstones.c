/* tombstones.c - deletion churn in an open-addressed table. A 131,072-slot
 * linear-probing table is filled to a load of 0.75 (98,304 keys). Average hit
 * probes and average miss probes are measured, then four churn rounds delete
 * every sixth live key and insert the same number of fresh keys, and the
 * measurements are repeated. Finally the table is rebuilt from its live keys,
 * which drops every tombstone, and measured once more.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic tombstones.c -o tombstones
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    CAPACITY = 131072,
    INITIAL_KEYS = 98304,       /* 0.75 of the capacity */
    ABSENT_KEYS = 10000,
    CHURN_ROUNDS = 4
};

#define SEED_INSERT 88172645463325252ULL
#define SEED_FRESH  0x2545f4914f6cdd1dULL
#define SEED_ABSENT 0x9e3779b97f4a7c15ULL
#define SEED_CHOICE 0xabcdef0123456789ULL

static unsigned long long rng_state = SEED_INSERT;
static unsigned long long choice_state = SEED_CHOICE;

static void rng_seed(unsigned long long seed)
{
    rng_state = seed;
}

/* xorshift64; the high half is returned, as in the other experiments. */
static uint32_t next_from(unsigned long long *state)
{
    unsigned long long x = *state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *state = x;
    return (uint32_t)(x >> 32);
}

static uint32_t next_random(void)
{
    return next_from(&rng_state);
}

static uint32_t next_choice(void)
{
    return next_from(&choice_state);
}

/* splitmix64's finalizer, truncated to 32 bits: the fixed mixing hash. */
static uint32_t mix32(uint32_t key)
{
    uint64_t x = (uint64_t)key + 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x = x ^ (x >> 31);
    return (uint32_t)x;
}

typedef enum {
    STATE_EMPTY = 0,
    STATE_OCCUPIED = 1,
    STATE_TOMBSTONE = 2
} SlotState;

typedef struct {
    uint32_t      *keys;       /* valid in occupied slots only */
    unsigned char *states;     /* one SlotState per slot        */
    size_t         capacity;   /* fixed at CAPACITY             */
    size_t         live;
    size_t         tombstones;
} ChurnTable;

/* Remembers every key ever inserted so the "fresh" keys are genuinely new. */
enum { HISTORY_SLOTS = 1 << 19 };
static uint32_t history_keys[HISTORY_SLOTS];
static unsigned char history_used[HISTORY_SLOTS];

/* Returns true if the key is new, and records it. */
static bool history_add(uint32_t key)
{
    size_t index = (size_t)(mix32(key) & (HISTORY_SLOTS - 1));
    while (history_used[index]) {
        if (history_keys[index] == key)
            return false;
        index = (index + 1) & (HISTORY_SLOTS - 1);
    }
    history_used[index] = 1;
    history_keys[index] = key;
    return true;
}

static bool history_contains(uint32_t key)
{
    size_t index = (size_t)(mix32(key) & (HISTORY_SLOTS - 1));
    while (history_used[index]) {
        if (history_keys[index] == key)
            return true;
        index = (index + 1) & (HISTORY_SLOTS - 1);
    }
    return false;
}

static bool table_init(ChurnTable *table)
{
    table->keys = malloc((size_t)CAPACITY * sizeof *table->keys);
    table->states = calloc((size_t)CAPACITY, sizeof *table->states);
    table->capacity = CAPACITY;
    table->live = 0;
    table->tombstones = 0;
    if (table->keys == NULL || table->states == NULL) {
        free(table->keys);
        free(table->states);
        table->keys = NULL;
        table->states = NULL;
        return false;
    }
    return true;
}

static void table_free(ChurnTable *table)
{
    free(table->keys);
    free(table->states);
    table->keys = NULL;
    table->states = NULL;
    table->capacity = 0;
    table->live = 0;
    table->tombstones = 0;
}

/* Probes for key, writing the number of slots examined to *probes.
 * Returns true when the key is live; an absent key stops at an empty slot. */
static bool table_probe(const ChurnTable *table, uint32_t key,
                        size_t *probes)
{
    size_t index = (size_t)(mix32(key) % (uint32_t)table->capacity);
    for (size_t step = 0; step < table->capacity; ++step) {
        if (table->states[index] == STATE_EMPTY) {
            *probes = step + 1;
            return false;
        }
        if (table->states[index] == STATE_OCCUPIED &&
            table->keys[index] == key) {
            *probes = step + 1;
            return true;
        }
        index = (index + 1) % table->capacity;
    }
    *probes = table->capacity;
    return false;
}

/* Inserts a key that is known to be absent: the first slot that is not
 * occupied, a tombstone or an empty slot, takes it. */
static bool table_put_new(ChurnTable *table, uint32_t key)
{
    size_t index = (size_t)(mix32(key) % (uint32_t)table->capacity);
    for (size_t step = 0; step < table->capacity; ++step) {
        if (table->states[index] != STATE_OCCUPIED) {
            if (table->states[index] == STATE_TOMBSTONE)
                table->tombstones--;
            table->states[index] = STATE_OCCUPIED;
            table->keys[index] = key;
            table->live++;
            return true;
        }
        index = (index + 1) % table->capacity;
    }
    return false;
}

/* Averages the probes of a successful lookup of every live key and of an
 * unsuccessful lookup of ABSENT_KEYS keys that were never inserted. */
static void table_measure(const ChurnTable *table, double *hit, double *miss)
{
    double total = 0.0;
    for (size_t i = 0; i < table->capacity; ++i) {
        if (table->states[i] != STATE_OCCUPIED)
            continue;
        size_t probes = 0;
        table_probe(table, table->keys[i], &probes);
        total += (double)probes;
    }
    *hit = total / (double)table->live;

    rng_seed(SEED_ABSENT);
    total = 0.0;
    size_t measured = 0;
    while (measured < (size_t)ABSENT_KEYS) {
        uint32_t key = next_random();
        if (history_contains(key))
            continue;                  /* a used key is not an absent key */
        size_t probes = 0;
        if (table_probe(table, key, &probes)) {
            fprintf(stderr, "internal error: absent key is present\n");
            exit(EXIT_FAILURE);
        }
        total += (double)probes;
        measured++;
    }
    *miss = total / (double)ABSENT_KEYS;
}

static void print_row(const char *label, const ChurnTable *table,
                      double hit, double miss)
{
    /* Fields sit under the heading columns: live at 7, tombstones at 15,
     * hit at 27, miss at 33. */
    printf("%-7s%-8zu%-12zu%-6.2f%.2f\n",
           label, table->live, table->tombstones, hit, miss);
}

/* Removes one in six live keys, chosen uniformly: the live slots are shuffled
 * first. Removing every sixth live slot in slot order would bias the survivor
 * set toward particular hash values and distort the after-rehash measurement.
 * 98,304 live keys give exactly 16,384 removals per round. */
static size_t remove_every_sixth(ChurnTable *table)
{
    size_t *slots = malloc(table->live * sizeof *slots);
    if (slots == NULL) {
        fputs("out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    size_t count = 0;
    for (size_t i = 0; i < table->capacity; ++i) {
        if (table->states[i] == STATE_OCCUPIED)
            slots[count++] = i;
    }
    for (size_t i = count; i > 1; --i) {
        size_t j = (size_t)(next_choice() % i);
        size_t swap = slots[i - 1];
        slots[i - 1] = slots[j];
        slots[j] = swap;
    }
    size_t removed = 0;
    for (size_t i = 0; i < count / 6; ++i) {
        table->states[slots[i]] = STATE_TOMBSTONE;
        table->live--;
        table->tombstones++;
        removed++;
    }
    free(slots);
    return removed;
}

int main(void)
{
    ChurnTable table;
    if (!table_init(&table)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    rng_seed(SEED_INSERT);
    while (table.live < (size_t)INITIAL_KEYS) {
        uint32_t key = next_random();
        if (history_add(key))
            table_put_new(&table, key);
    }

    puts("open addressing, 131072 slots, linear probing");
    puts("round  live    tombstones  hit   miss");

    double hit = 0.0;
    double miss = 0.0;
    table_measure(&table, &hit, &miss);
    print_row("start", &table, hit, miss);

    static const char *const round_names[CHURN_ROUNDS] = {
        "churn1", "churn2", "churn3", "churn4"
    };
    rng_seed(SEED_FRESH);
    for (int round = 0; round < CHURN_ROUNDS; ++round) {
        size_t removed = remove_every_sixth(&table);
        for (size_t i = 0; i < removed; ++i) {
            uint32_t key = next_random();
            while (!history_add(key))
                key = next_random();
            if (!table_put_new(&table, key)) {
                fputs("internal error: the table is full\n", stderr);
                table_free(&table);
                return EXIT_FAILURE;
            }
        }
        table_measure(&table, &hit, &miss);
        print_row(round_names[round], &table, hit, miss);
    }

    /* Rebuild from the live keys: same capacity, fresh slot array, no
     * tombstones. */
    ChurnTable rebuilt;
    if (!table_init(&rebuilt)) {
        fputs("out of memory\n", stderr);
        table_free(&table);
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < table.capacity; ++i) {
        if (table.states[i] == STATE_OCCUPIED &&
            !table_put_new(&rebuilt, table.keys[i])) {
            fputs("internal error: the rebuilt table is full\n", stderr);
            table_free(&table);
            table_free(&rebuilt);
            return EXIT_FAILURE;
        }
    }
    table_free(&table);
    table_measure(&rebuilt, &hit, &miss);
    print_row("rehash", &rebuilt, hit, miss);
    table_free(&rebuilt);
    return EXIT_SUCCESS;
}
