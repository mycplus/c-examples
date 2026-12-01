/* double_free.c - the bug: destroy frees the buffer but leaves the pointer set,
 * so the following clear frees the same pointer again.
 * Build: gcc -std=c11 -g -fsanitize=address double_free.c -o double_free
 *
 * The array has capacity 4 and holds 10 20 30. destroy releases the buffer and
 * is supposed to reset the structure, the way array_free does. This version
 * leaves array.data pointing at the freed block, so clear, which owns the same
 * buffer, calls free on it a second time. AddressSanitizer reports a double-free
 * and names the earlier free that already released the block.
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

/* The bug: the buffer is freed, the data pointer is not reset. */
static void array_destroy_broken(IntArray *array)
{
    free(array->data);
}

/* The ordinary clear: release the buffer and reset the structure. */
static void array_clear(IntArray *array)
{
    free(array->data);
    array->data = NULL;
    array->size = 0;
    array->capacity = 0;
}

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
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("double_free: destroy frees the buffer and clear frees it again");
    array.data = malloc(4 * sizeof *array.data);
    if (array.data == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    array.size = 0;
    array.capacity = 4;
    for (index = 0; index < 3; ++index) {
        if (!array_push(&array, (int)(10 * (index + 1)))) {
            fputs("push failed\n", stderr);
            return EXIT_FAILURE;
        }
    }
    array_destroy_broken(&array);
    puts("destroy freed the 4-slot buffer and left the pointer set");
    puts("clear frees the same pointer again");
    array_clear(&array); /* double-free: the block is already gone */
    printf("clear returned, size %zu, capacity %zu\n", array.size,
           array.capacity);
    return EXIT_SUCCESS;
}
