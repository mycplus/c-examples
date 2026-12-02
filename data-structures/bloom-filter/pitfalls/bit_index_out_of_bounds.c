/* bit_index_out_of_bounds.c - the bug: one index of the double-hash sequence
 * skips the final modulo, so the filter writes a byte past its bit array.
 * Build: gcc -std=c11 -g -fsanitize=address -Wall -Wextra -pedantic
 *        bit_index_out_of_bounds.c -o bit_index_out_of_bounds
 *
 * A 64-bit filter is an eight-byte array. The two hashes are reduced into the
 * bit range first, so for the indexes that keep the reduction the sequence is
 * the same (h1 + i * h2) % 64 the contract describes. The insert loop keeps
 * that modulo for every index but the last one, where the modulo is dropped:
 * with pre-reduced hashes the last index can reach 3 * 64 - 1 = 191, byte 23,
 * and for the key this program inserts it is 125, byte 15 of the eight-byte
 * array. Marking the bit reads the byte, OR-s the mask and stores it back, so
 * the first access past the array is the read of that byte: the write that
 * would follow it has the same index. AddressSanitizer stops at the read and
 * reports a heap-buffer-overflow. A query that made the same mistake would
 * read the byte as well.
 *
 * The program prints what it is about to do before the buggy insert runs, so
 * the capture shows the reasoning before the report. The allocation size goes
 * through a volatile read, so an optimizing compiler cannot prove the
 * deliberate overflow from the constant sizes and reject the program under
 * -Werror; AddressSanitizer still reports it at run time.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    FILTER_BITS = 64,
    FILTER_HASHES = 3,
    FILTER_BYTES = FILTER_BITS / 8,
    DEMO_KEY = 0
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

/* The two hashes of the contract, reduced into the bit range first. */
static void hashes_of(int key, size_t *h1, size_t *h2)
{
    uint64_t first = mix((uint64_t)key ^ UINT64_C(0x9E3779B97F4A7C15));
    uint64_t second = mix((uint64_t)key ^ UINT64_C(0xBF58476D1CE4E5B9)) |
                      UINT64_C(1);

    *h1 = (size_t)(first % (uint64_t)FILTER_BITS);
    *h2 = (size_t)(second % (uint64_t)FILTER_BITS);
}

/* The bug: the last index of the sequence is not reduced modulo FILTER_BITS,
 * so the bit it names is outside the eight-byte array. */
static void buggy_insert(unsigned char *bits, int key)
{
    size_t h1;
    size_t h2;
    size_t i;

    hashes_of(key, &h1, &h2);
    for (i = 0; i < FILTER_HASHES; ++i) {
        size_t index = h1 + i * h2;

        if (i + 1 < FILTER_HASHES)
            index %= FILTER_BITS;
        bits[index / 8] |= (unsigned char)(1u << (index % 8));
    }
}

/* One zeroed bit array of the requested byte count. */
static unsigned char *bits_new(size_t bytes)
{
    return calloc(bytes, sizeof(unsigned char));
}

int main(void)
{
    volatile size_t allocated_bytes = FILTER_BYTES;
    unsigned char *bits = bits_new(allocated_bytes);
    size_t h1;
    size_t h2;
    size_t last_index;
    size_t last_byte;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (bits == NULL) {
        fputs("bit_index_out_of_bounds: out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    puts("bit_index_out_of_bounds: a 64-bit filter allocates 8 bytes");
    hashes_of(DEMO_KEY, &h1, &h2);
    last_index = h1 + (FILTER_HASHES - 1) * h2;
    last_byte = last_index / 8;
    printf("key %d: the last index skips the modulo and is %zu\n", DEMO_KEY,
           last_index);
    printf("bit %zu lives at byte %zu of the %d-byte array\n", last_index,
           last_byte, FILTER_BYTES);
    puts("the insert reads and marks that byte next");
    buggy_insert(bits, DEMO_KEY);
    puts("the write past the array did not fail loudly");
    free(bits);
    return EXIT_SUCCESS;
}
