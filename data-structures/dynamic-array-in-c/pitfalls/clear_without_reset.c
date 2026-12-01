/* clear_without_reset.c - the bug: clear frees the buffer but leaves size and
 * capacity, so the next push writes through the freed pointer.
 * Build: gcc -std=c11 -g -fsanitize=address clear_without_reset.c -o clear_without_reset
 *
 * The array has capacity 4 and holds 10 20 30. clear is supposed to release
 * the buffer and leave the array empty: data NULL, size 0, capacity 0. This
 * version frees the buffer but leaves size 3 and capacity 4, so the push of 40
 * sees size < capacity, skips the grow and writes data[3] in freed memory.
 * AddressSanitizer reports heap-use-after-free on the write.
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

/* The bug: the buffer is freed, but the array still claims the old size and
 * capacity. The data pointer is not reset either. */
static void array_clear_broken(IntArray *array)
{
    free(array->data);
}

int main(void)
{
    IntArray array;
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("clear_without_reset: clear frees the buffer but leaves size and capacity");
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
    array_clear_broken(&array);
    printf("clear freed the buffer and left size %zu, capacity %zu\n",
           array.size, array.capacity);
    puts("push 40 writes data[3] through the freed buffer");
    if (!array_push(&array, 40)) {
        fputs("push failed\n", stderr);
        return EXIT_FAILURE;
    }
    printf("push 40 reported success, size %zu\n", array.size);
    return EXIT_SUCCESS;
}
