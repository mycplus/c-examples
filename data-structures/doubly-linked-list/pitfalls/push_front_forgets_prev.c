/* push_front_forgets_prev.c - the bug: push_front links the new node after the
 * sentinel but does not update the old first node's prev pointer, so the
 * forward walk is right and the reverse walk silently drops the new value.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic push_front_forgets_prev.c
 *        -o push_front_forgets_prev
 *
 * The list holds 10 20 30 in a ring. push_front(5) points the sentinel at the
 * new node and points the new node back at the sentinel, but 10->prev still
 * points at the sentinel instead of at 5. The forward walk sees all four
 * values; the reverse walk follows prev from 30 back through 20 to 10, then
 * reaches the sentinel from 10 and stops, so 5 is missing.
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

/* The bug: the sentinel and the new node are linked, the old first node's prev
 * pointer is not updated. */
static void push_front_broken(List *list, int value)
{
    Node *node = node_new(value);
    node->prev = &list->sentinel;
    node->next = list->sentinel.next;
    list->sentinel.next = node;
    list->size++;
}

static void list_clear(List *list)
{
    Node *node = list->sentinel.next;
    while (node != &list->sentinel) {
        Node *next = node->next;
        free(node);
        node = next;
    }
    list_init(list);
}

static void print_forward(const List *list)
{
    const Node *node;
    for (node = list->sentinel.next; node != &list->sentinel;
         node = node->next) {
        printf(" %d", node->value);
    }
}

static void print_reverse(const List *list)
{
    const Node *node;
    for (node = list->sentinel.prev; node != &list->sentinel;
         node = node->prev) {
        printf(" %d", node->value);
    }
}

int main(void)
{
    List list;

    puts("push_front_forgets_prev: push_front skips the old first node's prev");
    list_init(&list);
    push_back(&list, 10);
    push_back(&list, 20);
    push_back(&list, 30);
    push_front_broken(&list, 5);
    printf("after push_back 10 20 30 and push_front 5, size %zu\n", list.size);
    printf("forward:");
    print_forward(&list);
    putchar('\n');
    printf("reverse:");
    print_reverse(&list);
    printf(", expected 30 20 10 5\n");

    list_clear(&list);
    return EXIT_SUCCESS;
}
