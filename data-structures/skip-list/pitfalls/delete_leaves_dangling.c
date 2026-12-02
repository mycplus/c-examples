/* delete_leaves_dangling.c - the bug: deletion unlinks the node only at level
 * 0 and frees it, leaving the higher-level forward pointers dangling. A later
 * search then reads freed memory.
 * Build: gcc -std=c11 -g -fsanitize=address -Wall -Wextra -pedantic
 *        delete_leaves_dangling.c -o delete_leaves_dangling
 *
 * The hand-built list has two levels. Level 1 links 20 and 40; level 0 links
 * 10, 20, 30 and 40. The broken erase(20) relinks only the bottom level and
 * frees node 20, while the head's level-1 pointer and node 20's own level-1
 * pointer are never changed. The next search for 40 starts on level 1, follows
 * the head's stale pointer into the freed node 20 and reads its key, which is
 * exactly the use after free AddressSanitizer reports. The program prints the
 * state first and the sanitizer report is the failure evidence.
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

static void out_of_memory(void)
{
    fputs("delete_leaves_dangling: out of memory\n", stderr);
    exit(EXIT_FAILURE);
}

static Node *node_new(int key, int level)
{
    Node *node = malloc(sizeof *node);
    int index;

    if (node == NULL)
        out_of_memory();
    node->key = key;
    node->level = level;
    for (index = 0; index < LIST_LEVELS; ++index)
        node->forward[index] = NULL;
    return node;
}

/* The bug: only the level-0 chain is relinked, then the node is freed. Every
 * higher level that linked the node is left pointing at freed memory. */
static bool buggy_erase(Node *head, int key)
{
    Node *node = head;
    Node *victim;

    while (node->forward[0] != NULL && node->forward[0]->key < key)
        node = node->forward[0];
    victim = node->forward[0];
    if (victim == NULL || victim->key != key)
        return false;
    node->forward[0] = victim->forward[0];
    free(victim);
    return true;
}

/* The search that walks the stale level-1 pointer. */
static bool buggy_search(Node *head, int list_level, int key)
{
    Node *node = head;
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
    Node *head = node_new(0, LIST_LEVELS);
    Node *n10 = node_new(10, 1);
    Node *n20 = node_new(20, 2);
    Node *n30 = node_new(30, 1);
    Node *n40 = node_new(40, 2);

    head->forward[0] = n10;
    n10->forward[0] = n20;
    n20->forward[0] = n30;
    n30->forward[0] = n40;
    head->forward[1] = n20;
    n20->forward[1] = n40;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("delete_leaves_dangling: erase unlinks the node only at level 0 and "
         "frees it");
    print_level(head, 1);
    print_level(head, 0);
    printf("delete 20 -> %s, size 3\n", buggy_erase(head, 20) ? "true" : "false");
    puts("after the broken delete, level 0 is relinked but the level-1 chain "
         "still points at the freed node 20");
    print_level(head, 0);
    puts("search 40 -> reading the freed level-1 pointer");
    printf("search 40 -> %s\n",
           buggy_search(head, LIST_LEVELS, 40) ? "true" : "false");
    free(n10);
    free(n30);
    free(n40);
    free(head);
    return EXIT_SUCCESS;
}
