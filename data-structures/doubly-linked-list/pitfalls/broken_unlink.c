/* broken_unlink.c - the bug: remove_node updates only the next node's prev
 * pointer, so the previous node still points at the freed node and the next
 * forward walk reads freed heap memory.
 * Build: gcc -std=c11 -g -fsanitize=address broken_unlink.c -o broken_unlink
 *
 * The ring holds 10 20 30 40 50. Removing the node that holds 30 unlinks it in
 * one direction only: 40->prev becomes 20, but 20->next is still the freed
 * node. The forward walk below therefore steps from 20 to freed memory, and
 * AddressSanitizer reports heap-use-after-free before the walk can print the
 * rest of the ring.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int value;
    struct Node *prev;
    struct Node *next;
} Node;

typedef struct {
    Node sentinel;
    size_t size;
} List;

static Node *node_new(int value)
{
    Node *node = malloc(sizeof *node);
    if (node == NULL) {
        fputs("out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    node->value = value;
    node->prev = NULL;
    node->next = NULL;
    return node;
}

static void list_init(List *list)
{
    list->sentinel.prev = &list->sentinel;
    list->sentinel.next = &list->sentinel;
    list->size = 0;
}

static void link_before(Node *node, Node *before)
{
    node->prev = before->prev;
    node->next = before;
    before->prev->next = node;
    before->prev = node;
}

static void push_back(List *list, int value)
{
    link_before(node_new(value), &list->sentinel);
    list->size++;
}

static Node *find(List *list, int value)
{
    Node *node;
    for (node = list->sentinel.next; node != &list->sentinel;
         node = node->next) {
        if (node->value == value)
            return node;
    }
    return NULL;
}

/* The bug: next->prev is written, prev->next is not. */
static void remove_node_broken(List *list, Node *node)
{
    node->next->prev = node->prev;
    free(node);
    list->size--;
}

/* The ordinary forward walk, which follows next until it reaches the
 * sentinel. After the broken removal it reaches the freed node first. */
static void print_forward(const List *list)
{
    const Node *node;
    for (node = list->sentinel.next; node != &list->sentinel;
         node = node->next) {
        printf(" %d", node->value);
    }
}

int main(void)
{
    List list;
    Node *node;
    static const int values[] = { 10, 20, 30, 40, 50 };
    size_t index;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("broken_unlink: remove_node updates only the next node's prev pointer");
    list_init(&list);
    for (index = 0; index < sizeof values / sizeof values[0]; ++index)
        push_back(&list, values[index]);
    printf("list:");
    print_forward(&list);
    putchar('\n');

    node = find(&list, 30);
    if (node == NULL) {
        fputs("the value 30 is missing\n", stderr);
        return EXIT_FAILURE;
    }
    remove_node_broken(&list, node);
    printf("remove_node(30) freed the node, size %zu\n", list.size);
    printf("forward walk (expect 10 20 40 50):");
    print_forward(&list);
    putchar('\n');
    return EXIT_SUCCESS;
}
