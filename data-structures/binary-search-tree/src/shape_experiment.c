/* shape_experiment.c - how the insertion order shapes a binary search tree.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic shape_experiment.c
 *        -o shape_experiment
 *
 * Inserts the same 100,000 keys, a fixed shuffled permutation of 0..99,999 and
 * then the keys in ascending order, into two plain binary search trees. For
 * each build order it reports the height in edges, the mean depth in edges,
 * the build time in milliseconds and the average number of key comparisons for
 * 10,000 lookups of keys that are in the tree. Height, mean depth and the free
 * walk are iterative, so the sorted tree's 99,999 levels do not overflow the
 * call stack. Finally it deletes 25,000, 50,000 and 75,000 keys from the random
 * tree in a fixed shuffled order and reports the size and the height at each
 * checkpoint. Every number except the timing column is deterministic.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum {
    KEY_COUNT = 100000,
    LOOKUP_COUNT = 10000,
    DELETE_CHECKPOINTS = 3
};

#define SEED_KEYS   88172645463325252ULL
#define SEED_DELETE 0x9e3779b97f4a7c15ULL
#define SEED_LOOKUP 0x2545f4914f6cdd1dULL

typedef struct Node {
    int          key;
    struct Node *left;
    struct Node *right;
} Node;

/* A growable array of node pointers, used as a level-order queue. */
typedef struct {
    const Node **items;
    size_t       len;
    size_t       cap;
} NodeVec;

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

static bool vec_push(NodeVec *vec, const Node *node)
{
    if (vec->len == vec->cap) {
        size_t cap = vec->cap == 0 ? 256 : vec->cap * 2;
        const Node **items;
        if (cap > SIZE_MAX / sizeof *items)
            return false;
        items = realloc(vec->items, cap * sizeof *items);
        if (items == NULL)
            return false;
        vec->items = items;
        vec->cap = cap;
    }
    vec->items[vec->len++] = node;
    return true;
}

