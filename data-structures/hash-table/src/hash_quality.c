/* hash_quality.c - the weak hash against the good hash on realistic keys.
 * Builds 50,000 distinct email-shaped keys (first.lastN@example.com, from the
 * two fixed name tables below) into a chaining map with 131,072 buckets, once
 * per hash function: the first byte of the key, the sum of all bytes (no
 * position mixing) and FNV-1a 32 bit. For each it reports the longest chain,
 * the mean length of a non-empty chain, the mean comparisons of a successful
 * lookup of every key, and the mean comparisons of an unsuccessful lookup of
 * 100,000 absent keys of the same shape drawn from a second seed.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic hash_quality.c -o hash_quality
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    KEY_COUNT = 50000,
    BUCKETS = 131072,
    MISS_COUNT = 100000,
    MAX_KEY = 48
};

#define SEED_MISS 0x9e3779b97f4a7c15ULL

/* Two fixed 64-name tables. The same table drives the present keys and the
 * absent keys, so a weak hash cannot hide behind an unusual key shape. */
static const char *const FIRST_NAMES[64] = {
    "james", "mary", "robert", "patricia", "john", "jennifer", "michael",
    "linda", "david", "elizabeth", "william", "barbara", "richard", "susan",
    "joseph", "jessica", "thomas", "sarah", "charles", "karen", "christopher",
    "nancy", "daniel", "lisa", "matthew", "betty", "anthony", "margaret",
    "mark", "sandra", "donald", "ashley", "steven", "kimberly", "paul",
    "emily", "andrew", "donna", "joshua", "michelle", "kenneth", "carol",
    "kevin", "amanda", "brian", "dorothy", "george", "melissa", "timothy",
    "deborah", "ronald", "stephanie", "edward", "rebecca", "jason", "sharon",
    "jeffrey", "laura", "ryan", "cynthia", "jacob", "kathleen", "gary", "amy"
};

static const char *const LAST_NAMES[64] = {
    "smith", "johnson", "williams", "brown", "jones", "garcia", "miller",
    "davis", "rodriguez", "martinez", "hernandez", "lopez", "gonzalez",
    "wilson", "anderson", "thomas", "taylor", "moore", "jackson", "martin",
    "lee", "perez", "thompson", "white", "harris", "sanchez", "clark",
    "ramirez", "lewis", "robinson", "walker", "young", "allen", "king",
    "wright", "scott", "torres", "nguyen", "hill", "flores", "green",
    "adams", "nelson", "baker", "hall", "rivera", "campbell", "mitchell",
    "carter", "roberts", "gomez", "phillips", "evans", "turner", "diaz",
    "parker", "cruz", "edwards", "collins", "reyes", "stewart", "morris",
    "morales", "murphy"
};

/* The three hashes, all returning the bucket index directly through the
 * bucket-count modulo below. */
static uint32_t hash_first_byte(const char *key)
{
    return (uint32_t)(unsigned char)key[0];
}

static uint32_t hash_sum_bytes(const char *key)
{
    uint32_t sum = 0;
    for (const unsigned char *p = (const unsigned char *)key; *p != '\0'; ++p)
        sum += *p;
    return sum;
}

static uint32_t hash_fnv1a(const char *key)
{
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)key; *p != '\0'; ++p) {
        hash ^= *p;
        hash *= 16777619u;
    }
    return hash;
}

static uint32_t next_random(unsigned long long *state)
{
    unsigned long long x = *state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *state = x;
    return (uint32_t)(x >> 32);
}

/* Key i is unique because (i % 4096, i / 4096) is unique. That uses 13
 * numbers, 4096 name pairs each, for 53,248 distinct keys. */
static void make_present_key(char keys[][MAX_KEY], size_t i)
{
    size_t r = i % 4096;
    size_t number = i / 4096 + 1;
    snprintf(keys[i], MAX_KEY, "%s.%s%zu@example.com",
             FIRST_NAMES[r % 64], LAST_NAMES[r / 64], number);
}

