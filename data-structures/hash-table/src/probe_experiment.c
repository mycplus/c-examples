/* probe_experiment.c - measured probe counts against the textbook formulas.
 * Builds the same 100,000 distinct 32-bit keys (xorshift64 state
 * 88172645463325252) into a linear-probing open table and a chaining table at
 * load factors 0.25, 0.50, 0.75 and 0.90, then averages the slots examined by
 * a successful lookup of every key and by an unsuccessful lookup of 100,000
 * absent keys from a second seed. The theory columns are computed at the load
 * the capacity actually gives: capacity = ceil(100000 / load), as the brief
 * requires.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic probe_experiment.c \
 *        -o probe_experiment
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { KEY_COUNT = 100000, MISS_COUNT = 100000, LOAD_CASES = 4 };

#define SEED_KEYS  88172645463325252ULL
#define SEED_MISS  0x9e3779b97f4a7c15ULL

static unsigned long long rng_state = SEED_KEYS;

static void rng_seed(unsigned long long seed)
{
    rng_state = seed;
}

/* xorshift64; the high half is returned so the key does not inherit the weak
 * low bits of the generator. */
static uint32_t next_key(void)
{
    unsigned long long x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return (uint32_t)(x >> 32);
}

/* splitmix64's finalizer, truncated to 32 bits: the fixed mixing hash for
 * integer keys. Both structures use it, so collisions do not favour one. */
static uint32_t mix32(uint32_t key)
{
    uint64_t x = (uint64_t)key + 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x = x ^ (x >> 31);
    return (uint32_t)x;
}

/* Records the keys already taken, so the 100,000 keys are distinct. */
enum { SET_SLOTS = 1 << 18 };
static uint32_t set_keys[SET_SLOTS];
static unsigned char set_used[SET_SLOTS];

static bool set_taken(uint32_t key)
{
    size_t index = (size_t)(mix32(key) & (SET_SLOTS - 1));
    while (set_used[index]) {
        if (set_keys[index] == key)
            return true;
        index = (index + 1) & (SET_SLOTS - 1);
    }
    set_used[index] = 1;
    set_keys[index] = key;
    return false;
}

/* Fills keys with 100,000 distinct 32-bit values from the key seed. */
static void fill_keys(uint32_t *keys)
{
    size_t found = 0;
    while (found < (size_t)KEY_COUNT) {
        uint32_t key = next_key();
        if (!set_taken(key))
            keys[found++] = key;
    }
}

/* Average slots examined by a successful lookup of every key, plus the largest
 * successful probe count, and by an unsuccessful lookup of MISS_COUNT keys
 * drawn from the second seed. Returns false on allocation failure. */
static bool measure_open(size_t capacity, const uint32_t *keys,
                         double *hit, size_t *max_probe, double *miss)
{
    uint32_t *slots = malloc(capacity * sizeof *slots);
    unsigned char *occupied = calloc(capacity, sizeof *occupied);
    if (slots == NULL || occupied == NULL) {
        free(slots);
        free(occupied);
        return false;
    }
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        size_t index = (size_t)(mix32(keys[i]) % (uint32_t)capacity);
        while (occupied[index])
            index = (index + 1) % capacity;
        occupied[index] = 1;
        slots[index] = keys[i];
    }

    double total = 0.0;
    size_t largest = 0;
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        size_t index = (size_t)(mix32(keys[i]) % (uint32_t)capacity);
        size_t probes = 0;
        for (;;) {
            probes++;
            if (occupied[index] && slots[index] == keys[i])
                break;
            index = (index + 1) % capacity;
        }
        total += (double)probes;
        if (probes > largest)
            largest = probes;
    }
    *hit = total / (double)KEY_COUNT;
    *max_probe = largest;

    rng_seed(SEED_MISS);
    total = 0.0;
    size_t measured = 0;
    while (measured < (size_t)MISS_COUNT) {
        uint32_t key = next_key();
        size_t index = (size_t)(mix32(key) % (uint32_t)capacity);
        size_t probes = 0;
        bool found = false;
        for (;;) {
            probes++;
            if (!occupied[index])
                break;
            if (slots[index] == key) {
                found = true;           /* absent key drawn by accident */
                break;
            }
            index = (index + 1) % capacity;
        }
        if (!found) {
            total += (double)probes;
            measured++;
        }
    }
    *miss = total / (double)MISS_COUNT;
    free(slots);
    free(occupied);
    return true;
}

/* Average key comparisons for a successful lookup of every key, the longest
 * chain, and the comparisons for MISS_COUNT absent keys from the second seed.
 * Returns false on allocation failure. */
