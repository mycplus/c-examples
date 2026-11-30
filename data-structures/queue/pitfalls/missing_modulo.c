/* missing_modulo.c - the bug: tail++ with no wrap, so the ninth push into a
 * capacity-8 ring writes one element past the end of the block. Run it under
 * AddressSanitizer to see the out-of-bounds write.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic -g -fsanitize=address
 *        missing_modulo.c -o missing_modulo
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 8 };

typedef struct {
    int   *items;
    size_t tail;
} Ring;

int main(void)
{
    Ring q;
    q.items = malloc(CAPACITY * sizeof *q.items);
    if (q.items == NULL) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    q.tail = 0;

    printf("missing_modulo: pushing %d ints into capacity %d\n",
           CAPACITY + 1, CAPACITY);
    fflush(stdout);
    for (int value = 1; value <= CAPACITY + 1; ++value) {
        q.items[q.tail] = value;           /* tail never wraps: value 9 */
        q.tail++;                          /* writes items[8]            */
    }

    free(q.items);
    return EXIT_SUCCESS;
}
