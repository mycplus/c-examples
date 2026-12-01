/* stale_tail.c - the bug: a cached last-node pointer is not refreshed when the
 * last node is removed, so back() reads the freed node.
 * Build: gcc -std=c11 -g -fsanitize=address stale_tail.c -o stale_tail
 *
 * The ring holds 10 20 30. The cached tail is refreshed by push_back, so it
 * points at the node holding 30. Removing that node through the list frees it
 * and fixes the ring, but the cache still points at the freed node. The next
 * cached back() call reads it, and AddressSanitizer reports heap-use-after-free
 * before the program can print the value it read.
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

/* A cache of the list's last node. It is refreshed by push and must be
 * refreshed or cleared by any removal that can change the last node. */
typedef struct {
    List *list;
    Node *tail;
} CachedTail;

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

/* Push at the back through the list and refresh the cache. */
static void cache_push_back(CachedTail *cache, int value)
{
    link_before(node_new(value), &cache->list->sentinel);
    cache->list->size++;
    cache->tail = cache->list->sentinel.prev;
}

/* Remove the last node through the list. The bug: the cached tail pointer is
 * neither refreshed nor cleared, so it is left dangling. */
static void cache_remove_last(CachedTail *cache)
{
    Node *last = cache->list->sentinel.prev;
    last->prev->next = &cache->list->sentinel;
    cache->list->sentinel.prev = last->prev;
    free(last);
    cache->list->size--;
}

/* The cached back(): it trusts the cache instead of asking the list. */
static bool cache_back(const CachedTail *cache, int *value)
{
    *value = cache->tail->value;
    return true;
}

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
    CachedTail cache;
    int value = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("stale_tail: the cached tail pointer is not refreshed after a removal");
    list_init(&list);
    cache.list = &list;
    cache.tail = NULL;
    cache_push_back(&cache, 10);
    cache_push_back(&cache, 20);
    cache_push_back(&cache, 30);
    printf("list:");
    print_forward(&list);
    putchar('\n');

    cache_remove_last(&cache);
    printf("removed the last node 30, size %zu, cached tail still points at it\n",
           list.size);
    printf("cached back() reads the freed node:");
    if (cache_back(&cache, &value))
        printf(" %d\n", value);

    list_clear(&list);
    return EXIT_SUCCESS;
}
