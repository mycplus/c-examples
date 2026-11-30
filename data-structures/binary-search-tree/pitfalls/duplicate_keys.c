/* duplicate_keys.c - the bug: insertion sends equality to the right like any
 * larger key and never checks whether the key is already present. Inserting 40
 * twice stores two nodes, so the size counts two keys, the in-order output has
 * two 40s, and rank counts the duplicate: rank(60) reports 2 where the two
 * stored keys are 40 and 60.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic duplicate_keys.c
 *        -o duplicate_keys
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int          key;
    struct Node *left;
    struct Node *right;
} Node;

/* The bug: no branch checks for an equal key. Equality follows the same right
 * link as a larger key. */
static Node *insert_buggy(Node *root, int key)
{
    Node **link = &root;
    while (*link != NULL)
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    *link = malloc(sizeof **link);
    if (*link == NULL) {
        fputs("out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    (*link)->key = key;
    (*link)->left = NULL;
    (*link)->right = NULL;
    return root;
}

static size_t count_nodes(const Node *node)
{
    if (node == NULL)
        return 0;
    return count_nodes(node->left) + count_nodes(node->right) + 1;
}

static void print_key(int key, void *ctx)
{
    int *count = ctx;
    printf("%s%d", (*count)++ == 0 ? "" : " ", key);
}

static void print_in_order(const Node *node, int *count)
{
    if (node == NULL)
        return;
    print_in_order(node->left, count);
    print_key(node->key, count);
    print_in_order(node->right, count);
}

/* The number of stored keys smaller than key: the duplicate is counted twice. */
static size_t rank(const Node *node, int key)
{
    size_t below = 0;
    while (node != NULL) {
        if (key <= node->key) {
            node = node->left;
        } else {
            below += count_nodes(node->left) + 1;
            node = node->right;
        }
    }
    return below;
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
    Node *root = NULL;
    int count = 0;

    root = insert_buggy(root, 40);
    root = insert_buggy(root, 40);
    printf("duplicate_keys: insert sends equal keys right and never checks\n");
    printf("insert 40 twice -> size %zu, expected 1\n", count_nodes(root));
    printf("in-order: ");
    print_in_order(root, &count);
    putchar('\n');
    root = insert_buggy(root, 60);
    printf("insert 60 -> size %zu, expected 2\n", count_nodes(root));
    printf("rank 60 -> %zu, expected 1\n", rank(root, 60));
    free_tree(root);
    return EXIT_SUCCESS;
}
