/* bloom_filter.c - a probabilistic Bloom filter over int keys.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic bloom_filter.c -o bloom_filter
 *
 * A Bloom filter answers "is this key probably in the set?" from a bit array
 * and a fixed number of hash functions. False positives are possible: a query
 * can report a key the caller never inserted. False negatives are not possible
 * as long as the same bits are queried with the same indexes that the insert
 * marked.
 *
 * The filter is built with an explicit bit count m and hash count k, kept as
 * size_t. The bits live in a byte array: bit index i is bit (i % 8) of byte
 * (i / 8), counting from the least significant bit of the byte. A byte that
 * holds no used bit stays zero.
 *
 * The k indexes of a key come from double hashing with the splitmix64
 * finalizer:
 *
 *   mix(z): z ^= z >> 30; z *= 0xBF58476D1CE4E5B9; z ^= z >> 27;
 *           z *= 0x94D049BB133111EB; z ^= z >> 31; return z
 *   h1 = mix(key ^ 0x9E3779B97F4A7C15)
 *   h2 = mix(key ^ 0xBF58476D1CE4E5B9) | 1
 *   index(i) = (h1 + i * h2) % m     for i = 0, 1, ..., k - 1
 *
 * The | 1 forces h2 odd, so the stride cannot be a multiple of any even power
 * of two that divides m. The key is widened from int to uint64_t before the
 * xor, and every 64-bit sum wraps, so the indexes are the same on every
 * platform.
 *
 * bf_insert returns true when the key was probably already present: every one
 * of its k bits was set before the insert ran. The bits are then marked (a
 * repeated insert changes nothing) and the insert counter goes up by one.
 * bf_size counts those insert calls, not distinct keys.
 *
 * There is no delete. Clearing a key's bits could clear a bit another key
 * shares and would create false negatives, so deletion is not supported; a
 * whole-filter reset is bf_clear. bf_set_bits returns the number of set bits
 * in the array, which the insert path maintains.
 *
 * The demo main prints the nine-line contract the article checks byte for
 * byte. It prints no false-positive probe, so its output does not depend on
 * the hash values:
 *
 *   bloom filter: 64 bits, 3 hashes
 *   insert 10, 20, 30 -> size 3
 *   contains 10 -> true, contains 20 -> true, contains 30 -> true
 *   insert 40 -> size 4
 *   contains 40 -> true, size 4
 *   bits 64, hashes 3, bits per key 16.00
 *   false negatives: 0 of 4 inserted keys
 *   clear -> size 0, bits set 0
 *   after clear contains 10 -> false
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The Bloom filter: the bit array, the two sizes and the two counters. */
typedef struct {
    unsigned char *bits;    /* (bit_count + 7) / 8 bytes, LSB-first bits */
    size_t         bit_count;  /* m, the number of addressable bits */
    size_t         hash_count; /* k, the number of indexes per key */
    size_t         size;       /* bf_insert calls, the insert counter */
    size_t         set_bits;   /* set bits in bits, kept in step with it */
} BloomFilter;

/* The splitmix64 finalizer, the only mixing function the contract uses. */
static uint64_t bf_mix(uint64_t value)
{
    value ^= value >> 30;
    value *= UINT64_C(0xBF58476D1CE4E5B9);
    value ^= value >> 27;
    value *= UINT64_C(0x94D049BB133111EB);
    value ^= value >> 31;
    return value;
}

/* h1 and h2 for one key. The second hash is forced odd. */
static void bf_hash_pair(int key, uint64_t *h1, uint64_t *h2)
{
    uint64_t widened = (uint64_t)key;

    *h1 = bf_mix(widened ^ UINT64_C(0x9E3779B97F4A7C15));
    *h2 = bf_mix(widened ^ UINT64_C(0xBF58476D1CE4E5B9)) | UINT64_C(1);
}

/* The i-th index of a key: the 64-bit sum wraps before the reduction. The
 * remainder is a size_t, and the caller guarantees bit_count is not zero. */
static size_t bf_index(uint64_t h1, uint64_t h2, size_t i, size_t bit_count)
{
    return (size_t)((h1 + (uint64_t)i * h2) % (uint64_t)bit_count);
}

/* Whether one bit of the array is set: bit i is bit i % 8 of byte i / 8. */
static bool bf_bit_is_set(const BloomFilter *filter, size_t index)
{
    unsigned char mask = (unsigned char)(1u << (index % 8));

    return (filter->bits[index / 8] & mask) != 0u;
}

/* Sets one bit and keeps the set-bit counter in step. */
static void bf_set_bit(BloomFilter *filter, size_t index)
{
    unsigned char *byte = &filter->bits[index / 8];
    unsigned char mask = (unsigned char)(1u << (index % 8));

    if ((*byte & mask) == 0u) {
        *byte |= mask;
        filter->set_bits++;
    }
}

/* Allocates a filter with an explicit bit count and hash count. Both must be
 * positive. On failure the structure is left zeroed and bf_free accepts it. */
bool bf_init(BloomFilter *filter, size_t bits, size_t hashes)
{
    size_t bytes;

    if (filter == NULL)
        return false;
    filter->bits = NULL;
    filter->bit_count = 0;
    filter->hash_count = 0;
    filter->size = 0;
    filter->set_bits = 0;
    if (bits == 0 || hashes == 0)
        return false;
    if (bits > SIZE_MAX - 7)
        return false;
    bytes = (bits + 7) / 8;
    filter->bits = calloc(bytes, sizeof *filter->bits);
    if (filter->bits == NULL)
        return false;
    filter->bit_count = bits;
    filter->hash_count = hashes;
    return true;
}

