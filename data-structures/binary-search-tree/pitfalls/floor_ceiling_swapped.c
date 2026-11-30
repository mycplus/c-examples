/* floor_ceiling_swapped.c - the bug: floor is implemented as "first key
 * greater than or equal", which is ceiling, and ceiling is implemented as
 * "last key less than or equal", which is floor. floor(45) returns 50 instead
 * of 40 and ceiling(45) returns 40 instead of 50.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic floor_ceiling_swapped.c
 *        -o floor_ceiling_swapped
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

/* The bug: the comparisons are reversed, so this returns the smallest key
 * greater than or equal to key, which is the ceiling. */
static bool floor_buggy(const Node *root, int key, int *out)
{
    const Node *node = root;
    const Node *best = NULL;
    while (node != NULL) {
        if (node->key >= key) {
            best = node;
            node = node->left;
        } else {
            node = node->right;
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
    return true;
}

/* The bug: the mirror image, so this returns the floor. */
static bool ceiling_buggy(const Node *root, int key, int *out)
{
    const Node *node = root;
    const Node *best = NULL;
    while (node != NULL) {
        if (node->key <= key) {
            best = node;
            node = node->right;
        } else {
            node = node->left;
        }
    }
    if (best == NULL)
        return false;
    *out = best->key;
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
    static const int keys[] = { 50, 30, 70, 20, 40, 60, 80, 25 };
    Node *root = NULL;
    size_t i;
    int value = 0;

    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        root = insert(root, keys[i]);
    printf("floor_ceiling_swapped: floor and ceiling with the comparison "
           "reversed\n");
    if (floor_buggy(root, 45, &value))
        printf("floor 45 -> %d, expected 40\n", value);
    else
        puts("floor 45 -> none, expected 40");
    if (ceiling_buggy(root, 45, &value))
        printf("ceiling 45 -> %d, expected 50\n", value);
    else
        puts("ceiling 45 -> none, expected 50");
    free_tree(root);
    return EXIT_SUCCESS;
}
