/* height_experiment.c - the article's measured height and rotation experiment.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic height_experiment.c
 *        -o height_experiment -lm
 *
 * For each N in 100, 1,000, 10,000 and 100,000 the program builds three trees
 * over the keys 1..N and prints one table row:
 *
 *   bst_sorted     a plain binary search tree from the ascending keys. The
 *                  height in edges is the largest insertion depth, tracked as
 *                  each node is linked, so no recursive height call walks the
 *                  99,999-edge chain.
 *   bst_random     the same keys in a deterministic pseudo-random permutation:
 *                  a Fisher-Yates shuffle drawn from a xorshift64 generator
 *                  seeded once with 88172645463325252ULL. The height is again
 *                  the largest insertion depth.
 *   avl_height     the AVL tree built from the same ascending keys.
 *   avl_bound      ceil(1.4405 * log2(N + 2) - 0.3277), the bound the article
 *                  quotes; every AVL row must be at or below it.
 *   avl_rotations  the single rotations the ascending inserts performed.
 *
 * The AVL tree is the src/avl_tree.c the article shows, included with its demo
 * main renamed, so the experiment measures exactly the shipped implementation.
 * The generator is seeded once and its state carries across the four rows, so
 * the table is deterministic on every platform. Nothing here reads a clock.
 */
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define main avl_tree_demo_main
#include "../src/avl_tree.c"
#undef main

#define RNG_SEED 88172645463325252ULL

typedef struct BstNode {
    int             key;
    struct BstNode *left;
    struct BstNode *right;
} BstNode;

/* xorshift64: the state is seeded once in main. */
static unsigned long long rng_state;

static unsigned long long next_rand(void)
{
    unsigned long long x = rng_state;

    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return x;
}

static void out_of_memory(void)
{
    fputs("height_experiment: out of memory\n", stderr);
    exit(EXIT_FAILURE);
}

/* Inserts a unique key into a plain binary search tree and returns the depth of
 * the new node in edges. The tree's height is the largest depth it returns. */
static int bst_insert(BstNode **root, int key)
{
    BstNode **link = root;
    BstNode *fresh;
    int depth = 0;

    while (*link != NULL) {
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
        depth++;
    }
    fresh = malloc(sizeof *fresh);
    if (fresh == NULL)
        out_of_memory();
    fresh->key = key;
    fresh->left = NULL;
    fresh->right = NULL;
    *link = fresh;
    return depth;
}

/* Frees every node without recursion: rotate the left child up until the
 * current node has no left child, then free it and move to its right child. A
 * chain as long as the sorted tree cannot overflow the call stack this way. */
static void bst_free(BstNode *node)
{
    while (node != NULL) {
        if (node->left != NULL) {
            BstNode *left = node->left;

            node->left = left->right;
            left->right = node;
            node = left;
        } else {
            BstNode *right = node->right;

            free(node);
            node = right;
        }
    }
}

/* The height of a plain BST built from the ascending keys 1..N. */
static int sorted_bst_height(int n)
{
    BstNode *root = NULL;
    int max_depth = -1;
    int key;

    for (key = 1; key <= n; ++key) {
        int depth = bst_insert(&root, key);

        if (depth > max_depth)
            max_depth = depth;
    }
    bst_free(root);
    return max_depth;
}

/* The keys 1..N in a deterministic pseudo-random permutation. The generator
 * state is the one main seeded, so the four rows draw one fixed sequence. */
static int *shuffled_keys(int n)
{
    int *keys = malloc((size_t)n * sizeof *keys);
    int index;

    if (keys == NULL)
        out_of_memory();
    for (index = 0; index < n; ++index)
        keys[index] = index + 1;
    for (index = n - 1; index > 0; --index) {
        int swap_index = (int)(next_rand() % (unsigned long long)(index + 1));
        int swap = keys[index];

        keys[index] = keys[swap_index];
        keys[swap_index] = swap;
    }
    return keys;
}

/* The height of a plain BST built from the fixed pseudo-random permutation. */
static int random_bst_height(int n)
{
    int *keys = shuffled_keys(n);
    BstNode *root = NULL;
    int max_depth = -1;
    int index;

    for (index = 0; index < n; ++index) {
        int depth = bst_insert(&root, keys[index]);

        if (depth > max_depth)
            max_depth = depth;
    }
    bst_free(root);
    free(keys);
    return max_depth;
}

/* Builds the article's AVL tree from the ascending keys 1..N and returns the
 * height in edges; the single rotation count is written through rotations. */
static int avl_ascending_height(int n, int *rotations)
{
    AvlTree tree;
    int height;
    int key;

    avl_init(&tree);
    for (key = 1; key <= n; ++key) {
        if (!avl_insert(&tree, key)) {
            avl_destroy(&tree);
            out_of_memory();
        }
    }
    height = avl_height(&tree);
    *rotations = avl_rotations(&tree);
    avl_destroy(&tree);
    return height;
}

/* ceil(1.4405 * log2(N + 2) - 0.3277), the height bound the article quotes. */
static int avl_bound(int n)
{
    return (int)ceil(1.4405 * log2((double)n + 2.0) - 0.3277);
}

int main(void)
{
    static const int sizes[] = {100, 1000, 10000, 100000};
    size_t index;
    bool violated = false;

    rng_state = RNG_SEED;
    printf("%-9s%-12s%-12s%-12s%-11s%s\n", "N", "bst_sorted", "bst_random",
           "avl_height", "avl_bound", "avl_rotations");
    for (index = 0; index < sizeof sizes / sizeof sizes[0]; ++index) {
        int n = sizes[index];
        int sorted_height = sorted_bst_height(n);
        int random_height = random_bst_height(n);
        int rotations = 0;
        int height = avl_ascending_height(n, &rotations);
        int bound = avl_bound(n);

        printf("%-9d%-12d%-12d%-12d%-11d%d\n", n, sorted_height,
               random_height, height, bound, rotations);
        if (height > bound)
            violated = true;
    }
    if (violated) {
        fputs("height_experiment: an AVL height exceeds the 1.44 log2(n + 2) "
              "bound\n", stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