static bool measure_chain(size_t capacity, const uint32_t *keys,
                          double *hit, size_t *max_chain, double *miss)
{
    int *heads = malloc(capacity * sizeof *heads);
    int *next = malloc(KEY_COUNT * sizeof *next);
    if (heads == NULL || next == NULL) {
        free(heads);
        free(next);
        return false;
    }
    for (size_t i = 0; i < capacity; ++i)
        heads[i] = -1;
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        size_t bucket = (size_t)(mix32(keys[i]) % (uint32_t)capacity);
        next[i] = heads[bucket];
        heads[bucket] = (int)i;
    }

    double total = 0.0;
    size_t largest = 0;
    for (size_t i = 0; i < capacity; ++i) {
        size_t length = 0;
        for (int node = heads[i]; node >= 0; node = next[node])
            length++;
        if (length > largest)
            largest = length;
    }
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        size_t bucket = (size_t)(mix32(keys[i]) % (uint32_t)capacity);
        size_t comparisons = 0;
        for (int node = heads[bucket]; node >= 0; node = next[node]) {
            comparisons++;
            if (keys[node] == keys[i])
                break;
        }
        total += (double)comparisons;
    }
    *hit = total / (double)KEY_COUNT;
    *max_chain = largest;

    rng_seed(SEED_MISS);
    total = 0.0;
    size_t measured = 0;
    while (measured < (size_t)MISS_COUNT) {
        uint32_t key = next_key();
        size_t bucket = (size_t)(mix32(key) % (uint32_t)capacity);
        size_t comparisons = 0;
        bool found = false;
        for (int node = heads[bucket]; node >= 0; node = next[node]) {
            comparisons++;
            if (keys[node] == key) {
                found = true;           /* absent key drawn by accident */
                break;
            }
        }
        if (!found) {
            total += (double)comparisons;
            measured++;
        }
    }
    *miss = total / (double)MISS_COUNT;
    free(heads);
    free(next);
    return true;
}

static void print_table(const char *title, const char *max_label,
                        const double load[LOAD_CASES],
                        const double hit[LOAD_CASES],
                        const double hit_theory[LOAD_CASES],
                        const double miss[LOAD_CASES],
                        const double miss_theory[LOAD_CASES],
                        const size_t max_value[LOAD_CASES])
{
    printf("%s\n", title);
    printf("load  hit  hit_theory  miss  miss_theory  %s\n", max_label);
    for (int i = 0; i < LOAD_CASES; ++i) {
        /* The field widths place every number under its heading: hit at
         * column 6, hit_theory 11, miss 23, miss_theory 29, max 42. */
        printf("%.2f  %-5.2f%-12.2f%-6.2f%-13.2f%zu\n",
               load[i], hit[i], hit_theory[i], miss[i], miss_theory[i],
               max_value[i]);
    }
}

int main(void)
{
    static const struct {
        int numerator;
        int denominator;
    } cases[LOAD_CASES] = { { 1, 4 }, { 1, 2 }, { 3, 4 }, { 9, 10 } };

    uint32_t *keys = malloc(KEY_COUNT * sizeof *keys);
    if (keys == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    rng_seed(SEED_KEYS);
    fill_keys(keys);

    double load[LOAD_CASES];
    double open_hit[LOAD_CASES];
    double open_hit_theory[LOAD_CASES];
    double open_miss[LOAD_CASES];
    double open_miss_theory[LOAD_CASES];
    size_t open_max[LOAD_CASES];
    double chain_hit[LOAD_CASES];
    double chain_hit_theory[LOAD_CASES];
    double chain_miss[LOAD_CASES];
    double chain_miss_theory[LOAD_CASES];
    size_t chain_max[LOAD_CASES];

    for (int i = 0; i < LOAD_CASES; ++i) {
        size_t capacity = ((size_t)KEY_COUNT * (size_t)cases[i].denominator +
                           (size_t)cases[i].numerator - 1) /
                          (size_t)cases[i].numerator;
        double actual = (double)KEY_COUNT / (double)capacity;
        load[i] = (double)cases[i].numerator /
                  (double)cases[i].denominator;
        open_hit_theory[i] = 0.5 * (1.0 + 1.0 / (1.0 - actual));
        open_miss_theory[i] = 0.5 * (1.0 + 1.0 /
                                     ((1.0 - actual) * (1.0 - actual)));
        chain_hit_theory[i] = 1.0 + actual / 2.0;
        chain_miss_theory[i] = actual;
        if (!measure_open(capacity, keys, &open_hit[i], &open_max[i],
                          &open_miss[i]) ||
            !measure_chain(capacity, keys, &chain_hit[i], &chain_max[i],
                           &chain_miss[i])) {
            fputs("out of memory\n", stderr);
            free(keys);
            return EXIT_FAILURE;
        }
    }

    print_table("open addressing, linear probing, 100000 keys", "max_probe",
                load, open_hit, open_hit_theory, open_miss,
                open_miss_theory, open_max);
    print_table("chaining, 100000 keys", "max_chain",
                load, chain_hit, chain_hit_theory, chain_miss,
                chain_miss_theory, chain_max);

    free(keys);
    return EXIT_SUCCESS;
}
