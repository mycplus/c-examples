/* bst.c - a binary search tree of int keys with the ordered operations.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic bst.c -o bst
 *
 * Keys are unique: inserting a key that is already present changes nothing.
 * Every node stores the size of its subtree, so rank and select run in
 * O(height) without comparing the keys in between. Height is counted in edges:
 * an empty tree is -1 and a single node is 0. Absence is reported through a
 * bool return value, and an out-parameter is written only when the answer
 * exists. select is rank-indexed: select(0) is the minimum, select(size - 1)
 * is the maximum, and rank(select(k)) equals k. successor and predecessor are
 * defined for absent keys as well, like upper_bound and lower_bound.
 *
 * Insert, search, erase, the ordered lookups and the free walk use loops, so a
 * tree built by sorted insertion is safe for all of them. height and the
 * in-order visit are recursive, one stack frame per level. main() prints the
 * ordered demo the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct BstNode {
    int             key;
    struct BstNode *left;   /* keys smaller than key               */
    struct BstNode *right;  /* keys larger than key                */
    size_t          size;   /* keys in this subtree, this one too  */
} BstNode;

typedef struct {
    BstNode *root;
} Bst;

typedef void (*BstVisit)(int key, void *ctx);

static size_t node_size(const BstNode *node)
{
    return node == NULL ? 0 : node->size;
}

void bst_init(Bst *tree)
{
    tree->root = NULL;
}

size_t bst_size(const Bst *tree)
{
    return node_size(tree->root);
}

/* Height in edges: -1 for an empty tree, 0 for a single node. Recursive, one
 * frame per level: a tree built by sorted insertion is as deep as its size, so
 * do not call this on the 100,000-key sorted chain (the experiments walk it
 * with their own explicit stack). */
static int node_height(const BstNode *node)
{
    if (node == NULL)
        return -1;
    int left = node_height(node->left);
    int right = node_height(node->right);
    return 1 + (left > right ? left : right);
}

int bst_height(const Bst *tree)
{
    return node_height(tree->root);
}

/* Inserts key. Returns false when the key was already present or when the
 * node could not be allocated; in both cases the tree is unchanged. */
bool bst_insert(Bst *tree, int key)
{
    BstNode *fresh = malloc(sizeof *fresh);
    BstNode **link = &tree->root;
    BstNode *node = NULL;
    if (fresh == NULL)
        return false;
    while (*link != NULL) {
        if (key == (*link)->key) {
            free(fresh);
            return false;
        }
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    }
    fresh->key = key;
    fresh->left = NULL;
    fresh->right = NULL;
    fresh->size = 1;
    *link = fresh;
    /* Every node above the new leaf gained one key. Walk the same path again
     * so no array of parent links is needed. */
    for (node = tree->root; node != fresh; ) {
        node->size++;
        node = key < node->key ? node->left : node->right;
    }
    return true;
}

bool bst_contains(const Bst *tree, int key)
{
    const BstNode *node = tree->root;
    while (node != NULL) {
        if (key < node->key)
            node = node->left;
        else if (key > node->key)
            node = node->right;
        else
            return true;
    }
    return false;
}

/* Loses one key on the path from the root to *end. It runs while the node at
 * *end is still linked, so the walk meets the same comparisons as the search
 * did; the pointer address marks the end of the path without a parent field or
 * a path array. */
static void lose_one_on_path(Bst *tree, int key, BstNode **end)
{
    BstNode **step = &tree->root;
    while (step != end) {
        (*step)->size--;
        step = key < (*step)->key ? &(*step)->left : &(*step)->right;
    }
}

/* Removes key, returning whether it was present. A node with two children is
 * replaced by its in-order successor, the smallest key of its right subtree,
 * which has no left child and can be unlinked in one step. */
bool bst_erase(Bst *tree, int key)
{
    BstNode **link = &tree->root;
    BstNode *node = NULL;
    BstNode **succ_link = NULL;
    BstNode *succ = NULL;
    BstNode **step = NULL;
    while (*link != NULL && (*link)->key != key)
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    node = *link;
    if (node == NULL)
        return false;
    if (node->left == NULL || node->right == NULL) {
        BstNode *child = node->left != NULL ? node->left : node->right;
        lose_one_on_path(tree, key, link);
        *link = child;
        free(node);
        return true;
    }
    succ_link = &node->right;
    while ((*succ_link)->left != NULL)
        succ_link = &(*succ_link)->left;
    succ = *succ_link;
    lose_one_on_path(tree, key, link);
    node->size--;
    for (step = &node->right; step != succ_link; step = &(*step)->left)
        (*step)->size--;
    *succ_link = succ->right;
    node->key = succ->key;
    free(succ);
    return true;
}

bool bst_min(const Bst *tree, int *out)
{
    const BstNode *node = tree->root;
    if (node == NULL)
        return false;
    while (node->left != NULL)
        node = node->left;
    *out = node->key;
    return true;
}

bool bst_max(const Bst *tree, int *out)
{
    const BstNode *node = tree->root;
    if (node == NULL)
        return false;
    while (node->right != NULL)
        node = node->right;
    *out = node->key;
    return true;
}

