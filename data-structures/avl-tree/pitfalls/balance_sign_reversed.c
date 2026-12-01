/* balance_sign_reversed.c - the bug: a positive balance factor is read the
 * wrong way, so a left-heavy root is rotated left, the direction that grows
 * it.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic balance_sign_reversed.c -o
 *        balance_sign_reversed
 *
 * Insert 50, 30, 60, 20 and 10 into a plain binary search tree. The root 50
 * holds a left subtree of height 2 and an empty right side, so its balance
 * factor is +2 and the fix is one right rotation at the root. A rebalance with
 * the sign reversed rotates left instead, which cannot balance a node with an
 * empty right side: the root becomes 60, the height grows from 3 to 4 and the
 * largest balance factor magnitude becomes 4. The program then applies the
 * correct right rotation to a fresh copy and prints the root 30 and height 2
 * it produces.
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
    fputs("balance_sign_reversed: out of memory\n", stderr);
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

/* Plain binary search tree insert, no rebalancing: the tree that reaches the
 * +2 root is built first. */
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

/* The bug: a positive balance factor means left-heavy, so the node must be
 * rotated right. This rebalance treats the sign as the direction to rotate in
 * and rotates left instead, which makes the left-heavy subtree deeper. */
static Node *buggy_rebalance_root(Node *root)
{
    if (node_balance(root) > 1)
        return rotate_left(root);
    return root;
}

/* The fix: a left-heavy node rotates right. */
static Node *correct_rebalance_root(Node *root)
{
    if (node_balance(root) > 1)
        return rotate_right(root);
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

    broken = insert_plain(broken, 50);
    broken = insert_plain(broken, 30);
    broken = insert_plain(broken, 60);
    broken = insert_plain(broken, 20);
    broken = insert_plain(broken, 10);
    root_balance = node_balance(broken);
    puts("balance_sign_reversed: a left-heavy root is rotated left, the "
         "opposite way");
    printf("insert 50, 30, 60, 20, 10: root %d, height %d, balance at root "
           "%d\n", broken->key, node_height(broken), root_balance);

    broken = buggy_rebalance_root(broken);
    printf("the bug rotates left on the positive balance: root %d, height %d\n",
           broken->key, node_height(broken));
    worst = largest_imbalance(broken);
    printf("largest balance factor magnitude %d, invariant -1 <= balance <= 1 "
           "fails\n", worst);
    free_tree(broken);

    correct = insert_plain(correct, 50);
    correct = insert_plain(correct, 30);
    correct = insert_plain(correct, 60);
    correct = insert_plain(correct, 20);
    correct = insert_plain(correct, 10);
    correct = correct_rebalance_root(correct);
    printf("the correct right rotation gives root %d, height %d\n",
           correct->key, node_height(correct));
    free_tree(correct);
    return EXIT_SUCCESS;
}
