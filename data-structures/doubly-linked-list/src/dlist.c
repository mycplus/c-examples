/* dlist.c - a circular doubly linked list of int values with one sentinel.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic dlist.c -o dlist
 *
 * The list keeps one sentinel node embedded in the list structure. The sentinel
 * is never a stored value. When the list is empty, sentinel.next and
 * sentinel.prev point at the sentinel; otherwise sentinel.next is the first
 * node, sentinel.prev is the last, and the ring has no NULL links. That is what
 * removes the boundary cases: push_back, push_front and remove_node make the
 * same pointer writes whether the list is empty, holds one node or holds a
 * million.
 *
 * A node handle returned by dlist_find stays valid until its node is removed.
 * dlist_remove_node unlinks and frees the node in O(1) without searching. The
 * size is maintained by the list, never recomputed by walking.
 *
 * main() prints the demo whose output the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct DlNode {
    int value;
    struct DlNode *prev;
    struct DlNode *next;
} DlNode;

typedef struct {
    DlNode sentinel;
    size_t size;
} DlList;

/* Links node directly before before: the four pointer writes that insert a
 * node into the ring. push_back passes the sentinel and push_front passes the
 * current first node, so one helper serves both ends, including the empty
 * list. */
static void link_before(DlNode *node, DlNode *before)
{
    node->prev = before->prev;
    node->next = before;
    before->prev->next = node;
    before->prev = node;
}

/* Unlinks node from the ring: the two pointer writes that remove it. The node
 * itself is left untouched so the caller decides whether to free it. */
static void unlink_node(DlNode *node)
{
    node->prev->next = node->next;
    node->next->prev = node->prev;
}

static DlNode *node_new(int value)
{
    DlNode *node = malloc(sizeof *node);
    if (node == NULL)
        return NULL;
    node->value = value;
    node->prev = NULL;
    node->next = NULL;
    return node;
}

/* Builds the empty ring. */
void dlist_init(DlList *list)
{
    list->sentinel.prev = &list->sentinel;
    list->sentinel.next = &list->sentinel;
    list->size = 0;
}

/* Frees every node and leaves the empty ring. */
void dlist_clear(DlList *list)
{
    DlNode *node = list->sentinel.next;
    while (node != &list->sentinel) {
        DlNode *next = node->next;
        free(node);
        node = next;
    }
    dlist_init(list);
}

size_t dlist_size(const DlList *list)
{
    return list->size;
}

bool dlist_empty(const DlList *list)
{
    return list->size == 0;
}

bool dlist_push_back(DlList *list, int value)
{
    DlNode *node = node_new(value);
    if (node == NULL)
        return false;
    link_before(node, &list->sentinel);
    list->size++;
    return true;
}

bool dlist_push_front(DlList *list, int value)
{
    DlNode *node = node_new(value);
    if (node == NULL)
        return false;
    link_before(node, list->sentinel.next);
    list->size++;
    return true;
}

bool dlist_front(const DlList *list, int *value)
{
    if (list->size == 0)
        return false;
    *value = list->sentinel.next->value;
    return true;
}

bool dlist_back(const DlList *list, int *value)
{
    if (list->size == 0)
        return false;
    *value = list->sentinel.prev->value;
    return true;
}

bool dlist_pop_front(DlList *list, int *value)
{
    DlNode *first;
    if (list->size == 0)
        return false;
    first = list->sentinel.next;
    *value = first->value;
    unlink_node(first);
    free(first);
    list->size--;
    return true;
}

bool dlist_pop_back(DlList *list, int *value)
{
    DlNode *last;
    if (list->size == 0)
        return false;
    last = list->sentinel.prev;
    *value = last->value;
    unlink_node(last);
    free(last);
    list->size--;
    return true;
}

/* First node holding value, or NULL. The handle is an O(1) argument for
 * dlist_remove_node. */
DlNode *dlist_find(const DlList *list, int value)
{
    DlNode *node;
    for (node = list->sentinel.next; node != &list->sentinel; node = node->next) {
        if (node->value == value)
            return node;
    }
    return NULL;
}

bool dlist_insert_before(DlList *list, int value, int new_value)
{
    DlNode *target = dlist_find(list, value);
    DlNode *node;
    if (target == NULL)
        return false;
    node = node_new(new_value);
    if (node == NULL)
        return false;
    link_before(node, target);
    list->size++;
    return true;
}

bool dlist_insert_after(DlList *list, int value, int new_value)
{
    DlNode *target = dlist_find(list, value);
    DlNode *node;
    if (target == NULL)
        return false;
    node = node_new(new_value);
    if (node == NULL)
        return false;
    link_before(node, target->next);
    list->size++;
    return true;
}

