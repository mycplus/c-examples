/* wrong_bit_mask.c - the bug: the bit mask is 1ull << index instead of
 * 1ull << (index % 8), so every index of 8 or more shifts out of the byte and
 * stores nothing.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic wrong_bit_mask.c -o
 *        wrong_bit_mask
 *
 * The filter has 64 bits in 8 bytes and 3 hashes. The byte address is right,
 * but the mask is not reduced to the byte: 1ull << 47 is 0x800000000000, whose
 * low byte is zero, so the store leaves the byte unchanged and the query reads
 * zero. Only the indexes 0 to 7 can set a bit at all. The same list is inserted
 * into the correct filter afterwards, which prints the false-negative count a
 * correct mask gets.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    FILTER_BITS = 64,
    FILTER_HASHES = 3,
    FILTER_BYTES = FILTER_BITS / 8,
    INSERTED_KEYS = 20
};

static uint64_t mix(uint64_t value)
{
    value ^= value >> 30;
    value *= UINT64_C(0xBF58476D1CE4E5B9);
    value ^= value >> 27;
    value *= UINT64_C(0x94D049BB133111EB);
    value ^= value >> 31;
    return value;
}

static size_t index_of(int key, size_t i)
{
    uint64_t h1 = mix((uint64_t)key ^ UINT64_C(0x9E3779B97F4A7C15));
    uint64_t h2 = mix((uint64_t)key ^ UINT64_C(0xBF58476D1CE4E5B9)) |
                  UINT64_C(1);

    return (size_t)((h1 + (uint64_t)i * h2) % (uint64_t)FILTER_BITS);
}

/* The bug: the mask is shifted by the whole bit index, not by its position
 * inside the byte. Casting the 64-bit shift result to unsigned char keeps the
 * low byte, which is zero for every index of 8 or more. */
static void buggy_set(unsigned char *bits, size_t index)
{
    bits[index / 8] |= (unsigned char)(UINT64_C(1) << index);
}

static bool buggy_contains(const unsigned char *bits, size_t index)
{
    return (bits[index / 8] & (unsigned char)(UINT64_C(1) << index)) != 0u;
}

static void correct_set(unsigned char *bits, size_t index)
{
    bits[index / 8] |= (unsigned char)(1u << (index % 8));
}

static bool correct_contains(const unsigned char *bits, size_t index)
{
    return (bits[index / 8] & (unsigned char)(1u << (index % 8))) != 0u;
}

static size_t popcount(const unsigned char *bits)
{
    size_t count = 0;
    size_t i;

    for (i = 0; i < (size_t)FILTER_BYTES; ++i) {
        unsigned char byte = bits[i];

        while (byte != 0u) {
            count += (size_t)(byte & 1u);
            byte >>= 1;
        }
    }
    return count;
}

/* Inserts the keys 0..INSERTED_KEYS-1 and counts how many of them the same
 * filter then reports absent. Kept separate for the two masks. */
static int count_false_negatives(unsigned char *bits, bool buggy)
{
    int false_negatives = 0;
    int key;
    size_t i;

    for (key = 0; key < INSERTED_KEYS; ++key) {
        for (i = 0; i < FILTER_HASHES; ++i) {
            if (buggy)
                buggy_set(bits, index_of(key, i));
            else
                correct_set(bits, index_of(key, i));
        }
    }
    for (key = 0; key < INSERTED_KEYS; ++key) {
        bool found = true;

        for (i = 0; i < FILTER_HASHES; ++i) {
            bool bit = buggy ? buggy_contains(bits, index_of(key, i))
                             : correct_contains(bits, index_of(key, i));

            if (!bit)
                found = false;
        }
        if (!found)
            false_negatives++;
    }
    return false_negatives;
}

int main(void)
{
    unsigned char buggy_bits[FILTER_BYTES] = {0};
    unsigned char correct_bits[FILTER_BYTES] = {0};
    int buggy_misses;
    int correct_misses;

    buggy_misses = count_false_negatives(buggy_bits, true);
    correct_misses = count_false_negatives(correct_bits, false);
    puts("wrong_bit_mask: a 64-bit filter, 3 hashes, 20 inserted keys");
    puts("the mask is 1ull << index instead of 1ull << (index % 8), so every "
         "index of 8 or more shifts out of the byte");
    printf("buggy filter: set bits %zu, false negatives %d of %d inserted "
           "keys\n", popcount(buggy_bits), buggy_misses,
           (int)INSERTED_KEYS);
    printf("correct filter: set bits %zu, false negatives %d of %d inserted "
           "keys\n", popcount(correct_bits), correct_misses,
           (int)INSERTED_KEYS);
    return EXIT_SUCCESS;
}