static double now_ms(void)
{
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static void insert_or_die(Node **root, int key)
{
    Node **link = root;
    Node *fresh;
    while (*link != NULL) {
        if (key == (*link)->key)
            return;                     /* the keys in this program are unique */
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    }
    fresh = malloc(sizeof *fresh);
    if (fresh == NULL) {
        fputs("out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    fresh->key = key;
    fresh->left = NULL;
    fresh->right = NULL;
    *link = fresh;
}

static bool tree_erase(Node **root, int key)
{
    Node **link = root;
    Node *node;
    Node **succ_link;
    Node *succ;
    while (*link != NULL && (*link)->key != key)
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    node = *link;
    if (node == NULL)
        return false;
    if (node->left != NULL && node->right != NULL) {
        succ_link = &node->right;
        while ((*succ_link)->left != NULL)
            succ_link = &(*succ_link)->left;
        succ = *succ_link;
        *succ_link = succ->right;
        node->key = succ->key;
        node = succ;
    } else if (node->left != NULL) {
        *link = node->left;
    } else {
        *link = node->right;
    }
    free(node);
    return true;
}

/* Frees every node without recursion and without allocating: rotate the left
 * child up until the current node has no left child, free it, move right. */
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

/* Height in edges and mean node depth in edges, from one level-order walk. */
static bool tree_stats(const Node *root, int *height, double *mean_depth)
{
    NodeVec level = { NULL, 0, 0 };
    NodeVec next = { NULL, 0, 0 };
    unsigned long long total_depth = 0;
    size_t count = 0;
    int depth = -1;
    bool ok = true;

    if (root != NULL)
        ok = vec_push(&level, root);
    while (ok && level.len > 0) {
        size_t i;
        depth++;
        total_depth += (unsigned long long)depth *
                        (unsigned long long)level.len;
        count += level.len;
        next.len = 0;
        for (i = 0; i < level.len; ++i) {
            if (level.items[i]->left != NULL)
                ok = vec_push(&next, level.items[i]->left);
            if (ok && level.items[i]->right != NULL)
                ok = vec_push(&next, level.items[i]->right);
        }
        {
            NodeVec swap = level;
            level = next;
            next = swap;
        }
    }
    free(level.items);
    free(next.items);
    if (!ok)
        return false;
    *height = depth;
    *mean_depth = count == 0 ? 0.0 : (double)total_depth / (double)count;
    return true;
}

/* Key comparisons a successful lookup of key makes in this tree. */
static unsigned long long count_lookup(const Node *node, int key)
{
    unsigned long long comparisons = 0;
    while (node != NULL) {
        comparisons++;
        if (key == node->key)
            return comparisons;
        node = key < node->key ? node->left : node->right;
    }
    return comparisons;
}

static void report(const char *label, int height, double mean_depth,
                   long build_ms, double lookup_comparisons)
{
    printf("%-11s  %-6d  %-10.2f  %-8ld  %.2f\n", label, height, mean_depth,
           build_ms, lookup_comparisons);
}

int main(void)
{
    int *keys = malloc((size_t)KEY_COUNT * sizeof *keys);
    int *delete_order = malloc((size_t)KEY_COUNT * sizeof *delete_order);
    Node *random_tree = NULL;
    Node *sorted_tree = NULL;
    int checkpoint = 0;
    int height = -1;
    double mean_depth = 0.0;
    double lookup_comparisons = 0.0;
    double started = 0.0;
    long build_ms = 0;
    int i;

    if (keys == NULL || delete_order == NULL) {
        fputs("out of memory\n", stderr);
        free(keys);
        free(delete_order);
        return EXIT_FAILURE;
    }

    printf("100,000 keys, height and mean depth in edges\n");
    printf("%-11s  %-6s  %-10s  %-8s  %s\n", "build order", "height",
           "mean_depth", "build_ms", "lookup_comparisons");

    /* Random build order: a fixed shuffle of the whole key range. */
    for (i = 0; i < KEY_COUNT; ++i)
        keys[i] = i;
    rng_seed(SEED_KEYS);
    shuffle(keys, (size_t)KEY_COUNT);
    started = now_ms();
    for (i = 0; i < KEY_COUNT; ++i)
        insert_or_die(&random_tree, keys[i]);
    build_ms = (long)(now_ms() - started + 0.5);
    if (!tree_stats(random_tree, &height, &mean_depth)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    started = 0.0;
    rng_seed(SEED_LOOKUP);
    for (i = 0; i < LOOKUP_COUNT; ++i) {
        int key = (int)(next_rand() % (unsigned long long)KEY_COUNT);
        lookup_comparisons += (double)count_lookup(random_tree, key);
    }
    report("random", height, mean_depth, build_ms,
           lookup_comparisons / (double)LOOKUP_COUNT);

    /* Sorted build order: the same keys, ascending. */
    for (i = 0; i < KEY_COUNT; ++i)
        keys[i] = i;
    started = now_ms();
    for (i = 0; i < KEY_COUNT; ++i)
        insert_or_die(&sorted_tree, keys[i]);
    build_ms = (long)(now_ms() - started + 0.5);
    if (!tree_stats(sorted_tree, &height, &mean_depth)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    started = 0.0;
    rng_seed(SEED_LOOKUP);
    lookup_comparisons = 0.0;
    for (i = 0; i < LOOKUP_COUNT; ++i) {
        int key = (int)(next_rand() % (unsigned long long)KEY_COUNT);
        lookup_comparisons += (double)count_lookup(sorted_tree, key);
    }
    report("sorted", height, mean_depth, build_ms,
           lookup_comparisons / (double)LOOKUP_COUNT);
    tree_free(sorted_tree);

    /* Delete from the random tree in a second fixed shuffled order. */
    for (i = 0; i < KEY_COUNT; ++i)
        delete_order[i] = i;
    rng_seed(SEED_DELETE);
    shuffle(delete_order, (size_t)KEY_COUNT);
    printf("random tree, deleting keys\n");
    {
        size_t deleted = 0;
        size_t target = (size_t)KEY_COUNT / 4;
        for (checkpoint = 0; checkpoint < DELETE_CHECKPOINTS; ++checkpoint) {
            while (deleted < target) {
                if (!tree_erase(&random_tree, delete_order[deleted])) {
                    fputs("a key was missing from the random tree\n", stderr);
                    return EXIT_FAILURE;
                }
                deleted++;
            }
            if (!tree_stats(random_tree, &height, &mean_depth)) {
                fputs("out of memory\n", stderr);
                return EXIT_FAILURE;
            }
            printf("after %zu deletions: size %zu height %d\n", target,
                   (size_t)KEY_COUNT - deleted, height);
            target += (size_t)KEY_COUNT / 4;
        }
    }

    tree_free(random_tree);
    free(keys);
    free(delete_order);
    return EXIT_SUCCESS;
}