/* The smallest stored key larger than key, present or absent. */
bool bst_successor(const Bst *tree, int key, int *out)
{
    const BstNode *node = tree->root;
    const BstNode *best = NULL;
    while (node != NULL) {
        if (key < node->key) {
            best = node;                /* node is larger; try a smaller one */
            node = node->left;
        } else {
            node = node->right;         /* node is not larger than key */
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

/* The largest stored key smaller than key, present or absent. */
bool bst_predecessor(const Bst *tree, int key, int *out)
{
    const BstNode *node = tree->root;
    const BstNode *best = NULL;
    while (node != NULL) {
        if (key > node->key) {
            best = node;                /* node is smaller; try a larger one */
            node = node->right;
        } else {
            node = node->left;          /* node is not smaller than key */
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

/* The largest stored key less than or equal to key. */
bool bst_floor(const Bst *tree, int key, int *out)
{
    const BstNode *node = tree->root;
    const BstNode *best = NULL;
    while (node != NULL) {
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

/* The smallest stored key greater than or equal to key. */
bool bst_ceiling(const Bst *tree, int key, int *out)
{
    const BstNode *node = tree->root;
    const BstNode *best = NULL;
    while (node != NULL) {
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

/* The number of stored keys strictly less than key. */
size_t bst_rank(const Bst *tree, int key)
{
    const BstNode *node = tree->root;
    size_t rank = 0;
    while (node != NULL) {
        if (key <= node->key) {
            node = node->left;
        } else {
            rank += node_size(node->left) + 1;
            node = node->right;
        }
    }
    return rank;
}

/* The key with exactly k stored keys smaller than it: select(0) is the
 * minimum, select(size - 1) is the maximum, and rank(select(k)) is k. Returns
 * false when k is outside 0 to size - 1. */
bool bst_select(const Bst *tree, size_t k, int *out)
{
    const BstNode *node = tree->root;
    if (k >= bst_size(tree))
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

static void node_in_order(const BstNode *node, BstVisit visit, void *ctx)
{
    if (node == NULL)
        return;
    node_in_order(node->left, visit, ctx);
    visit(node->key, ctx);
    node_in_order(node->right, visit, ctx);
}

/* Visits every key in ascending order. Recursive, one frame per level. */
void bst_in_order(const Bst *tree, BstVisit visit, void *ctx)
{
    node_in_order(tree->root, visit, ctx);
}

/* Frees every node without recursion and without allocating: rotate the left
 * child up until the current node has no left child, then free it and move to
 * its right child. A tree as deep as its size cannot overflow the call stack
 * this way. */
void bst_free(Bst *tree)
{
    BstNode *node = tree->root;
    tree->root = NULL;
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

static void print_key(int key, void *ctx)
{
    int *count = ctx;
    printf("%s%d", (*count)++ == 0 ? "" : " ", key);
}

/* The keys in ascending order, space separated, then a newline. */
static void print_in_order(const Bst *tree)
{
    int count = 0;
    bst_in_order(tree, print_key, &count);
    putchar('\n');
}

static void demo_fail(Bst *tree, const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    bst_free(tree);
    exit(EXIT_FAILURE);
}

static void demo_insert(Bst *tree, int key)
{
    if (!bst_insert(tree, key) && !bst_contains(tree, key))
        demo_fail(tree, "insert");
}

int main(void)
{
    static const int keys[] = { 50, 30, 70, 20, 40, 60, 80, 25 };
    Bst tree;
    int value = 0;
    int other = 0;
    size_t i;

    bst_init(&tree);
    printf("binary search tree, ordered operations\n");
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        demo_insert(&tree, keys[i]);
    printf("insert 50, 30, 70, 20, 40, 60, 80, 25 -> size %zu, height %d\n",
           bst_size(&tree), bst_height(&tree));

    if (!bst_min(&tree, &value) || !bst_max(&tree, &other))
        demo_fail(&tree, "min and max");
    printf("min %d, max %d\n", value, other);

    printf("contains 40 -> %s, contains 45 -> %s\n",
           bst_contains(&tree, 40) ? "true" : "false",
           bst_contains(&tree, 45) ? "true" : "false");

    if (!bst_floor(&tree, 45, &value) || !bst_ceiling(&tree, 45, &other))
        demo_fail(&tree, "floor and ceiling");
    printf("floor 45 -> %d, ceiling 45 -> %d\n", value, other);

    if (!bst_select(&tree, 3, &value))
        demo_fail(&tree, "select 3");
    printf("rank 40 -> %zu, select 3 -> %d\n", bst_rank(&tree, 40), value);

    printf("in-order: ");
    print_in_order(&tree);

    if (!bst_successor(&tree, 40, &value) ||
        !bst_predecessor(&tree, 40, &other))
        demo_fail(&tree, "successor and predecessor");
    printf("successor 40 -> %d, predecessor 40 -> %d\n", value, other);

    if (!bst_erase(&tree, 20))
        demo_fail(&tree, "delete 20");
    printf("delete 20 (one child) -> size %zu, in-order: ", bst_size(&tree));
    print_in_order(&tree);

    if (!bst_erase(&tree, 25))
        demo_fail(&tree, "delete 25");
    printf("delete 25 (leaf) -> size %zu, in-order: ", bst_size(&tree));
    print_in_order(&tree);

    if (!bst_erase(&tree, 50))
        demo_fail(&tree, "delete 50");
    printf("delete 50 (two children) -> size %zu, in-order: ", bst_size(&tree));
    print_in_order(&tree);

    demo_insert(&tree, 60);
    printf("insert 60 -> size %zu\n", bst_size(&tree));

    bst_free(&tree);
    return EXIT_SUCCESS;
}
