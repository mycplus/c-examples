/* zero_capacity.c - the bug: capacity 0 makes capacity - 1 a huge mask.
 * Build: gcc -std=c11 -g -fsanitize=address zero_capacity.c -o zero_capacity
 *
 * The mask index & (capacity - 1) needs a nonzero capacity. With capacity 0
 * the mask is SIZE_MAX and the ring allocates zero ints, so the first push
 * writes data[0 & SIZE_MAX], which is data[0], outside the empty allocation.
 * AddressSanitizer stops it with heap-buffer-overflow on the write at the line
 * marked below. A correct init rejects capacity 0 before anything is pushed.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    size_t capacity = 0;
    size_t mask;
    size_t head = 0;
    int *data;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("zero_capacity: capacity 0 makes capacity - 1 a huge mask");
    mask = capacity - 1;
    data = malloc(capacity * sizeof *data);
    if (data == NULL) {
        fputs("zero_capacity: malloc(0) returned NULL\n", stderr);
        return EXIT_FAILURE;
    }
    printf("capacity %zu, mask %zu\n", capacity, mask);
    puts("push 10 writes data[0 & mask], data[0], outside the zero-slot buffer");
    data[head & mask] = 10;   /* AddressSanitizer reports the write here. */
    printf("push 10 reported success, size 1 of capacity %zu\n", capacity);
    free(data);
    return EXIT_SUCCESS;
}
