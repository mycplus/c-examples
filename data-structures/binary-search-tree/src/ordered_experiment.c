/* ordered_experiment.c - the measured comparison cost of the ordered
 * operations.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic ordered_experiment.c
 *        -o ordered_experiment
 *
 * Builds one 100,000-key random tree (a fixed shuffled permutation of
 * 0..99,999) and then runs 100,000 deterministic queries for each operation,
 * reporting the average number of key comparisons. The queries are keys stored
 * in the tree, so contains, floor, ceiling and rank always have an answer and
 * successor and predecessor have one except at the two ends. select uses a
 * deterministic rank k in 0 to size - 1 and compares no keys at all: it
 * follows the subtree sizes. min and max compare no keys either; they only
 * follow child pointers. The zeros in those three rows are the measurement,
 * not a shortcut. The output is deterministic.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    KEY_COUNT = 100000,
    QUERY_COUNT = 100000
};

#define SEED_KEYS    88172645463325252ULL
#define SEED_QUERIES 0x9e3779b97f4a7c15ULL
#define SEED_SELECT  0x2545f4914f6cdd1dULL

typedef struct Node {
    int          key;
    struct Node *left;
    struct Node *right;
    size_t       size;      /* keys in this subtree, this one too */
} Node;

/* Keeps the min, max and select results alive so their loops are not removed:
 * those three operations compare no keys, so nothing else would observe them. */
static volatile unsigned long long result_sink = 0;

static unsigned long long rng_state = SEED_KEYS;

static void rng_seed(unsigned long long seed)
{
    rng_state = seed;
}

static unsigned long long next_rand(void)
{
    unsigned long long x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return x;
}

static void shuffle(int *items, size_t count)
{
    size_t i;
    for (i = count; i > 1; --i) {
        size_t j = (size_t)(next_rand() % i);
        int swap = items[i - 1];
        items[i - 1] = items[j];
        items[j] = swap;
    }
}

static size_t node_size(const Node *node)
{
    return node == NULL ? 0 : node->size;
}

