/* dangling_alias.c - the bug: an alias to the old buffer is used after realloc
 * moved the array.
 * Build: gcc -std=c11 -g -fsanitize=address dangling_alias.c -o dangling_alias
 *
 * The array starts with capacity 4 and holds 10 20 30 40. `alias` saved the
 * address of that buffer. Pushing 50 grows the array from 4 to 8 slots, and
 * realloc moves the block, so `alias` still points at the freed 4-slot buffer.
 * The write alias[0] = 99 is a heap-use-after-free that AddressSanitizer
 * reports before the program can finish.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int *data;
    size_t size;
    size_t capacity;
} IntArray;

/* The ordinary push: grow first when the buffer is full. */
static bool array_push(IntArray *array, int value)
{
    if (array->size == array->capacity) {
        size_t new_capacity = array->capacity == 0 ? 8 : array->capacity * 2;
        int *new_data = realloc(array->data, new_capacity * sizeof *new_data);

        if (new_data == NULL)
            return false;
        array->data = new_data;
        array->capacity = new_capacity;
    }
    array->data[array->size] = value;
    array->size++;
    return true;
}

int main(void)
{
    IntArray array;
    int *alias;
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("dangling_alias: an alias to the old buffer is used after the push grows it");
    array.data = malloc(4 * sizeof *array.data);
    if (array.data == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    array.size = 0;
    array.capacity = 4;
    for (index = 0; index < 4; ++index) {
        if (!array_push(&array, (int)(10 * (index + 1)))) {
            fputs("push failed\n", stderr);
            return EXIT_FAILURE;
        }
    }
    alias = array.data;
    printf("capacity %zu: alias saved the address of the 4-slot buffer\n",
           array.capacity);
    if (!array_push(&array, 50)) {
        fputs("push failed\n", stderr);
        return EXIT_FAILURE;
    }
    printf("push 50 grew capacity to %zu: realloc moved the buffer\n",
           array.capacity);
    puts("writing alias[0] = 99 through the stale pointer");
    alias[0] = 99; /* heap-use-after-free: the old buffer is gone */
    printf("alias[0] = %d, size %zu\n", alias[0], array.size);
    free(array.data);
    return EXIT_SUCCESS;
}