/* Frees the bit array and leaves a zeroed structure that can be initialized
 * again. Calls on the freed structure fail without touching memory. */
void bf_free(BloomFilter *filter)
{
    if (filter == NULL)
        return;
    free(filter->bits);
    filter->bits = NULL;
    filter->bit_count = 0;
    filter->hash_count = 0;
    filter->size = 0;
    filter->set_bits = 0;
}

/* Inserts a key and returns whether it was probably present before the insert.
 * The check runs over all k bits before any of them is marked, so the answer is
 * the state the query would have seen. The counter goes up by one either way. */
bool bf_insert(BloomFilter *filter, int key)
{
    uint64_t h1;
    uint64_t h2;
    size_t i;
    bool present = true;

    if (filter == NULL || filter->bits == NULL || filter->hash_count == 0)
        return false;
    bf_hash_pair(key, &h1, &h2);
    for (i = 0; i < filter->hash_count; ++i) {
        if (!bf_bit_is_set(filter, bf_index(h1, h2, i, filter->bit_count)))
            present = false;
    }
    for (i = 0; i < filter->hash_count; ++i)
        bf_set_bit(filter, bf_index(h1, h2, i, filter->bit_count));
    filter->size++;
    return present;
}

/* Whether every one of the key's k bits is set. A true answer means the key is
 * probably present; a false answer means it is certainly absent. */
bool bf_contains(const BloomFilter *filter, int key)
{
    uint64_t h1;
    uint64_t h2;
    size_t i;

    if (filter == NULL || filter->bits == NULL || filter->hash_count == 0)
        return false;
    bf_hash_pair(key, &h1, &h2);
    for (i = 0; i < filter->hash_count; ++i) {
        if (!bf_bit_is_set(filter, bf_index(h1, h2, i, filter->bit_count)))
            return false;
    }
    return true;
}

/* Zeroes the whole bit array, the set-bit counter and the insert counter. The
 * bit count and hash count are kept. */
void bf_clear(BloomFilter *filter)
{
    if (filter == NULL)
        return;
    if (filter->bits != NULL)
        memset(filter->bits, 0, (filter->bit_count + 7) / 8);
    filter->size = 0;
    filter->set_bits = 0;
}

/* The bit count m of the filter. */
size_t bf_bits(const BloomFilter *filter)
{
    return filter == NULL ? 0 : filter->bit_count;
}

/* The hash count k of the filter. */
size_t bf_hashes(const BloomFilter *filter)
{
    return filter == NULL ? 0 : filter->hash_count;
}

/* The number of bf_insert calls since the last clear. */
size_t bf_size(const BloomFilter *filter)
{
    return filter == NULL ? 0 : filter->size;
}

/* The number of set bits in the array, the popcount of the byte array. */
size_t bf_set_bits(const BloomFilter *filter)
{
    return filter == NULL ? 0 : filter->set_bits;
}

static const char *demo_bool(bool value)
{
    return value ? "true" : "false";
}

/* The nine-line demo. The insert return values are not printed, so the output
 * is the same whatever the hashes choose. */
int main(void)
{
    BloomFilter filter;
    static const int inserted[] = {10, 20, 30, 40};
    const size_t inserted_count = sizeof inserted / sizeof inserted[0];
    int false_negatives = 0;
    size_t index;

    if (!bf_init(&filter, 64, 3)) {
        fputs("bloom_filter: out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    printf("bloom filter: %zu bits, %zu hashes\n", bf_bits(&filter),
           bf_hashes(&filter));

    bf_insert(&filter, 10);
    bf_insert(&filter, 20);
    bf_insert(&filter, 30);
    printf("insert 10, 20, 30 -> size %zu\n", bf_size(&filter));

    printf("contains 10 -> %s, contains 20 -> %s, contains 30 -> %s\n",
           demo_bool(bf_contains(&filter, 10)),
           demo_bool(bf_contains(&filter, 20)),
           demo_bool(bf_contains(&filter, 30)));

    /* Deletion is not supported: the filter cannot clear one key's bits
     * without clearing a bit another key shares. bf_clear resets everything. */
    bf_insert(&filter, 40);
    printf("insert 40 -> size %zu\n", bf_size(&filter));

    printf("contains 40 -> %s, size %zu\n",
           demo_bool(bf_contains(&filter, 40)), bf_size(&filter));

    printf("bits %zu, hashes %zu, bits per key %.2f\n", bf_bits(&filter),
           bf_hashes(&filter),
           (double)bf_bits(&filter) / (double)bf_size(&filter));

    for (index = 0; index < inserted_count; ++index) {
        if (!bf_contains(&filter, inserted[index]))
            false_negatives++;
    }
    printf("false negatives: %d of %d inserted keys\n", false_negatives,
           (int)inserted_count);

    bf_clear(&filter);
    printf("clear -> size %zu, bits set %zu\n", bf_size(&filter),
           bf_set_bits(&filter));

    printf("after clear contains 10 -> %s\n",
           demo_bool(bf_contains(&filter, 10)));

    bf_free(&filter);
    return EXIT_SUCCESS;
}