/* Absent keys keep the shape but carry a four-digit number, so they cannot
 * collide with the present set's one and two digit numbers. */
static void make_absent_key(char *key, uint32_t bits)
{
    snprintf(key, MAX_KEY, "%s.%s%u@example.com",
             FIRST_NAMES[bits % 64], LAST_NAMES[(bits >> 6) % 64],
             1000 + (bits >> 12) % 9000);
}

typedef uint32_t (*HashFn)(const char *key);

/* Runs one hash function over the present and absent keys and prints the data
 * row. Chains are singly linked node indices so the walking code is the same
 * as the article's. Returns false on allocation failure. */
static bool run_hash(const char *label, HashFn hash,
                     char present[][MAX_KEY], char absent[][MAX_KEY])
{
    int *heads = malloc(BUCKETS * sizeof *heads);
    int *next = malloc(KEY_COUNT * sizeof *next);
    if (heads == NULL || next == NULL) {
        free(heads);
        free(next);
        return false;
    }
    for (size_t i = 0; i < (size_t)BUCKETS; ++i)
        heads[i] = -1;
    for (size_t i = 0; i < (size_t)KEY_COUNT; ++i) {
        size_t bucket = (size_t)(hash(present[i]) % (uint32_t)BUCKETS);
        next[i] = heads[bucket];
        heads[bucket] = (int)i;
    }

    size_t longest = 0;
    size_t non_empty = 0;
    double comparisons = 0.0;   /* every node is compared once per chain place */
    for (size_t i = 0; i < (size_t)BUCKETS; ++i) {
        size_t length = 0;
        for (int node = heads[i]; node >= 0; node = next[node])
            length++;
        if (length > 0) {
            non_empty++;
            comparisons += (double)length * (double)(length + 1) / 2.0;
        }
        if (length > longest)
            longest = length;
    }
    double average_chain = (double)KEY_COUNT / (double)non_empty;
    double hit = comparisons / (double)KEY_COUNT;

    double miss_sum = 0.0;
    for (size_t i = 0; i < (size_t)MISS_COUNT; ++i) {
        size_t bucket = (size_t)(hash(absent[i]) % (uint32_t)BUCKETS);
        size_t length = 0;
        for (int node = heads[bucket]; node >= 0; node = next[node])
            length++;
        miss_sum += (double)length;
    }
    double miss = miss_sum / (double)MISS_COUNT;

    printf("%-12s  %-9zu  %-9.2f  %-8.2f  %.2f\n",
           label, longest, average_chain, hit, miss);
    free(heads);
    free(next);
    return true;
}

int main(void)
{
    char (*present)[MAX_KEY] = malloc((size_t)KEY_COUNT * MAX_KEY);
    char (*absent)[MAX_KEY] = malloc((size_t)MISS_COUNT * MAX_KEY);
    if (present == NULL || absent == NULL) {
        fputs("out of memory\n", stderr);
        free(present);
        free(absent);
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < (size_t)KEY_COUNT; ++i)
        make_present_key(present, i);
    unsigned long long state = SEED_MISS;
    for (size_t i = 0; i < (size_t)MISS_COUNT; ++i)
        make_absent_key(absent[i], next_random(&state));

    printf("keys %d, buckets %d, load %.2f\n", KEY_COUNT, BUCKETS,
           (double)KEY_COUNT / (double)BUCKETS);
    printf("%-12s  %-9s  %-9s  %-8s  %s\n",
           "hash", "max_chain", "avg_chain", "hit", "miss");

    bool ok = run_hash("first-byte",   hash_first_byte, present, absent) &&
              run_hash("sum-of-bytes", hash_sum_bytes, present, absent) &&
              run_hash("FNV-1a",       hash_fnv1a, present, absent);
    free(present);
    free(absent);
    if (!ok) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
