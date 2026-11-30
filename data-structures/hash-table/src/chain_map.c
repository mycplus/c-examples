/* chain_map.c - a hash map from C strings to int with separate chaining: a
 * growable array of buckets, each bucket the head of a singly linked list of
 * key/value nodes. The table starts at 8 buckets, doubles when the next insert
 * would push live entries above 3/4 of the buckets, and updates an existing
 * key in place. main() prints the chaining demo the article checks.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic chain_map.c -o chain_map
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ChainNode {
    char              *key;    /* owned copy of the key                */
    int                value;
    struct ChainNode  *next;   /* next node in the same bucket         */
} ChainNode;

typedef struct {
    ChainNode **buckets;       /* heap array of capacity chain heads   */
    size_t      capacity;      /* number of buckets                    */
    size_t      live;          /* keys stored in the table             */
} ChainMap;

/* FNV-1a, 32 bit: cheap, and good enough to spread the demo's short keys. */
static uint32_t chain_hash(const char *key)
{
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)key; *p != '\0'; ++p) {
        hash ^= *p;
        hash *= 16777619u;
    }
    return hash;
}

/* Folds the 32-bit hash into 0 .. capacity - 1. The capacity is a power of
 * two, so the modulo compiles to a mask. */
static size_t chain_index(const ChainMap *map, const char *key)
{
    return (size_t)(chain_hash(key) & (uint32_t)(map->capacity - 1));
}

/* Returns the node holding key, or NULL. */
static ChainNode *chain_find(const ChainMap *map, const char *key)
{
    ChainNode *node = map->buckets[chain_index(map, key)];
    while (node != NULL) {
        if (strcmp(node->key, key) == 0)
            return node;
        node = node->next;
    }
    return NULL;
}

/* Doubles the bucket array and relinks every node at its new index. The node
 * objects and the key copies they own are reused, so nothing is duplicated.
 * Returns false without touching the table if the new array cannot be
 * allocated. */
static bool chain_grow(ChainMap *map)
{
    size_t new_capacity = map->capacity * 2;
    ChainNode **buckets = calloc(new_capacity, sizeof *buckets);
    if (buckets == NULL)
        return false;
    for (size_t i = 0; i < map->capacity; ++i) {
        ChainNode *node = map->buckets[i];
        while (node != NULL) {
            ChainNode *next = node->next;
            size_t index = (size_t)(chain_hash(node->key) &
                                    (uint32_t)(new_capacity - 1));
            node->next = buckets[index];
            buckets[index] = node;
            node = next;
        }
    }
    free(map->buckets);
    map->buckets = buckets;
    map->capacity = new_capacity;
    return true;
}

/* Starts empty with 8 buckets. On allocation failure the map is left empty
 * and safe to free. */
bool chain_init(ChainMap *map)
{
    map->buckets = NULL;
    map->capacity = 0;
    map->live = 0;
    ChainNode **buckets = calloc(8, sizeof *buckets);
    if (buckets == NULL)
        return false;
    map->buckets = buckets;
    map->capacity = 8;
    return true;
}

void chain_free(ChainMap *map)
{
    for (size_t i = 0; i < map->capacity; ++i) {
        ChainNode *node = map->buckets[i];
        while (node != NULL) {
            ChainNode *next = node->next;
            free(node->key);
            free(node);
            node = next;
        }
    }
    free(map->buckets);
    map->buckets = NULL;
    map->capacity = 0;
    map->live = 0;
}

size_t chain_size(const ChainMap *map)
{
    return map->live;
}

size_t chain_capacity(const ChainMap *map)
{
    return map->capacity;
}

/* Inserts or overwrites. A new key is added only after the table has checked
 * that it can stay under a 3/4 load; overwriting never grows. Returns false on
 * allocation failure, leaving the table unchanged. */
bool chain_put(ChainMap *map, const char *key, int value)
{
    ChainNode *node = chain_find(map, key);
    if (node != NULL) {
        node->value = value;
        return true;
    }
    if ((map->live + 1) > (map->capacity * 3) / 4) {
        if (!chain_grow(map))
            return false;
    }
    size_t key_length = strlen(key) + 1;
    char *copy = malloc(key_length);
    if (copy == NULL)
        return false;
    memcpy(copy, key, key_length);
    node = malloc(sizeof *node);
    if (node == NULL) {
        free(copy);
        return false;
    }
    size_t index = chain_index(map, copy);
    node->key = copy;
    node->value = value;
    node->next = map->buckets[index];
    map->buckets[index] = node;
    map->live++;
    return true;
}

/* Returns false for a missing key, and leaves *out untouched. out may be
 * NULL when only the presence of the key matters. */
bool chain_get(const ChainMap *map, const char *key, int *out)
{
    ChainNode *node = chain_find(map, key);
    if (node == NULL)
        return false;
    if (out != NULL)
        *out = node->value;
    return true;
}

bool chain_contains(const ChainMap *map, const char *key)
{
    return chain_find(map, key) != NULL;
}

/* Unlinks and frees the node. Returns false for a missing key. */
bool chain_remove(ChainMap *map, const char *key)
{
    ChainNode **link = &map->buckets[chain_index(map, key)];
    while (*link != NULL) {
        ChainNode *node = *link;
        if (strcmp(node->key, key) == 0) {
            *link = node->next;
            free(node->key);
            free(node);
            map->live--;
            return true;
        }
        link = &node->next;
    }
    return false;
}

static void demo_put(ChainMap *map, const char *key, int value)
{
    if (!chain_put(map, key, value)) {
        fputs("out of memory\n", stderr);
        chain_free(map);
        exit(EXIT_FAILURE);
    }
}

int main(void)
{
    ChainMap map;
    if (!chain_init(&map)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    puts("chaining hash table");
    demo_put(&map, "alice", 1);
    demo_put(&map, "bob", 2);
    demo_put(&map, "carol", 3);
    demo_put(&map, "dave", 4);
    demo_put(&map, "eve", 5);
    printf("put alice 1, bob 2, carol 3, dave 4, eve 5 -> size %zu\n",
           chain_size(&map));

    int value = 0;
    if (chain_get(&map, "bob", &value))
        printf("get bob -> %d\n", value);
    if (!chain_get(&map, "frank", &value))
        puts("get frank -> missing");

    demo_put(&map, "bob", 20);
    printf("put bob 20 -> size %zu\n", chain_size(&map));
    if (chain_get(&map, "bob", &value))
        printf("get bob -> %d\n", value);

    /* Separate statements: printf's argument order is unspecified, and the
     * size must be read after the removal. */
    bool removed = chain_remove(&map, "carol");
    printf("remove carol -> %s, size %zu\n",
           removed ? "true" : "false", chain_size(&map));
    if (!chain_get(&map, "carol", &value))
        puts("get carol -> missing");

    char key[16];
    for (int i = 0; i < 100; ++i) {
        snprintf(key, sizeof key, "key%d", i);
        demo_put(&map, key, i);
    }
    printf("put key0 to key99 -> size %zu, capacity %zu\n",
           chain_size(&map), chain_capacity(&map));

    if (chain_get(&map, "key42", &value))
        printf("get key42 -> %d\n", value);
    if (!chain_get(&map, "key142", &value))
        puts("get key142 -> missing");

    chain_free(&map);
    return EXIT_SUCCESS;
}
