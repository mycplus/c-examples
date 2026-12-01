/* no_compression.c - the bug: find walks the parent chain and never compresses
 * it, so a deep tree makes every find pay the full depth.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic no_compression.c -o
 *        no_compression
 *
 * 10,000 elements are chained by a union that ignores rank and attaches the
 * first root under the second, which is what union(i, i + 1) does here, so
 * parent[i] = i + 1 and the chain ends at 9,999. find(0) then walks 9,999
 * parent hops without path compression. A find that compresses pays the same
 * 9,999 hops once and rewrites the path, so the next find(0) is one hop.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { ELEMENTS = 10000 };

/* The bug: find walks to the root and stops there; nothing is rewritten. */
static int find_walk(const int *parent, int x, int *hops)
{
    while (parent[x] != x) {
        x = parent[x];
        ++*hops;
    }
    return x;
}

/* The fix: a second pass points every node on the path straight at the root. */
static int find_compress(int *parent, int x, int *hops)
{
    int root = x;
    int next;

    while (parent[root] != root) {
        root = parent[root];
        ++*hops;
    }
    while (x != root) {
        next = parent[x];
        parent[x] = root;
        x = next;
    }
    return root;
}

int main(void)
{
    int *parent;
    int index;
    int root;
    int hops;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("no_compression: union ignores rank and find never compresses, so the "
         "chain stays deep");
    parent = malloc((size_t)ELEMENTS * sizeof *parent);
    if (parent == NULL) {
        fputs("no_compression: out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (index = 0; index < ELEMENTS; ++index)
        parent[index] = index;
    for (index = 0; index + 1 < ELEMENTS; ++index)
        parent[index] = index + 1;
    printf("%d elements chained by union(i, i+1): parent[i] = i + 1 up to the "
           "last\n", ELEMENTS);

    hops = 0;
    root = find_walk(parent, 0, &hops);
    printf("find(0) without compression: %d hops to root %d\n", hops, root);

    hops = 0;
    root = find_compress(parent, 0, &hops);
    printf("the first compressed find(0): %d hops, then the path is flat\n",
           hops);

    hops = 0;
    root = find_compress(parent, 0, &hops);
    printf("the next find(0): %d hop, same root %d\n", hops, root);

    free(parent);
    return EXIT_SUCCESS;
}
