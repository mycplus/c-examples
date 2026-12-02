/* forward_array_off_by_one.c - the bug: a node's forward array is allocated
 * with level entries but the insertion loop writes level + 1 of them, so it
 * writes one pointer past the heap allocation.
 * Build: gcc -std=c11 -g -fsanitize=address -Wall -Wextra -pedantic
 *        forward_array_off_by_one.c -o forward_array_off_by_one
 *
 * A node with generated level 2 gets a forward array of two pointers, which is
 * entries 0 and 1. The setup loop is written as index <= level, so it writes
 * entries 0, 1 and 2 and the last write lands in the redzone after the
 * allocation, which is the heap-buffer-overflow AddressSanitizer reports. The
 * program prints the node and the write before the setup loop runs.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int           key;
    int           level;
    struct Node **forward;
} Node;

static void out_of_memory(void)
{
    fputs("forward_array_off_by_one: out of memory\n", stderr);
    exit(EXIT_FAILURE);
}

/* The node's forward array has one entry per level. The size goes through a
 * volatile read so an optimizing compiler cannot prove the overflow below at
 * compile time and reject the deliberate bug; AddressSanitizer reports it at
 * run time. */
static Node *node_new(int key, int level)
{
    Node *node = malloc(sizeof *node);
    volatile size_t entries;

    if (node == NULL)
        out_of_memory();
    node->key = key;
    node->level = level;
    entries = (size_t)level;
    node->forward = malloc(entries * sizeof *node->forward);
    if (node->forward == NULL)
        out_of_memory();
    return node;
}

/* The bug: level + 1 writes into an array of level entries. */
static void buggy_setup_forward(Node *node)
{
    int index;

    for (index = 0; index <= node->level; ++index)
        node->forward[index] = NULL;
}

int main(void)
{
    Node *node;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("forward_array_off_by_one: a node with level 2 allocates 2 forward "
         "entries");
    node = node_new(20, 2);
    printf("node %d: level %d, forward array of %d entries\n", node->key,
           node->level, node->level);
    puts("the setup loop is written as index <= level, so it writes "
         "forward[2], one past the array");
    buggy_setup_forward(node);
    puts("the write past the array did not fail loudly");
    free(node->forward);
    free(node);
    return EXIT_SUCCESS;
}
