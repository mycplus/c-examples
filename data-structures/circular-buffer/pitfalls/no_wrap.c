/* no_wrap.c - the bug: the write index advances without masking, so the fifth
 * push leaves the array.
 * Build: gcc -std=c11 -g -fsanitize=address no_wrap.c -o no_wrap
 *
 * A correct ring wraps the index with index & (capacity - 1). This one writes
 * data[head] and increments head with no mask, so after four pushes into a
 * four-slot buffer head is 4 and the next write lands one slot past the end of
 * the allocation. AddressSanitizer stops it with heap-buffer-overflow on the
 * write at the line marked below.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int *data;
    size_t head;
} BrokenRing;

int main(void)
{
    size_t capacity = 4;
    BrokenRing ring;
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("no_wrap: the index advances without masking, so the write leaves the array");
    ring.data = malloc(capacity * sizeof *ring.data);
    ring.head = 0;
    if (ring.data == NULL) {
        fputs("no_wrap: out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (index = 0; index < capacity; ++index) {
        ring.data[ring.head] = (int)(10 * (index + 1));
        ring.head++;
    }
    printf("capacity %zu, after %zu pushes: head %zu, the buffer is full\n",
           capacity, capacity, ring.head);
    puts("push 50 writes data[4] one slot past the end of the 4-slot buffer");
    ring.data[ring.head] = 50;   /* AddressSanitizer reports the write here. */
    printf("push 50 reported success, head %zu\n", ring.head + 1);
    free(ring.data);
    return EXIT_SUCCESS;
}
