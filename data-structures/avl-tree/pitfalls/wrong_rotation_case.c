/* wrong_rotation_case.c - the bug: a single rotation is applied to the LR
 * case, so the tree is still unbalanced.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic wrong_rotation_case.c -o
 *        wrong_rotation_case
 *
 * Insert 30, 10 and 20 into a plain binary search tree. The root 30 is
 * left-heavy, but 20 went into the right subtree of its left child 10: that is
 * the LR case, and the fix is a left rotation at 10 followed by a right
 * rotation at 30. A rebalance that always applies a single right rotation when
 * the root is left-heavy turns the tree into a right chain instead: the root
 * becomes 10, the height stays 2 and node 10 has balance factor -2. The
 * program prints the failed invariant, then applies the correct double
 * rotation to a fresh copy and prints the root and height it produces.
 */
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int          key;
    struct Node *left;
    struct Node *right;
    int          height;
} Node;

static void out_of_memory(void)
{
    fputs("wrong_rotation_case: out of memory\n", stderr);
    exit(EXIT_FAILURE);
}

static Node *node_new(int key)
{
    Node *node = malloc(sizeof *node);

    if (node == NULL)
        out_of_memory();
    node->key = key;
    node->left = NULL;
    node->right = NULL;
    node->height = 0;
    return node;
}

static int node_height(const Node *node)
{
    return node == NULL ? -1 : node->height;
}

static int node_balance(const Node *node)
{
    return node_height(node->left) - node_height(node->right);
}

static void node_update(Node *node)
{
    int left = node_height(node->left);
    int right = node_height(node->right);

    node->height = 1 + (left > right ? left : right);
}

/* Plain binary search tree insert, no rebalancing: the point of the program is
 * to reach the LR case with a still unbalanced tree. */
static Node *insert_plain(Node *node, int key)
{
    if (node == NULL)
        return node_new(key);
    if (key < node->key)
        node->left = insert_plain(node->left, key);
    else
        node->right = insert_plain(node->right, key);
    node_update(node);
    return node;
}

static Node *rotate_right(Node *node)
{
    Node *pivot = node->left;

    node->left = pivot->right;
    pivot->right = node;
    node_update(node);
    node_update(pivot);
    return pivot;
}

static Node *rotate_left(Node *node)
{
    Node *pivot = node->right;

    node->right = pivot->left;
    pivot->left = node;
    node_update(node);
    node_update(pivot);
    return pivot;
}

/* The bug: the larger side decides the rotation, but a single rotation only
 * fixes the outer case. The LR case needs the two rotations below. */
static Node *buggy_rebalance_root(Node *root)
{
    if (node_balance(root) > 1)
        return rotate_right(root);
    return root;
}

/* The fix: a right-heavy left child means the key went into the inner
 * subtree, so rotate left at the child before rotating right at the node. */
static Node *correct_rebalance_root(Node *root)
{
    if (node_balance(root) > 1) {
        if (node_balance(root->left) < 0)
            root->left = rotate_left(root->left);
        return rotate_right(root);
    }
    return root;
}

/* The largest balance factor magnitude in the tree, the failed invariant. */
static int largest_imbalance(const Node *node)
{
    int worst;
    int left;
    int right;
    int own;

    if (node == NULL)
        return 0;
    own = node_balance(node);
    if (own < 0)
        own = -own;
    left = largest_imbalance(node->left);
    right = largest_imbalance(node->right);
    worst = own;
    if (left > worst)
        worst = left;
    if (right > worst)
        worst = right;
    return worst;
}

static void free_tree(Node *node)
{
    if (node == NULL)
        return;
    free_tree(node->left);
    free_tree(node->right);
    free(node);
}

int main(void)
{
    Node *broken = NULL;
    Node *correct = NULL;
    int root_balance;
    int worst;

    broken = insert_plain(broken, 30);
    broken = insert_plain(broken, 10);
    broken = insert_plain(broken, 20);
    root_balance = node_balance(broken);
    puts("wrong_rotation_case: a single rotation is applied to the LR case");
    printf("insert 30, 10, 20: root %d, height %d, balance at root %d\n",
           broken->key, node_height(broken), root_balance);

    broken = buggy_rebalance_root(broken);
    printf("after the buggy single right rotation: root %d, height %d\n",
           broken->key, node_height(broken));
    worst = largest_imbalance(broken);
    printf("largest balance factor magnitude %d, invariant -1 <= balance <= 1 "
           "fails\n", worst);
    free_tree(broken);

    correct = insert_plain(correct, 30);
    correct = insert_plain(correct, 10);
    correct = insert_plain(correct, 20);
    correct = correct_rebalance_root(correct);
    printf("the correct double rotation gives root %d, height %d\n",
           correct->key, node_height(correct));
    free_tree(correct);
    return EXIT_SUCCESS;
}
