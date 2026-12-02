/* lookup_experiment.c - the article's successful-lookup comparison experiment.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic lookup_experiment.c -o
 *        lookup_experiment
 *
 * For N in 1,000, 10,000 and 100,000 the program builds a skip list from the
 * ascending keys 0..N-1 with the seeded generator of the shared contract,
 * searches every key and counts comparisons, then builds an insert-only AVL
 * tree from the same ascending keys, searches every key and counts comparisons.
 * One table row reports the average comparisons per successful lookup with
 * three decimals, the skip list's current level and the AVL tree's height in
 * edges. A fresh skip list and a fresh AVL tree are built for every row and the
 * generator restarts from the seed, so every platform prints the same table.
 *
 * The comparison definitions are shared with the C++ companion: a skip list
 * lookup counts one comparison for every non-NULL forward pointer the descent
 * inspects, and an AVL lookup counts one comparison for every node it visits.
 *
 * The skip list is src/skip_list.c with its demo main renamed, so the
 * experiment measures exactly the shipped implementation. Nothing here reads a
 * clock.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define main skip_list_demo_main
#include "../src/skip_list.c"
#undef main

typedef struct AvlNode {
    int              key;
    int              height;
    struct AvlNode  *left;
    struct AvlNode  *right;
} AvlNode;

static void out_of_memory(void)
{
    fputs("lookup_experiment: out of memory\n", stderr);
    exit(EXIT_FAILURE);
}

/* Height in edges: -1 for an empty subtree, 0 for a leaf. */
static int avl_height(const AvlNode *node)
{
    return node == NULL ? -1 : node->height;
}

static void avl_update(AvlNode *node)
{
    int left = avl_height(node->left);
    int right = avl_height(node->right);

    node->height = 1 + (left > right ? left : right);
}

static AvlNode *avl_rotate_right(AvlNode *node)
{
    AvlNode *pivot = node->left;

    node->left = pivot->right;
    pivot->right = node;
    avl_update(node);
    avl_update(pivot);
    return pivot;
}

static AvlNode *avl_rotate_left(AvlNode *node)
{
    AvlNode *pivot = node->right;

    node->right = pivot->left;
    pivot->left = node;
    avl_update(node);
    avl_update(pivot);
    return pivot;
}

/* Insert-only AVL: the four cases, no deletion. Duplicates are rejected by the
 * experiment because it inserts the ascending unique keys once. */
static AvlNode *avl_insert(AvlNode *node, int key)
{
    int balance;

    if (node == NULL) {
        AvlNode *fresh = malloc(sizeof *fresh);

        if (fresh == NULL)
            out_of_memory();
        fresh->key = key;
        fresh->height = 0;
        fresh->left = NULL;
        fresh->right = NULL;
        return fresh;
    }
    if (key < node->key) {
        node->left = avl_insert(node->left, key);
    } else if (key > node->key) {
        node->right = avl_insert(node->right, key);
    } else {
        return node;
    }
    avl_update(node);
    balance = avl_height(node->left) - avl_height(node->right);
    if (balance > 1 && key < node->left->key)
        return avl_rotate_right(node);
    if (balance > 1) {
        node->left = avl_rotate_left(node->left);
        return avl_rotate_right(node);
    }
    if (balance < -1 && key > node->right->key)
        return avl_rotate_left(node);
    if (balance < -1) {
        node->right = avl_rotate_right(node->right);
        return avl_rotate_left(node);
    }
    return node;
}

/* One comparison per node visited; the key is compared with the node key once
 * and the walk stops on equality. */
static bool avl_contains(const AvlNode *node, int key, size_t *comparisons)
{
    while (node != NULL) {
        (*comparisons)++;
        if (key == node->key)
            return true;
        node = key < node->key ? node->left : node->right;
    }
    return false;
}

static void avl_free(AvlNode *node)
{
    if (node == NULL)
        return;
    avl_free(node->left);
    avl_free(node->right);
    free(node);
}

/* Builds both structures for one N, searches every key in each and prints one
 * row. Returns false when a search or an insert fails, which cannot happen for
 * unique keys unless the structure is broken. */
static bool run_size(int n)
{
    SkipList skip;
    AvlNode *avl = NULL;
    int key;
    size_t skip_comparisons = 0;
    size_t avl_comparisons = 0;
    int skip_max_level = 0;
    int avl_tree_height;
    bool ok = true;

    if (!sl_init(&skip))
        out_of_memory();
    for (key = 0; key < n; ++key) {
        if (!sl_insert(&skip, key))
            ok = false;
    }
    if (ok) {
        sl_reset_comparisons(&skip);
        for (key = 0; key < n; ++key) {
            if (!sl_contains(&skip, key))
                ok = false;
        }
        skip_comparisons = sl_comparisons(&skip);
        skip_max_level = sl_max_level(&skip);
    }
    sl_free(&skip);

    for (key = 0; key < n; ++key)
        avl = avl_insert(avl, key);
    for (key = 0; key < n; ++key) {
        if (!avl_contains(avl, key, &avl_comparisons))
            ok = false;
    }
    avl_tree_height = avl_height(avl);
    avl_free(avl);

    if (!ok || skip_max_level < 1 || skip_max_level > SKIP_LIST_MAX_LEVEL ||
        skip_comparisons == 0 || avl_comparisons == 0)
        return false;
    printf("%-9d%-10.3f%-9.3f%-16d%d\n", n,
           (double)skip_comparisons / (double)n,
           (double)avl_comparisons / (double)n, skip_max_level,
           avl_tree_height);
    return true;
}

int main(void)
{
    static const int sizes[] = {1000, 10000, 100000};
    size_t index;

    puts("lookups: every key searched once");
    printf("%-9s%-10s%-9s%-16s%s\n", "N", "skip_cmp", "avl_cmp",
           "skip_max_level", "avl_height");
    for (index = 0; index < sizeof sizes / sizeof sizes[0]; ++index) {
        if (!run_size(sizes[index])) {
            fprintf(stderr, "lookup_experiment: N=%d produced no row\n",
                    sizes[index]);
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
