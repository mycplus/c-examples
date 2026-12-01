/* avl_tree.c - a height-balanced AVL tree of unique int keys.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic avl_tree.c -o avl_tree
 *
 * Every node stores the height of its subtree in edges: a leaf has height 0
 * and an empty subtree has height -1. The balance factor of a node is
 * height(left) - height(right), and every node keeps it in -1..1, so the
 * height of a tree with n nodes stays below 1.44 log2(n + 2).
 *
 * Insert walks down the recursion and rebalances on the way back up. A node
 * that becomes left-heavy and whose left child is left-heavy too needs one
 * right rotation (the LL case); when the left child is right-heavy the key
 * went into its right subtree, so the fix is a right rotation at the left
 * child followed by a right rotation at the node (the LR case). The right
 * side mirrors that: RR is one left rotation, RL is two.
 *
 * Delete handles the two-children case by copying the in-order successor's
 * key into the node and deleting the successor, which has no left child, then
 * rebalances on the way back up the same way. Every single rotation increments
 * the counter, so a double rotation adds 2. Keys are unique: inserting one
 * that is already present changes nothing and returns false.
 *
 * Height, size and the rotation count are O(1). Unbalanced trees never occur
 * here, so the recursive height, insert, delete, visit and free walks are safe
 * on trees of any size the address space allows.
 *
 * main() prints the demo whose output the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct AvlNode {
    int             key;
    struct AvlNode *left;   /* keys smaller than key  */
    struct AvlNode *right;  /* keys larger than key   */
    int             height; /* subtree height in edges, leaf 0 */
} AvlNode;

typedef struct {
    AvlNode *root;
    int      size;      /* nodes in the tree           */
    int      rotations; /* single rotations since init */
} AvlTree;

typedef void (*AvlVisit)(int key);

/* Height of a subtree in edges: -1 when it is empty. */
static int node_height(const AvlNode *node)
{
    return node == NULL ? -1 : node->height;
}

/* The balance factor: positive is left-heavy, negative is right-heavy. */
static int node_balance(const AvlNode *node)
{
    return node_height(node->left) - node_height(node->right);
}

/* Recomputes the stored height from the two children. */
static void node_update(AvlNode *node)
{
    int left = node_height(node->left);
    int right = node_height(node->right);

    node->height = 1 + (left > right ? left : right);
}

/* One single right rotation at node, the LL case. Pivot becomes the subtree
 * root, node drops to its right; both heights are rebuilt bottom-up. */
static AvlNode *rotate_right(AvlTree *tree, AvlNode *node)
{
    AvlNode *pivot = node->left;

    node->left = pivot->right;
    pivot->right = node;
    node_update(node);
    node_update(pivot);
    tree->rotations++;
    return pivot;
}

/* One single left rotation at node, the RR case. */
static AvlNode *rotate_left(AvlTree *tree, AvlNode *node)
{
    AvlNode *pivot = node->right;

    node->right = pivot->left;
    pivot->left = node;
    node_update(node);
    node_update(pivot);
    tree->rotations++;
    return pivot;
}

/* Restores the invariant at one node whose children are already balanced.
 * A left-heavy node whose left child is right-heavy is the LR case: rotate
 * left at the child first, then right at the node. The right side mirrors. */
static AvlNode *node_rebalance(AvlTree *tree, AvlNode *node)
{
    int balance;

    node_update(node);
    balance = node_balance(node);
    if (balance > 1) {
        if (node_balance(node->left) < 0)
            node->left = rotate_left(tree, node->left);
        return rotate_right(tree, node);
    }
    if (balance < -1) {
        if (node_balance(node->right) > 0)
            node->right = rotate_right(tree, node->right);
        return rotate_left(tree, node);
    }
    return node;
}

/* Inserts the preallocated fresh node into the subtree and returns the new
 * subtree root. A duplicate frees nothing and reports inserted as false. */
static AvlNode *node_insert(AvlTree *tree, AvlNode *node, AvlNode *fresh,
                            bool *inserted)
{
    if (node == NULL) {
        *inserted = true;
        return fresh;
    }
    if (fresh->key < node->key)
        node->left = node_insert(tree, node->left, fresh, inserted);
    else if (fresh->key > node->key)
        node->right = node_insert(tree, node->right, fresh, inserted);
    else
        return node;
    return node_rebalance(tree, node);
}

/* Deletes one key from the subtree and returns the new subtree root. */
static AvlNode *node_delete(AvlTree *tree, AvlNode *node, int key,
                            bool *removed)
{
    if (node == NULL)
        return NULL;
    if (key < node->key) {
        node->left = node_delete(tree, node->left, key, removed);
    } else if (key > node->key) {
        node->right = node_delete(tree, node->right, key, removed);
    } else {
        AvlNode *child;
        bool successor_removed = false;

        *removed = true;
        if (node->left == NULL || node->right == NULL) {
            child = node->left != NULL ? node->left : node->right;
            free(node);
            return child;
        }
        /* Two children: replace the key with its in-order successor, then
         * delete the successor node from the right subtree. */
        {
            AvlNode *successor = node->right;

            while (successor->left != NULL)
                successor = successor->left;
            node->key = successor->key;
            node->right = node_delete(tree, node->right, successor->key,
                                      &successor_removed);
        }
    }
    return node_rebalance(tree, node);
}

