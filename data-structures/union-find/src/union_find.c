/* union_find.c - a disjoint-set forest over int elements 0..n-1.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic union_find.c -o union_find
 *
 * A UnionFind owns three arrays indexed by element. parent[i] is the next
 * element on the path to the root, and parent[i] == i marks a root. rank[i] is
 * the union-by-rank heuristic: a root's rank is an upper bound on the height of
 * its tree, so the lower-rank root is attached under the higher-rank root and
 * no tree grows taller than floor(log2 n). size[i] counts the elements of the
 * tree rooted at i and is kept for the demo and the diagnostics. count is the
 * number of disjoint sets.
 *
 * find() is iterative and compresses fully: a walk finds the root, then a
 * second pass points every node on that path straight at the root, so the next
 * find is a single hop. No recursion is involved, so no chain length can
 * overflow the call stack.
 *
 * main() prints the demo whose output the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int *parent;   /* parent[i] == i exactly at a root */
    int *rank;     /* union-by-rank bound, meaningful at a root */
    int *size;     /* elements in the tree, meaningful at a root */
    int count;     /* number of disjoint sets */
    int elements;  /* n, the number of allocated elements */
} UnionFind;

/* Allocates n singleton sets: parent[i] = i, rank 0, size 1, count n. Returns
 * false for n < 1 or a failed allocation and leaves a zeroed structure that
 * uf_free accepts. */
bool uf_init(UnionFind *uf, int n)
{
    int index;

    uf->parent = NULL;
    uf->rank = NULL;
    uf->size = NULL;
    uf->count = 0;
    uf->elements = 0;
    if (n < 1)
        return false;
    if ((size_t)n > SIZE_MAX / sizeof *uf->parent)
        return false;
    uf->parent = malloc((size_t)n * sizeof *uf->parent);
    uf->rank = malloc((size_t)n * sizeof *uf->rank);
    uf->size = malloc((size_t)n * sizeof *uf->size);
    if (uf->parent == NULL || uf->rank == NULL || uf->size == NULL) {
        free(uf->parent);
        free(uf->rank);
        free(uf->size);
        uf->parent = NULL;
        uf->rank = NULL;
        uf->size = NULL;
        return false;
    }
    for (index = 0; index < n; ++index) {
        uf->parent[index] = index;
        uf->rank[index] = 0;
        uf->size[index] = 1;
    }
    uf->count = n;
    uf->elements = n;
    return true;
}

/* Releases the arrays and leaves a zeroed structure that can be reused. */
void uf_free(UnionFind *uf)
{
    free(uf->parent);
    free(uf->rank);
    free(uf->size);
    uf->parent = NULL;
    uf->rank = NULL;
    uf->size = NULL;
    uf->count = 0;
    uf->elements = 0;
}

/* Root of x. The first walk finds the root; the second points every node on
 * the path straight at it, which is full path compression. Returns -1 for an
 * index outside 0..n-1 or an uninitialised forest. */
int uf_find(UnionFind *uf, int x)
{
    int root;
    int next;

    if (uf->parent == NULL || x < 0 || x >= uf->elements)
        return -1;
    root = x;
    while (uf->parent[root] != root)
        root = uf->parent[root];
    while (x != root) {
        next = uf->parent[x];
        uf->parent[x] = root;
        x = next;
    }
    return root;
}

/* Merges the sets holding a and b. The lower-rank root goes under the
 * higher-rank root; equal ranks attach the second root under the first and
 * increment the first rank. Returns false when a and b are already connected
 * or either index is out of range. */
bool uf_union(UnionFind *uf, int a, int b)
{
    int root_a = uf_find(uf, a);
    int root_b = uf_find(uf, b);

    if (root_a < 0 || root_b < 0 || root_a == root_b)
        return false;
    if (uf->rank[root_a] < uf->rank[root_b]) {
        uf->parent[root_a] = root_b;
        uf->size[root_b] += uf->size[root_a];
    } else {
        uf->parent[root_b] = root_a;
        uf->size[root_a] += uf->size[root_b];
        if (uf->rank[root_a] == uf->rank[root_b])
            uf->rank[root_a]++;
    }
    uf->count--;
    return true;
}

/* Whether a and b are in the same set; false for out-of-range indexes. */
bool uf_connected(UnionFind *uf, int a, int b)
{
    int root_a = uf_find(uf, a);
    int root_b = uf_find(uf, b);

    return root_a >= 0 && root_a == root_b;
}

/* The number of disjoint sets. */
int uf_component_count(const UnionFind *uf)
{
    return uf->count;
}

/* Rank of the root above x; -1 when x is out of range. A rank only has a
 * meaning on a root, so this follows find first. */
int uf_rank(UnionFind *uf, int x)
{
    int root = uf_find(uf, x);

    return root < 0 ? -1 : uf->rank[root];
}

/* Number of elements in the tree that holds x; -1 when x is out of range. */
int uf_tree_size(UnionFind *uf, int x)
{
    int root = uf_find(uf, x);

    return root < 0 ? -1 : uf->size[root];
}

static const char *demo_bool(bool value)
{
    return value ? "true" : "false";
}

static void demo_fail(const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    exit(EXIT_FAILURE);
}

/* Runs one union, then prints it with the component count it left. The merge
 * happens before the printf so the two values cannot be evaluated out of
 * order. */
static void demo_union(UnionFind *uf, int a, int b)
{
    bool merged = uf_union(uf, a, b);

    printf("union %d,%d -> %s, components %d\n", a, b, demo_bool(merged),
           uf_component_count(uf));
}

int main(void)
{
    UnionFind uf;
    bool a_to_b;
    bool c_to_d;
    int root_0;
    int root_5;

    if (!uf_init(&uf, 6))
        demo_fail("init");
    puts("union-find with 6 elements");

    demo_union(&uf, 0, 1);
    demo_union(&uf, 2, 3);
    demo_union(&uf, 1, 3);
    demo_union(&uf, 0, 3);
    demo_union(&uf, 4, 5);

    a_to_b = uf_connected(&uf, 0, 2);
    c_to_d = uf_connected(&uf, 0, 4);
    printf("connected 0,2 -> %s, connected 0,4 -> %s\n", demo_bool(a_to_b),
           demo_bool(c_to_d));

    demo_union(&uf, 0, 5);

    root_0 = uf_find(&uf, 0);
    root_5 = uf_find(&uf, 5);
    if (root_0 < 0 || root_5 < 0)
        demo_fail("find");
    printf("find 0 -> %d, find 5 -> %d\n", root_0, root_5);
    printf("root 0: rank %d, size %d\n", uf_rank(&uf, 0),
           uf_tree_size(&uf, 0));

    uf_free(&uf);
    return EXIT_SUCCESS;
}
