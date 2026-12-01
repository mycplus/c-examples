/* push_without_grow.c - the bug: push writes at data[size] without growing when
 * the buffer is full.
 * Build: gcc -std=c11 -g -fsanitize=address push_without_grow.c -o push_without_grow
 *
 * The array has capacity 8 and holds eight values. A correct push would grow
 * the buffer to 16 slots before storing the ninth value. This push skips that
 * step and writes data[8], one slot past the end of the 32-byte allocation.
 * AddressSanitizer reports heap-buffer-overflow on the write.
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

/* The bug: no grow when size == capacity. */
static bool array_push_broken(IntArray *array, int value)
{
    array->data[array->size] = value;
    array->size++;
    return true;
}

int main(void)
{
    IntArray array;
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("push_without_grow: push writes data[size] when the buffer is full");
    array.size = 0;
    array.capacity = 8;
    array.data = malloc(array.capacity * sizeof *array.data);
    if (array.data == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (index = 0; index < array.capacity; ++index)
        (void)array_push_broken(&array, (int)(10 * (index + 1)));
    printf("size %zu, capacity %zu: the buffer has no spare slot\n", array.size,
           array.capacity);
    puts("push 90 writes data[8] one slot past the end of the 8-slot buffer");
    (void)array_push_broken(&array, 90);
    printf("push 90 reported success, size %zu\n", array.size);
    free(array.data);
    return EXIT_SUCCESS;
}
