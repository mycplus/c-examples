/* search_misses_level.c - the bug: the search descends one level too far
 * before it moves right along the bottom level, so an existing key is missed.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic search_misses_level.c -o
 *        search_misses_level
 *
 * The hand-built list has two levels. Level 1 links only node 30; level 0
 * links 10, 20, 30 and 40. The correct search walks right on every level from
 * the top down, so it reaches the node before 30 on the bottom level and finds
 * it. The buggy search stops its loop after level 1: it has descended one
 * level too far before it walks the bottom level, so the final equality test
 * looks at the head's bottom-level successor (10) instead of the node the full
 * descent would reach (20). Searching 20 and 30, both present, returns false.
 * Both searches are run on the same list and the two answers are printed.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    LIST_LEVELS = 2,
    NODE_COUNT = 4
};

typedef struct Node {
    int          key;
    int          level;
    struct Node *forward[LIST_LEVELS];
} Node;

/* Buggy search: the loop condition is level > 0, so the descent leaves the top
 * level, walks right on level 1 and stops. The bottom level is never walked and
 * the final equality test inspects the wrong node. */
static bool search_misses_level(const Node *head, int list_level, int key)
{
    const Node *node = head;
    int level;

    for (level = list_level - 1; level > 0; --level) {
        while (node->forward[level] != NULL &&
               node->forward[level]->key < key) {
            node = node->forward[level];
        }
    }
    return node->forward[0] != NULL && node->forward[0]->key == key;
}

/* The fix: walk right on every level, down to and including level 0. */
static bool search_correct(const Node *head, int list_level, int key)
{
    const Node *node = head;
    int level;

    for (level = list_level - 1; level >= 0; --level) {
        while (node->forward[level] != NULL &&
               node->forward[level]->key < key) {
            node = node->forward[level];
        }
    }
    return node->forward[0] != NULL && node->forward[0]->key == key;
}

static void print_level(const Node *head, int level)
{
    const Node *node;

    printf("level %d:", level);
    for (node = head->forward[level]; node != NULL; node = node->forward[level])
        printf(" %d", node->key);
    putchar('\n');
}

int main(void)
{
    Node head;
    Node nodes[NODE_COUNT];
    int index;

    for (index = 0; index < NODE_COUNT; ++index) {
        nodes[index].key = (index + 1) * 10;
        nodes[index].level = 1;
        nodes[index].forward[0] = NULL;
        nodes[index].forward[1] = NULL;
    }
    head.key = 0;
    head.level = LIST_LEVELS;
    head.forward[0] = &nodes[0];
    head.forward[1] = &nodes[2];
    nodes[0].forward[0] = &nodes[1];
    nodes[1].forward[0] = &nodes[2];
    nodes[2].forward[0] = &nodes[3];
    nodes[2].level = 2;

    puts("search_misses_level: the search stops after level 1 and misses the "
         "bottom level");
    print_level(&head, 1);
    print_level(&head, 0);
    printf("wrong search 20 -> %s\n",
           search_misses_level(&head, LIST_LEVELS, 20) ? "true" : "false");
    printf("correct search 20 -> %s\n",
           search_correct(&head, LIST_LEVELS, 20) ? "true" : "false");
    printf("wrong search 30 -> %s\n",
           search_misses_level(&head, LIST_LEVELS, 30) ? "true" : "false");
    printf("correct search 30 -> %s\n",
           search_correct(&head, LIST_LEVELS, 30) ? "true" : "false");
    return EXIT_SUCCESS;
}
