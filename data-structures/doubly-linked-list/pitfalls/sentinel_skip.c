/* sentinel_skip.c - the bug: a forward walk stops at NULL instead of at the
 * sentinel. A circular list has no NULL next pointer, so the walk runs around
 * the ring instead of ending, visits the sentinel node and the first values
 * again, and only the unrelated step bound stops it.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic sentinel_skip.c -o sentinel_skip
 *
 * The ring holds 10 20 30 40. The correct walk visits those four values and
 * ends at the sentinel; the broken walk visits ten nodes because the loop
 * tests node != NULL, which is never false in the ring. The sentinel's value
 * field is set to -1 here so the wrong walk prints it.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { WALK_LIMIT = 10 };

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
    list->sentinel.value = -1;      /* never a stored value; printed only here */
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

/* The correct walk: it stops when it returns to the sentinel. */
static size_t walk_to_sentinel(const List *list, int *values, size_t capacity)
{
    const Node *node = list->sentinel.next;
    size_t count = 0;
    while (node != &list->sentinel && count < capacity) {
        values[count] = node->value;
        count++;
        node = node->next;
    }
    return count;
}

/* The bug: the loop tests node != NULL. Inside a ring the sentinel is always
 * next, so the test is never false and the walk visits the ring again. */
static size_t walk_stopping_at_null(const List *list, int *values,
                                    size_t capacity)
{
    const Node *node = list->sentinel.next;
    size_t count = 0;
    while (node != NULL && count < capacity) {
        values[count] = node->value;
        count++;
        node = node->next;
    }
    return count;
}

static void print_values(const int *values, size_t count)
{
    size_t index;
    for (index = 0; index < count; ++index)
        printf(" %d", values[index]);
}

int main(void)
{
    List list;
    int values[WALK_LIMIT];
    size_t count;

    puts("sentinel_skip: the forward walk stops at NULL, but the ring has none");
    list_init(&list);
    push_back(&list, 10);
    push_back(&list, 20);
    push_back(&list, 30);
    push_back(&list, 40);

    count = walk_to_sentinel(&list, values, (size_t)WALK_LIMIT);
    printf("list:");
    print_values(values, count);
    putchar('\n');

    count = walk_stopping_at_null(&list, values, (size_t)WALK_LIMIT);
    printf("walk stopping at NULL after %d steps:", WALK_LIMIT);
    print_values(values, count);
    putchar('\n');

    count = walk_to_sentinel(&list, values, (size_t)WALK_LIMIT);
    printf("expected:");
    print_values(values, count);
    putchar('\n');

    list_clear(&list);
    return EXIT_SUCCESS;
}
