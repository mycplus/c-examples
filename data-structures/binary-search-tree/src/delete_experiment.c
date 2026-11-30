/* delete_experiment.c - the three delete cases and their measured search cost.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic delete_experiment.c
 *        -o delete_experiment
 *
 * Builds a 100,000-key random tree (a fixed shuffled permutation of 0..99,999)
 * and then removes every key in a second fixed shuffled order. Before each
 * removal it classifies the node as a leaf, a node with one child or a node
 * with two children, and counts the key comparisons spent finding it. It
 * reports how many deletions of each case occurred and the average comparisons
 * for that case, then checks that the tree is empty. The output is
 * deterministic.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    KEY_COUNT = 100000,
    CASE_COUNT = 3
};

#define SEED_KEYS   88172645463325252ULL
#define SEED_DELETE 0x9e3779b97f4a7c15ULL

enum Case {
    CASE_LEAF = 0,
    CASE_ONE = 1,
    CASE_TWO = 2
};

static const char *const case_names[CASE_COUNT] = {
    "leaf", "one child", "two children"
};

typedef struct Node {
    int          key;
    struct Node *left;
    struct Node *right;
} Node;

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

/* Finds key, records its delete case and removes it. Returns CASE_COUNT when
 * the key is absent, which cannot happen for the keys inserted above. */
static int erase_classified(Node **root, int key,
                            unsigned long long *comparisons)
{
    Node **link = root;
    Node *node;
    int which;

    while (*link != NULL) {
        (*comparisons)++;
        if (key < (*link)->key)
            link = &(*link)->left;
        else if (key > (*link)->key)
            link = &(*link)->right;
        else
            break;
    }
    node = *link;
    if (node == NULL)
        return CASE_COUNT;

    if (node->left == NULL && node->right == NULL)
        which = CASE_LEAF;
    else if (node->left != NULL && node->right != NULL)
        which = CASE_TWO;
    else
        which = CASE_ONE;

    if (node->left != NULL && node->right != NULL) {
        Node **succ_link = &node->right;
        Node *succ;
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
    return which;
}

int main(void)
{
    int *keys = malloc((size_t)KEY_COUNT * sizeof *keys);
    int *delete_order = malloc((size_t)KEY_COUNT * sizeof *delete_order);
    Node *root = NULL;
    size_t deletions[CASE_COUNT] = { 0, 0, 0 };
    unsigned long long comparisons[CASE_COUNT] = { 0, 0, 0 };
    size_t remaining = (size_t)KEY_COUNT;
    int i;
    int which;

    if (keys == NULL || delete_order == NULL) {
        fputs("out of memory\n", stderr);
        free(keys);
        free(delete_order);
        return EXIT_FAILURE;
    }

    printf("random tree, 100,000 keys, deletion in random order\n");
    printf("%-12s  %-9s  %s\n", "case", "deletions", "avg_comparisons");
    for (i = 0; i < KEY_COUNT; ++i)
        keys[i] = i;
    rng_seed(SEED_KEYS);
    shuffle(keys, (size_t)KEY_COUNT);
    for (i = 0; i < KEY_COUNT; ++i)
        insert_or_die(&root, keys[i]);

    for (i = 0; i < KEY_COUNT; ++i)
        delete_order[i] = i;
    rng_seed(SEED_DELETE);
    shuffle(delete_order, (size_t)KEY_COUNT);

    for (i = 0; i < KEY_COUNT; ++i) {
        unsigned long long spent = 0;
        which = erase_classified(&root, delete_order[i], &spent);
        if (which == CASE_COUNT) {
            fputs("a key was missing from the tree\n", stderr);
            return EXIT_FAILURE;
        }
        deletions[which]++;
        comparisons[which] += spent;
        remaining--;
    }

    for (which = 0; which < CASE_COUNT; ++which) {
        double average = deletions[which] == 0
                       ? 0.0
                       : (double)comparisons[which] / (double)deletions[which];
        printf("%-12s  %-9zu  %.2f\n", case_names[which], deletions[which],
               average);
    }
    printf("final size %zu, empty %s\n", remaining,
           root == NULL ? "true" : "false");
    free(keys);
    free(delete_order);
    return EXIT_SUCCESS;
}
