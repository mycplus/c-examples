/* delete_two_children_leak.c - the bug: a two-child delete copies the
 * successor's key into the node and unlinks the successor, but never frees the
 * successor node. The in-order output looks right; one node leaks, and
 * LeakSanitizer reports one direct leak at exit.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic -g -fsanitize=address
 *        delete_two_children_leak.c -o delete_two_children_leak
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

/* The bug is the missing free(succ) in the two-child branch: the successor is
 * unlinked and its key moved into the removed node, and then forgotten. */
static bool erase_buggy(Node **root, int key)
{
    Node **link = root;
    Node *node;
    while (*link != NULL && (*link)->key != key)
        link = key < (*link)->key ? &(*link)->left : &(*link)->right;
    node = *link;
    if (node == NULL)
        return false;
    if (node->left != NULL && node->right != NULL) {
        Node **succ_link = &node->right;
        Node *succ;
        while ((*succ_link)->left != NULL)
            succ_link = &(*succ_link)->left;
        succ = *succ_link;
        *succ_link = succ->right;
        node->key = succ->key;
        return true;                    /* the successor node is never freed */
    }
    *link = node->left != NULL ? node->left : node->right;
    free(node);
    return true;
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
    int count = 0;

    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        root = insert(root, keys[i]);
    printf("delete_two_children_leak: the successor node is unlinked but not "
           "freed\n");
    if (!erase_buggy(&root, 50)) {
        fputs("delete 50 was not found\n", stderr);
        return EXIT_FAILURE;
    }
    printf("in-order after delete 50: ");
    print_in_order(root, &count);
    putchar('\n');
    fflush(stdout);                     /* LeakSanitizer ends the process at exit */
    free_tree(root);
    return EXIT_SUCCESS;
}
