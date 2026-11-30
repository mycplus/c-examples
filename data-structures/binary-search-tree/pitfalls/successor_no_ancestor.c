/* successor_no_ancestor.c - the bug: a successor that only looks in the right
 * subtree, "go right, then leftmost", and never remembers the smaller ancestor
 * it passed on the way down. A node whose right subtree is empty reports none,
 * although the next larger key is an ancestor. In the demo tree the successor
 * of 60 is 70.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic successor_no_ancestor.c
 *        -o successor_no_ancestor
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

static Node *insert(Node *root, int key)
{
    Node **link = &root;
    while (*link != NULL) {
        if (key < (*link)->key)
            link = &(*link)->left;
        else if (key > (*link)->key)
            link = &(*link)->right;
        else
            return root;
    }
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

/* The bug: it finds the node first, then only looks at node->right. It never
 * keeps the ancestor where the search went left. */
static bool successor_buggy(const Node *root, int key, int *out)
{
    const Node *node = root;
    while (node != NULL && node->key != key)
        node = key < node->key ? node->left : node->right;
    if (node == NULL || node->right == NULL)
        return false;
    node = node->right;
    while (node->left != NULL)
        node = node->left;
    *out = node->key;
    return true;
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
    static const int keys[] = { 50, 30, 70, 20, 40, 60, 80 };
    Node *root = NULL;
    size_t i;
    int value = 0;

    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        root = insert(root, keys[i]);
    printf("successor_no_ancestor: a successor that only looks right\n");
    if (successor_buggy(root, 30, &value))
        printf("successor 30 -> %d, expected 40\n", value);
    else
        printf("successor 30 -> none, expected 40\n");
    if (successor_buggy(root, 60, &value))
        printf("successor 60 -> %d, expected 70\n", value);
    else
        printf("successor 60 -> none, expected 70\n");
    free_tree(root);
    return EXIT_SUCCESS;
}
