/* lost_realloc.c - the bug: data = realloc(data, huge) overwrites the only
 * pointer to the buffer, so when realloc fails the original block is lost.
 * Build: gcc -std=c11 -g -fsanitize=leak lost_realloc.c -o lost_realloc
 *
 * The array owns a 160-slot buffer, 640 bytes. The next line asks realloc for
 * an impossible size and assigns the result straight back to array.data. When
 * realloc fails it returns NULL and leaves the original block untouched, but
 * that pointer was just overwritten, so nothing in the program refers to the
 * 640-byte block any more. LeakSanitizer reports it as a direct leak when the
 * program exits. The fix is a temporary pointer: if (new_data != NULL)
 * array.data = new_data;
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* The program asks for a size no allocator can satisfy on purpose. Let the
 * sanitizers return NULL for that request instead of stopping the run, because
 * the leak after the failed realloc is what this program demonstrates. The two
 * definitions are inert in a build without sanitizers. */
const char *__asan_default_options(void)
{
    return "allocator_may_return_null=1";
}

const char *__lsan_default_options(void)
{
    return "allocator_may_return_null=1";
}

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

int main(void)
{
    IntArray array;
    size_t index;
    /* volatile keeps the compiler from proving the request impossible at
     * compile time, so the failure happens in realloc at run time, where the
     * lost pointer leaks. */
    volatile size_t huge = (size_t)-1;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("lost_realloc: realloc failure overwrites the only pointer to the buffer");
    array.size = 0;
    array.capacity = 160;
    array.data = malloc(array.capacity * sizeof *array.data);
    if (array.data == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (index = 0; index < array.capacity; ++index) {
        if (!array_push(&array, (int)index)) {
            fputs("push failed\n", stderr);
            return EXIT_FAILURE;
        }
    }
    printf("buffer: %zu slots, %zu bytes\n", array.capacity,
           array.capacity * sizeof *array.data);
    puts("asking realloc for an impossible size and writing the result to array.data");
    array.data = realloc(array.data, huge); /* on failure the old block is lost */
    if (array.data == NULL)
        puts("lost_realloc: realloc failed, the original buffer is leaked");
    return EXIT_SUCCESS;
}