static void avl_inorder_node(const AvlNode *node, AvlVisit visit)
{
    if (node == NULL)
        return;
    avl_inorder_node(node->left, visit);
    visit(node->key);
    avl_inorder_node(node->right, visit);
}

void avl_init(AvlTree *tree)
{
    tree->root = NULL;
    tree->size = 0;
    tree->rotations = 0;
}

/* Frees every node. The tree is an AVL tree, so its height is logarithmic and
 * a recursive post-order free is safe. */
static void node_destroy(AvlNode *node)
{
    if (node == NULL)
        return;
    node_destroy(node->left);
    node_destroy(node->right);
    free(node);
}

void avl_destroy(AvlTree *tree)
{
    node_destroy(tree->root);
    tree->root = NULL;
    tree->size = 0;
    tree->rotations = 0;
}

/* Inserts a unique key. Returns false when the key is already present or the
 * node cannot be allocated; the tree is unchanged in both cases. */
bool avl_insert(AvlTree *tree, int key)
{
    AvlNode *fresh = malloc(sizeof *fresh);
    bool inserted = false;

    if (fresh == NULL)
        return false;
    fresh->key = key;
    fresh->left = NULL;
    fresh->right = NULL;
    fresh->height = 0;
    tree->root = node_insert(tree, tree->root, fresh, &inserted);
    if (inserted)
        tree->size++;
    else
        free(fresh);
    return inserted;
}

/* Removes key. Returns false when the key is absent; the tree is unchanged. */
bool avl_delete(AvlTree *tree, int key)
{
    bool removed = false;

    tree->root = node_delete(tree, tree->root, key, &removed);
    if (removed)
        tree->size--;
    return removed;
}

bool avl_contains(const AvlTree *tree, int key)
{
    const AvlNode *node = tree->root;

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

/* Height of the root in edges; -1 for an empty tree, 0 for a single node. */
int avl_height(const AvlTree *tree)
{
    return node_height(tree->root);
}

int avl_size(const AvlTree *tree)
{
    return tree->size;
}

int avl_rotations(const AvlTree *tree)
{
    return tree->rotations;
}

/* Visits every key in ascending order. Recursive, one frame per level, which
 * is logarithmic because the tree is balanced. */
void avl_inorder(const AvlTree *tree, AvlVisit visit)
{
    avl_inorder_node(tree->root, visit);
}

/* Key of the root node; the demo only calls this on a non-empty tree. */
static int demo_root_key(const AvlTree *tree)
{
    return tree->root->key;
}

/* The visitor behind the demo's in-order line. */
static int demo_printed = 0;

static void demo_print_key(int key)
{
    printf("%s%d", demo_printed++ == 0 ? "" : " ", key);
}

static void demo_fail(AvlTree *tree, const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    avl_destroy(tree);
    exit(EXIT_FAILURE);
}

static void demo_insert(AvlTree *tree, int key)
{
    if (!avl_insert(tree, key))
        demo_fail(tree, "insert");
}

static void demo_delete(AvlTree *tree, int key)
{
    if (!avl_delete(tree, key))
        demo_fail(tree, "delete");
}

static void demo_print_inorder(const AvlTree *tree)
{
    demo_printed = 0;
    printf("inorder: ");
    avl_inorder(tree, demo_print_key);
    putchar('\n');
}

int main(void)
{
    AvlTree tree;

    avl_init(&tree);
    puts("AVL tree: insert, delete and rotations");

    demo_insert(&tree, 10);
    demo_insert(&tree, 20);
    demo_insert(&tree, 30);
    printf("insert 10, 20, 30 -> root %d, height %d, rotations %d\n",
           demo_root_key(&tree), avl_height(&tree), avl_rotations(&tree));

    demo_insert(&tree, 40);
    demo_insert(&tree, 50);
    printf("insert 40, 50 -> root %d, height %d, rotations %d\n",
           demo_root_key(&tree), avl_height(&tree), avl_rotations(&tree));

    demo_insert(&tree, 25);
    printf("insert 25 -> root %d, height %d, rotations %d\n",
           demo_root_key(&tree), avl_height(&tree), avl_rotations(&tree));

    demo_print_inorder(&tree);

    demo_delete(&tree, 10);
    printf("delete 10 -> root %d, height %d, size %d\n", demo_root_key(&tree),
           avl_height(&tree), avl_size(&tree));

    demo_delete(&tree, 50);
    printf("delete 50 -> root %d, height %d, size %d\n", demo_root_key(&tree),
           avl_height(&tree), avl_size(&tree));

    demo_print_inorder(&tree);

    printf("search 25 -> %s, search 10 -> %s\n",
           avl_contains(&tree, 25) ? "true" : "false",
           avl_contains(&tree, 10) ? "true" : "false");
    printf("final height %d, size %d, rotations %d\n", avl_height(&tree),
           avl_size(&tree), avl_rotations(&tree));

    avl_destroy(&tree);
    return EXIT_SUCCESS;
}
