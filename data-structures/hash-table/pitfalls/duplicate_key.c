/* duplicate_key.c - the bug: a chaining insert that never checks whether the
 * key is already in the bucket. Putting alice twice stores two nodes, so the
 * size counts two keys, the chain is twice as long, and a lookup returns the
 * first value, not the latest one.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic duplicate_key.c
 *        -o duplicate_key
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BUCKETS = 8, MAX_KEYS = 8 };

typedef struct Node {
    const char *key;           /* the demo uses string literals, not copies */
    int         value;
    struct Node *next;
} Node;

typedef struct {
    Node  *buckets[BUCKETS];
    Node   nodes[MAX_KEYS];
    size_t used;
    size_t size;               /* counts nodes, not distinct keys           */
} ChainMap;

static size_t bucket_for(const char *key)
{
    unsigned hash = 5381u;
    for (const unsigned char *p = (const unsigned char *)key; *p != '\0'; ++p)
        hash = hash * 33u + *p;
    return (size_t)(hash % (unsigned)BUCKETS);
}

static void map_init(ChainMap *map)
{
    for (size_t i = 0; i < (size_t)BUCKETS; ++i)
        map->buckets[i] = NULL;
    map->used = 0;
    map->size = 0;
}

/* The bug: no walk of the bucket to look for an equal key first. The node is
 * appended so the first stored value stays at the front of the chain. */
static bool map_put_buggy(ChainMap *map, const char *key, int value)
{
    if (map->used == (size_t)MAX_KEYS)
        return false;
    Node *node = &map->nodes[map->used++];
    node->key = key;
    node->value = value;
    node->next = NULL;
    size_t bucket = bucket_for(key);
    if (map->buckets[bucket] == NULL) {
        map->buckets[bucket] = node;
    } else {
        Node *tail = map->buckets[bucket];
        while (tail->next != NULL)
            tail = tail->next;
        tail->next = node;
    }
    map->size++;
    return true;
}

/* Returns the value of the first node whose key matches. */
static bool map_get(const ChainMap *map, const char *key, int *out)
{
    for (const Node *node = map->buckets[bucket_for(key)]; node != NULL;
         node = node->next) {
        if (strcmp(node->key, key) == 0) {
            *out = node->value;
            return true;
        }
    }
    return false;
}

static size_t chain_length(const ChainMap *map, const char *key)
{
    size_t length = 0;
    for (const Node *node = map->buckets[bucket_for(key)]; node != NULL;
         node = node->next)
        length++;
    return length;
}

int main(void)
{
    ChainMap map;
    map_init(&map);
    printf("duplicate_key: chaining insert never checks for an existing key\n");
    map_put_buggy(&map, "alice", 1);
    printf("put alice 1 -> size %zu, chain length %zu\n", map.size,
           chain_length(&map, "alice"));
    map_put_buggy(&map, "alice", 2);
    printf("put alice 2 -> size %zu, chain length %zu\n", map.size,
           chain_length(&map, "alice"));
    int value = 0;
    if (map_get(&map, "alice", &value))
        printf("get alice -> %d, expected 2\n", value);
    else
        puts("get alice -> missing");
    return EXIT_SUCCESS;
}
