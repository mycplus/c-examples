/* rotate.c - rotating a circular sentinel list left by one against rotating a
 * contiguous array left by one.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic rotate.c -o rotate
 *
 * The list is the article's circular list with a sentinel from ../src/dlist.c,
 * included here with its demo main renamed. It holds 100,000 values in a ring,
 * so moving the first value to the back is detach the first node and append it
 * again: a constant number of pointer writes and no data movement. The array
 * holds the same 100,000 values in order; moving the first value to the back
 * shifts all 99,999 others with one memmove.
 *
 * Both structures run 10,000 rotate-left-by-one operations, each timed on its
 * own, and the final 100,000-value sequences are reduced to an FNV-1a 64
 * checksum. The two checksums must agree; the table prints both times as
 * fractional milliseconds, because 10,000 rotations of the ring take less
 * than one millisecond and an integer column would round them to zero.
 */
#define main dlist_demo_main
#include "../src/dlist.c"
#undef main

#include <string.h>
#include <time.h>

enum {
    VALUE_COUNT = 100000,
    ROTATION_COUNT = 10000
};

#define FNV_OFFSET 1469598103934665603ULL
#define FNV_PRIME  1099511628211ULL

/* Holds the removed values and the final sequence, so the checksum covers
 * where every value ended up and not just which values exist. */
static unsigned long long checksum_add(unsigned long long sum, int value)
{
    unsigned long long encoded = (unsigned long long)(unsigned int)value;
    int shift;
    for (shift = 0; shift < 32; shift += 8) {
        sum ^= (encoded >> shift) & 0xFFu;
        sum *= FNV_PRIME;
    }
    return sum;
}

static double now_ms(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

/* A fixed permutation of 0..99,999: equal values in both structures, and any
 * dropped, repeated or reordered rotation changes the checksum. */
static int initial_value(size_t index)
{
    return (int)((index * 37u) % (unsigned)VALUE_COUNT);
}

int main(void)
{
    DlList list;
    int *array = malloc((size_t)VALUE_COUNT * sizeof *array);
    int *walk = malloc((size_t)VALUE_COUNT * sizeof *walk);
    unsigned long long list_sum = FNV_OFFSET;
    unsigned long long array_sum = FNV_OFFSET;
    double list_ms;
    double array_ms;
    double started;
    size_t index;
    size_t count;

    if (array == NULL || walk == NULL) {
        free(array);
        free(walk);
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    dlist_init(&list);
    for (index = 0; index < (size_t)VALUE_COUNT; ++index) {
        int value = initial_value(index);
        array[index] = value;
        if (!dlist_push_back(&list, value)) {
            fputs("out of memory\n", stderr);
            dlist_clear(&list);
            free(array);
            free(walk);
            return EXIT_FAILURE;
        }
    }

    started = now_ms();
    for (index = 0; index < (size_t)ROTATION_COUNT; ++index)
        dlist_rotate_left(&list, 1);
    list_ms = now_ms() - started;

    started = now_ms();
    for (index = 0; index < (size_t)ROTATION_COUNT; ++index) {
        int first = array[0];
        memmove(&array[0], &array[1],
                ((size_t)VALUE_COUNT - 1) * sizeof *array);
        array[VALUE_COUNT - 1] = first;
    }
    array_ms = now_ms() - started;

    count = dlist_forward(&list, walk, (size_t)VALUE_COUNT);
    if (count != (size_t)VALUE_COUNT) {
        fputs("the list lost values during rotation\n", stderr);
        dlist_clear(&list);
        free(array);
        free(walk);
        return EXIT_FAILURE;
    }
    for (index = 0; index < count; ++index) {
        list_sum = checksum_add(list_sum, walk[index]);
        array_sum = checksum_add(array_sum, array[index]);
    }
    dlist_clear(&list);
    free(walk);
    free(array);

    if (list_sum != array_sum) {
        fputs("the list and the array ended on different sequences\n", stderr);
        return EXIT_FAILURE;
    }

    printf("100,000 values, 10,000 left rotations\n");
    printf("%-19s%-11s%s\n", "structure", "rotate_ms", "checksum");
    printf("%-19s%-11.2f%llu\n", "circular sentinel", list_ms, list_sum);
    printf("%-19s%-11.2f%llu\n", "contiguous array", array_ms, array_sum);
    return EXIT_SUCCESS;
}
