/* depth_experiment.c - the article's four-policy depth experiment.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic depth_experiment.c -o
 * depth_experiment
 *
 * 10,000 elements, then 9,999 chain unions union(i, i + 1). Each policy runs
 * over its own parent and rank arrays and measures the final find of every
 * element in ascending order: total parent hops over all 10,000 finds, the
 * largest single depth, and the average depth.
 *
 * The four policies:
 *   neither           find never compresses, union ignores rank
 *   compression only  find compresses, union ignores rank
 *   rank only         union by rank, find never compresses
 *   both              union by rank and find compresses
 *
 * A union that ignores rank attaches the first root under the second root,
 * which is the convention the chain unions use; union by rank is the same
 * convention as uf_union. All output is plain digits and deterministic.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { ELEMENTS = 10000 };

typedef struct {
    int *parent;
    int *rank;
} Forest;

typedef struct {
    const char *name;
    bool compress;
    bool rank;
} Policy;

static const Policy POLICIES[] = {
    {"neither", false, false},
    {"compression only", true, false},
    {"rank only", false, true},
    {"both", true, true}
};

/* n singleton trees: parent[i] = i and rank 0. Returns false when out of
 * memory and leaves zeroed pointers. */
static bool forest_init(Forest *forest, int n)
{
    int index;

    forest->parent = malloc((size_t)n * sizeof *forest->parent);
    forest->rank = malloc((size_t)n * sizeof *forest->rank);
    if (forest->parent == NULL || forest->rank == NULL) {
        free(forest->parent);
        free(forest->rank);
        forest->parent = NULL;
        forest->rank = NULL;
        return false;
    }
    for (index = 0; index < n; ++index) {
        forest->parent[index] = index;
        forest->rank[index] = 0;
    }
    return true;
}

static void forest_free(Forest *forest)
{
    free(forest->parent);
    free(forest->rank);
    forest->parent = NULL;
    forest->rank = NULL;
}

/* The find without compression: counts the parent hops to the root. */
static int find_walk(const Forest *forest, int x, int *hops)
{
    while (forest->parent[x] != x) {
        x = forest->parent[x];
        ++*hops;
    }
    return x;
}

/* The find with full iterative path compression: the walk counts the hops,
 * the second pass points every node on the path straight at the root. */
static int find_compress(Forest *forest, int x, int *hops)
{
    int root = x;
    int next;

    while (forest->parent[root] != root) {
        root = forest->parent[root];
        ++*hops;
    }
    while (x != root) {
        next = forest->parent[x];
        forest->parent[x] = root;
        x = next;
    }
    return root;
}

static int policy_find(Forest *forest, int x, int *hops, bool compress)
{
    if (compress)
        return find_compress(forest, x, hops);
    return find_walk(forest, x, hops);
}

/* A union that ignores rank: the first root goes under the second root, so
 * chain unions leave parent[i] = i + 1. */
static void union_no_rank(Forest *forest, int a, int b, bool compress)
{
    int hops = 0;
    int root_a = policy_find(forest, a, &hops, compress);
    int root_b = policy_find(forest, b, &hops, compress);

    if (root_a != root_b)
        forest->parent[root_a] = root_b;
}

/* The uf_union convention: the lower-rank root goes under the higher-rank
 * root; equal ranks attach the second root under the first and increment the
 * first rank. */
static void union_by_rank(Forest *forest, int a, int b, bool compress)
{
    int hops = 0;
    int root_a = policy_find(forest, a, &hops, compress);
    int root_b = policy_find(forest, b, &hops, compress);

    if (root_a == root_b)
        return;
    if (forest->rank[root_a] < forest->rank[root_b]) {
        forest->parent[root_a] = root_b;
    } else {
        forest->parent[root_b] = root_a;
        if (forest->rank[root_a] == forest->rank[root_b])
            forest->rank[root_a]++;
    }
}

/* Builds the chain under one policy, measures the final find of every element,
 * and prints one table row. Returns false when out of memory. */
static bool run_policy(const Policy *policy)
{
    Forest forest;
    int index;
    int total_hops = 0;
    int max_depth = 0;
    double average;

    if (!forest_init(&forest, ELEMENTS))
        return false;
    for (index = 0; index + 1 < ELEMENTS; ++index) {
        if (policy->rank)
            union_by_rank(&forest, index, index + 1, policy->compress);
        else
            union_no_rank(&forest, index, index + 1, policy->compress);
    }
    for (index = 0; index < ELEMENTS; ++index) {
        int hops = 0;

        policy_find(&forest, index, &hops, policy->compress);
        total_hops += hops;
        if (hops > max_depth)
            max_depth = hops;
    }
    forest_free(&forest);
    average = (double)total_hops / (double)ELEMENTS;
    printf("%-18s%10d  %9d  %9.2f\n", policy->name, total_hops, max_depth,
           average);
    return true;
}

int main(void)
{
    size_t index;

    puts("10,000 elements, chain unions i with i+1");
    printf("%-18s%10s  %9s  %9s\n", "policy", "total_hops", "max_depth",
           "avg_depth");
    for (index = 0; index < sizeof POLICIES / sizeof POLICIES[0]; ++index) {
        if (!run_policy(&POLICIES[index])) {
            fputs("depth_experiment: out of memory\n", stderr);
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