bool dlist_remove(DlList *list, int value)
{
    DlNode *node = dlist_find(list, value);
    if (node == NULL)
        return false;
    unlink_node(node);
    free(node);
    list->size--;
    return true;
}

/* Removes a node handle in O(1): two pointer writes and a free, with no search.
 * A NULL handle and the embedded sentinel are rejected. */
bool dlist_remove_node(DlList *list, DlNode *node)
{
    if (node == NULL || node == &list->sentinel)
        return false;
    unlink_node(node);
    free(node);
    list->size--;
    return true;
}

/* Moves the first count % size nodes to the back, one node per step. A count of
 * zero or a multiple of the size changes nothing. */
void dlist_rotate_left(DlList *list, size_t count)
{
    size_t steps = list->size == 0 ? 0 : count % list->size;
    while (steps > 0) {
        DlNode *first = list->sentinel.next;
        unlink_node(first);
        link_before(first, &list->sentinel);
        steps--;
    }
}

/* Writes up to capacity values from first to last and returns how many were
 * written. The walk stops at the sentinel, never at a NULL link. */
size_t dlist_forward(const DlList *list, int *values, size_t capacity)
{
    size_t count = 0;
    const DlNode *node;
    for (node = list->sentinel.next;
         node != &list->sentinel && count < capacity;
         node = node->next) {
        values[count] = node->value;
        count++;
    }
    return count;
}

/* Writes up to capacity values from last to first and returns how many were
 * written. This walk follows prev. */
size_t dlist_reverse(const DlList *list, int *values, size_t capacity)
{
    size_t count = 0;
    const DlNode *node;
    for (node = list->sentinel.prev;
         node != &list->sentinel && count < capacity;
         node = node->prev) {
        values[count] = node->value;
        count++;
    }
    return count;
}

enum { DEMO_PRINT_CAPACITY = 8 };

static void print_values(const int *values, size_t count)
{
    size_t index;
    for (index = 0; index < count; ++index)
        printf(" %d", values[index]);
}

static void print_forward(const DlList *list)
{
    int values[DEMO_PRINT_CAPACITY];
    size_t count = dlist_forward(list, values, (size_t)DEMO_PRINT_CAPACITY);
    print_values(values, count);
}

static void print_reverse(const DlList *list)
{
    int values[DEMO_PRINT_CAPACITY];
    size_t count = dlist_reverse(list, values, (size_t)DEMO_PRINT_CAPACITY);
    print_values(values, count);
}

static void demo_fail(const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    exit(EXIT_FAILURE);
}

int main(void)
{
    DlList list;
    int front_value = 0;
    int back_value = 0;
    int value = 0;

    dlist_init(&list);
    puts("circular doubly linked list with a sentinel");

    if (!dlist_push_back(&list, 30) || !dlist_push_back(&list, 10) ||
        !dlist_push_back(&list, 20))
        demo_fail("push_back");
    printf("push_back 30, 10, 20 -> size %zu, forward:", dlist_size(&list));
    print_forward(&list);
    putchar('\n');

    if (!dlist_push_front(&list, 5))
        demo_fail("push_front");
    printf("push_front 5 -> size %zu, forward:", dlist_size(&list));
    print_forward(&list);
    putchar('\n');

    if (!dlist_front(&list, &front_value) || !dlist_back(&list, &back_value))
        demo_fail("front and back");
    printf("front %d, back %d\n", front_value, back_value);

    if (!dlist_remove(&list, 30))
        demo_fail("remove 30");
    printf("remove 30 -> size %zu, forward:", dlist_size(&list));
    print_forward(&list);
    printf(", reverse:");
    print_reverse(&list);
    putchar('\n');

    if (!dlist_insert_before(&list, 10, 7))
        demo_fail("insert_before 10");
    printf("insert_before 10 value 7 -> size %zu, forward:", dlist_size(&list));
    print_forward(&list);
    putchar('\n');

    if (!dlist_pop_front(&list, &value))
        demo_fail("pop_front");
    printf("pop_front -> %d, size %zu, forward:", value, dlist_size(&list));
    print_forward(&list);
    putchar('\n');

    if (!dlist_pop_back(&list, &value))
        demo_fail("pop_back");
    printf("pop_back -> %d, size %zu, forward:", value, dlist_size(&list));
    print_forward(&list);
    putchar('\n');

    dlist_rotate_left(&list, 1);
    printf("rotate_left 1 -> forward:");
    print_forward(&list);
    putchar('\n');

    dlist_clear(&list);
    printf("clear -> size %zu, empty %s\n", dlist_size(&list),
           dlist_empty(&list) ? "true" : "false");
    return EXIT_SUCCESS;
}