static void insert_or_die(Node **root, int key)
{
    Node *fresh = malloc(sizeof *fresh);
    Node **link = root;
    Node *node;
    if (fresh == NULL) {
        fputs("out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    while (*link != NULL) {
        if (key == (*link)->key) {      /* the keys in this program are unique */
            free(fresh);
            return;
        }
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    }
    fresh->key = key;
    fresh->left = NULL;
    fresh->right = NULL;
    fresh->size = 1;
    *link = fresh;
    for (node = *root; node != fresh; ) {
        node->size++;
        node = key < node->key ? node->left : node->right;
    }
}

/* Frees every node without recursion and without allocating. */
static void tree_free(Node *node)
{
    while (node != NULL) {
        if (node->left != NULL) {
            Node *left = node->left;
            node->left = left->right;
            left->right = node;
            node = left;
        } else {
            Node *right = node->right;
            free(node);
            node = right;
        }
    }
}

/* One comparison counter per visited node, the same rule for every lookup. */
static bool tree_contains(const Node *node, int key,
                          unsigned long long *comparisons)
{
    while (node != NULL) {
        (*comparisons)++;
        if (key == node->key)
            return true;
        node = key < node->key ? node->left : node->right;
    }
    return false;
}

/* min and max compare no keys: they follow the left or right spine. */
static bool tree_min(const Node *node, int *out)
{
    if (node == NULL)
        return false;
    while (node->left != NULL)
        node = node->left;
    *out = node->key;
    return true;
}

static bool tree_max(const Node *node, int *out)
{
    if (node == NULL)
        return false;
    while (node->right != NULL)
        node = node->right;
    *out = node->key;
    return true;
}

static bool tree_successor(const Node *node, int key, int *out,
                           unsigned long long *comparisons)
{
    const Node *best = NULL;
    while (node != NULL) {
        (*comparisons)++;
        if (key < node->key) {
            best = node;
            node = node->left;
        } else {
            node = node->right;
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

static bool tree_predecessor(const Node *node, int key, int *out,
                             unsigned long long *comparisons)
{
    const Node *best = NULL;
    while (node != NULL) {
        (*comparisons)++;
        if (key > node->key) {
            best = node;
            node = node->right;
        } else {
            node = node->left;
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

static bool tree_floor(const Node *node, int key, int *out,
                       unsigned long long *comparisons)
{
    const Node *best = NULL;
    while (node != NULL) {
        (*comparisons)++;
        if (key < node->key) {
            node = node->left;
        } else {
            best = node;
            node = node->right;
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

static bool tree_ceiling(const Node *node, int key, int *out,
                         unsigned long long *comparisons)
{
    const Node *best = NULL;
    while (node != NULL) {
        (*comparisons)++;
        if (key > node->key) {
            node = node->right;
        } else {
            best = node;
            node = node->left;
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

static size_t tree_rank(const Node *node, int key,
                        unsigned long long *comparisons)
{
    size_t rank = 0;
    while (node != NULL) {
        (*comparisons)++;
        if (key <= node->key) {
            node = node->left;
        } else {
            rank += node_size(node->left) + 1;
            node = node->right;
        }
    }
    return rank;
}

/* select compares no keys: it follows the subtree sizes. */
static bool tree_select(const Node *node, size_t k, int *out)
{
    if (k >= node_size(node))
        return false;
    while (node != NULL) {
        size_t left = node_size(node->left);
        if (k < left) {
            node = node->left;
        } else if (k == left) {
            *out = node->key;
            return true;
        } else {
            k -= left + 1;
            node = node->right;
        }
    }
    return false;
}

static void report(const char *operation, size_t queries,
                   unsigned long long comparisons)
{
    printf("%-12s  %-7zu  %.2f\n", operation, queries,
           (double)comparisons / (double)queries);
}

int main(void)
{
    int *keys = malloc((size_t)KEY_COUNT * sizeof *keys);
    int *queries = malloc((size_t)QUERY_COUNT * sizeof *queries);
    Node *root = NULL;
    unsigned long long comparisons = 0;
    int i;

    if (keys == NULL || queries == NULL) {
        fputs("out of memory\n", stderr);
        free(keys);
        free(queries);
        return EXIT_FAILURE;
    }

    for (i = 0; i < KEY_COUNT; ++i)
        keys[i] = i;
    rng_seed(SEED_KEYS);
    shuffle(keys, (size_t)KEY_COUNT);
    for (i = 0; i < KEY_COUNT; ++i)
        insert_or_die(&root, keys[i]);

    rng_seed(SEED_QUERIES);
    for (i = 0; i < QUERY_COUNT; ++i)
        queries[i] = (int)(next_rand() % (unsigned long long)KEY_COUNT);

    printf("100,000-key random tree\n");
    printf("%-12s  %-7s  %s\n", "operation", "queries", "avg_comparisons");

    comparisons = 0;
    for (i = 0; i < QUERY_COUNT; ++i) {
        if (!tree_contains(root, queries[i], &comparisons)) {
            fputs("a query key is missing from the tree\n", stderr);
            return EXIT_FAILURE;
        }
    }
    report("contains", (size_t)QUERY_COUNT, comparisons);

    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        if (!tree_min(root, &value)) {
            fputs("min on an empty tree\n", stderr);
            return EXIT_FAILURE;
        }
        result_sink += (unsigned long long)(unsigned)value;
    }
    report("min", (size_t)QUERY_COUNT, 0);

    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        if (!tree_max(root, &value)) {
            fputs("max on an empty tree\n", stderr);
            return EXIT_FAILURE;
        }
        result_sink += (unsigned long long)(unsigned)value;
    }
    report("max", (size_t)QUERY_COUNT, 0);

    comparisons = 0;
    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        if (tree_successor(root, queries[i], &value, &comparisons))
            result_sink += (unsigned long long)(unsigned)value;
    }
    report("successor", (size_t)QUERY_COUNT, comparisons);

    comparisons = 0;
    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        if (tree_predecessor(root, queries[i], &value, &comparisons))
            result_sink += (unsigned long long)(unsigned)value;
    }
    report("predecessor", (size_t)QUERY_COUNT, comparisons);

    comparisons = 0;
    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        tree_floor(root, queries[i], &value, &comparisons);
    }
    report("floor", (size_t)QUERY_COUNT, comparisons);

    comparisons = 0;
    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        tree_ceiling(root, queries[i], &value, &comparisons);
    }
    report("ceiling", (size_t)QUERY_COUNT, comparisons);

    comparisons = 0;
    for (i = 0; i < QUERY_COUNT; ++i)
        (void)tree_rank(root, queries[i], &comparisons);
    report("rank", (size_t)QUERY_COUNT, comparisons);

    rng_seed(SEED_SELECT);
    for (i = 0; i < QUERY_COUNT; ++i) {
        int value = 0;
        size_t k = (size_t)(next_rand() % (unsigned long long)KEY_COUNT);
        if (!tree_select(root, k, &value)) {
            fputs("select out of range\n", stderr);
            return EXIT_FAILURE;
        }
        result_sink += (unsigned long long)(unsigned)value;
    }
    report("select", (size_t)QUERY_COUNT, 0);

    tree_free(root);
    free(keys);
    free(queries);
    return EXIT_SUCCESS;
}
