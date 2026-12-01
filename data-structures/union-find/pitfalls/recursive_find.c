/* recursive_find.c - the bug: find() calls itself once per parent hop, so a
 * deep chain exhausts the call stack.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic -g -fsanitize=address
 *        recursive_find.c -o recursive_find
 *
 * Two million elements are linked into the chain 0 -> 1 -> ... -> 1999999, and
 * find(0) recurses 1,999,999 times to reach the root. AddressSanitizer reports
 * stack-overflow with find_recursive repeated in hundreds of frames; a build
 * without the sanitizer dies with a segmentation fault instead. The article's
 * fix is the iterative find with full path compression that src/union_find.c
 * uses.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { ELEMENTS = 2000000 };

/* The bug: one stack frame for every parent hop. */
static int find_recursive(const int *parent, int x)
{
    int root;

    if (parent[x] == x)
        return x;
    root = find_recursive(parent, parent[x]);   /* AddressSanitizer stops here. */
    return root;
}

int main(void)
{
    int *parent;
    int index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("recursive_find: one stack frame per parent hop overflows on a "
         "2,000,000-node chain");
    parent = malloc((size_t)ELEMENTS * sizeof *parent);
    if (parent == NULL) {
        fputs("recursive_find: out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (index = 0; index < ELEMENTS; ++index)
        parent[index] = index;
    for (index = 0; index + 1 < ELEMENTS; ++index)
        parent[index] = index + 1;   /* the chain 0 -> 1 -> ... -> 1999999 */
    puts("chain built: find(0) has 1999999 parent hops before it recurses to "
         "the root");
    printf("find(0) -> %d\n", find_recursive(parent, 0));
    free(parent);
    return EXIT_SUCCESS;
}
