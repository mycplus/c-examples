/* darray.c - a growable array of int values that doubles its buffer.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic darray.c -o darray
 *
 * An IntArray owns one heap buffer of capacity ints and keeps the number of
 * values in use in size. A push that finds size == capacity grows the buffer
 * first: a capacity of 0 starts at 8, otherwise the capacity doubles, guarded
 * against integer overflow. The new buffer comes from realloc through a
 * temporary pointer, so a failed allocation returns false and leaves the array
 * exactly as it was.
 *
 * get and set are bounds checked and return false out of range. reserve only
 * grows: a request at or below the current capacity changes nothing, because
 * the only operation that gives slots back is shrink_to_fit. clear keeps the
 * buffer for reuse.
 *
 * main() prints the demo whose output the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { ARRAY_MIN_CAPACITY = 8 };

typedef struct {
    int *data;
    size_t size;
    size_t capacity;
} IntArray;

/* Allocates a buffer of initial_capacity ints and sets size to 0. A request of
 * 0 allocates nothing and is valid: the first push then starts at
 * ARRAY_MIN_CAPACITY. Returns false on failure, leaving the array zeroed. */
bool array_init(IntArray *array, size_t initial_capacity)
{
    array->data = NULL;
    array->size = 0;
    array->capacity = 0;
    if (initial_capacity == 0)
        return true;
    if (initial_capacity > SIZE_MAX / sizeof *array->data)
        return false;
    array->data = malloc(initial_capacity * sizeof *array->data);
    if (array->data == NULL)
        return false;
    array->capacity = initial_capacity;
    return true;
}

/* Releases the buffer and leaves a zeroed structure that can be reused. */
void array_free(IntArray *array)
{
    free(array->data);
    array->data = NULL;
    array->size = 0;
    array->capacity = 0;
}

/* Grows the buffer: 0 becomes ARRAY_MIN_CAPACITY, anything else doubles. The
 * new block goes through a temporary pointer, so a failed realloc leaves the
 * old buffer and the array fields untouched. */
static bool array_grow(IntArray *array)
{
    size_t new_capacity;
    int *new_data;

    if (array->capacity == 0) {
        new_capacity = (size_t)ARRAY_MIN_CAPACITY;
    } else {
        if (array->capacity > SIZE_MAX / 2)
            return false;
        new_capacity = array->capacity * 2;
    }
    if (new_capacity > SIZE_MAX / sizeof *new_data)
        return false;
    new_data = realloc(array->data, new_capacity * sizeof *new_data);
    if (new_data == NULL)
        return false;
    array->data = new_data;
    array->capacity = new_capacity;
    return true;
}

/* Appends value, growing first when the buffer is full. Returns false on
 * allocation failure, and then the array is unchanged. */
bool array_push(IntArray *array, int value)
{
    if (array->size == array->capacity && !array_grow(array))
        return false;
    array->data[array->size] = value;
    array->size++;
    return true;
}

/* Removes the last value into *value. Returns false when the array is empty and
 * writes nothing then. */
bool array_pop(IntArray *array, int *value)
{
    if (array->size == 0)
        return false;
    array->size--;
    *value = array->data[array->size];
    return true;
}

/* Bounds-checked read: false when index >= size. */
bool array_get(const IntArray *array, size_t index, int *value)
{
    if (index >= array->size)
        return false;
    *value = array->data[index];
    return true;
}

/* Bounds-checked write: false when index >= size. */
bool array_set(IntArray *array, size_t index, int value)
{
    if (index >= array->size)
        return false;
    array->data[index] = value;
    return true;
}

/* Grows the buffer to at least new_capacity, copying the values. A request the
 * current capacity already covers changes nothing: reserve never shrinks.
 * Returns false on allocation failure, and then the array is unchanged. */
bool array_reserve(IntArray *array, size_t new_capacity)
{
    int *new_data;

    if (new_capacity <= array->capacity)
        return true;
    if (new_capacity > SIZE_MAX / sizeof *new_data)
        return false;
    new_data = realloc(array->data, new_capacity * sizeof *new_data);
    if (new_data == NULL)
        return false;
    array->data = new_data;
    array->capacity = new_capacity;
    return true;
}

/* Reallocates to exactly size slots. An empty array frees the buffer and resets
 * the capacity to 0. Returns false on allocation failure, and then the array is
 * unchanged. */
bool array_shrink_to_fit(IntArray *array)
{
    int *new_data;

    if (array->size == 0) {
        free(array->data);
        array->data = NULL;
        array->capacity = 0;
        return true;
    }
    if (array->capacity == array->size)
        return true;
    new_data = realloc(array->data, array->size * sizeof *new_data);
    if (new_data == NULL)
        return false;
    array->data = new_data;
    array->capacity = array->size;
    return true;
}

/* Sets size to 0 and keeps the buffer and the capacity. */
void array_clear(IntArray *array)
{
    array->size = 0;
}

size_t array_size(const IntArray *array)
{
    return array->size;
}

size_t array_capacity(const IntArray *array)
{
    return array->capacity;
}

enum { DEMO_PRINT_CAPACITY = 8 };

static void print_values(const IntArray *array)
{
    size_t index;
    for (index = 0; index < array->size && index < (size_t)DEMO_PRINT_CAPACITY;
         ++index) {
        printf(" %d", array->data[index]);
    }
}

static void demo_fail(const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    exit(EXIT_FAILURE);
}

int main(void)
{
    IntArray array;
    int first = 0;
    int out_of_range = 0;
    int value = 0;

    if (!array_init(&array, 2))
        demo_fail("init");
    puts("dynamic int array, initial capacity 2");

    if (!array_push(&array, 10) || !array_push(&array, 20))
        demo_fail("push 10, 20");
    printf("push 10, 20 -> size %zu, capacity %zu\n", array_size(&array),
           array_capacity(&array));

    if (!array_push(&array, 30))
        demo_fail("push 30");
    printf("push 30 -> size %zu, capacity %zu\n", array_size(&array),
           array_capacity(&array));

    fputs("values:", stdout);
    print_values(&array);
    putchar('\n');

    if (!array_get(&array, 1, &first) || array_get(&array, 3, &out_of_range))
        demo_fail("get");
    printf("get 1 -> %d, get 3 -> out of range\n", first);

    if (!array_set(&array, 1, 25))
        demo_fail("set 1");
    fputs("set 1 to 25 -> values:", stdout);
    print_values(&array);
    putchar('\n');

    if (!array_pop(&array, &value))
        demo_fail("pop");
    printf("pop -> %d, size %zu, capacity %zu\n", value, array_size(&array),
           array_capacity(&array));

    if (!array_reserve(&array, 10))
        demo_fail("reserve 10");
    printf("reserve 10 -> size %zu, capacity %zu\n", array_size(&array),
           array_capacity(&array));

    if (!array_shrink_to_fit(&array))
        demo_fail("shrink_to_fit");
    printf("shrink_to_fit -> size %zu, capacity %zu\n", array_size(&array),
           array_capacity(&array));

    array_clear(&array);
    printf("clear -> size %zu, capacity %zu\n", array_size(&array),
           array_capacity(&array));

    array_free(&array);
    return EXIT_SUCCESS;
}
