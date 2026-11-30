/* stale_rehash.c - the bug: growing the bucket array copies each node to
 * new_table[old_bucket] instead of new_table[hash(key) % new_capacity]. The
 * nodes keep their bucket index, so once the array doubles half of the lookup
 * positions are stale and lookups for keys in the wrong half fail.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic stale_rehash.c
 *        -o stale_rehash
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int         key;
    int         value;
    struct Node *next;
} Node;

typedef struct {
    Node  **buckets;
    size_t  capacity;
    size_t  live;
} ChainMap;

/* The simplified integer hash: the key modulo the bucket count. */
static size_t bucket_for(const ChainMap *map, int key)
{
    return (size_t)((unsigned)key % map->capacity);
}

static bool map_init(ChainMap *map, size_t capacity)
{
    map->buckets = calloc(capacity, sizeof *map->buckets);
    if (map->buckets == NULL)
        return false;
    map->capacity = capacity;
    map->live = 0;
    return true;
}

static void map_free(ChainMap *map)
{
    for (size_t i = 0; i < map->capacity; ++i) {
        Node *node = map->buckets[i];
        while (node != NULL) {
            Node *next = node->next;
            free(node);
            node = next;
        }
    }
    free(map->buckets);
    map->buckets = NULL;
    map->capacity = 0;
    map->live = 0;
}

/* The bug: the old bucket index is kept, not the new hash position. */
static bool map_grow_stale(ChainMap *map)
{
    size_t new_capacity = map->capacity * 2;
    Node **buckets = calloc(new_capacity, sizeof *buckets);
    if (buckets == NULL)
        return false;
    for (size_t i = 0; i < map->capacity; ++i) {
        Node *node = map->buckets[i];
        while (node != NULL) {
            Node *next = node->next;
            node->next = buckets[i];   /* stale: should be new hash slot */
            buckets[i] = node;
            node = next;
        }
    }
    free(map->buckets);
    map->buckets = buckets;
    map->capacity = new_capacity;
    return true;
}

static bool map_put(ChainMap *map, int key, int value)
{
    size_t bucket = bucket_for(map, key);
    for (Node *node = map->buckets[bucket]; node != NULL; node = node->next) {
        if (node->key == key) {
            node->value = value;
            return true;
        }
    }
    if ((map->live + 1) > (map->capacity * 3) / 4 && !map_grow_stale(map))
        return false;
    bucket = bucket_for(map, key);      /* correct after the growth */
    Node *node = malloc(sizeof *node);
    if (node == NULL)
        return false;
    node->key = key;
    node->value = value;
    node->next = map->buckets[bucket];
    map->buckets[bucket] = node;
    map->live++;
    return true;
}

static bool map_get(const ChainMap *map, int key, int *out)
{
    for (const Node *node = map->buckets[bucket_for(map, key)]; node != NULL;
         node = node->next) {
        if (node->key == key) {
            *out = node->value;
            return true;
        }
    }
    return false;
}

int main(void)
{
    ChainMap map;
    if (!map_init(&map, 4)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    printf("stale_rehash: growth keeps each key at its old bucket index\n");
    map_put(&map, 10, 10);              /* old bucket 2 */
    map_put(&map, 20, 20);              /* old bucket 0 */
    map_put(&map, 30, 30);              /* old bucket 2 */
    map_put(&map, 40, 40);              /* live + 1 = 4 > 3: grows to 8 */
    printf("grow from 4 to 8 buckets -> size %zu, capacity %zu\n",
           map.live, map.capacity);
    int out = 0;
    if (map_get(&map, 10, &out))
        printf("get 10 -> %d\n", out);
    if (map_get(&map, 30, &out))
        printf("get 30 -> %d\n", out);
    else
        printf("get 30 -> missing, though it is stored in old bucket 2\n");
    map_free(&map);
    return EXIT_SUCCESS;
}
