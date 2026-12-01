/* open_map.c - a hash map from int to int with open addressing: one array of
 * slots, linear probing, and a tombstone marker so a removal does not cut the
 * probe chain of a later key. The table starts at 8 slots, doubles when the
 * next insert would push live entries above 3/4 of the slots, rebuilds at the
 * same size when live entries plus tombstones would pass 3/4, and rehashing
 * drops every tombstone. main() prints the open_addressing demo the article
 * checks.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic open_map.c -o open_map
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
    SLOT_EMPTY = 0,     /* never used since the last rehash            */
    SLOT_OCCUPIED = 1,  /* holds a live key                           */
    SLOT_TOMBSTONE = 2  /* held a key that was removed                */
} SlotState;

typedef struct {
    int          *keys;      /* key of an occupied slot               */
    int          *values;    /* value of an occupied slot             */
    unsigned char *states;   /* one SlotState per slot                */
    size_t        capacity;  /* number of slots                       */
    size_t        live;      /* occupied slots                        */
    size_t        tombstones;/* tombstone slots                       */
} OpenMap;

/* splitmix64's finalizer, truncated to 32 bits: a fixed mixing hash that
 * spreads consecutive or patterned integer keys. */
static uint32_t open_hash(int key)
{
    uint64_t x = (uint64_t)(uint32_t)key + 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x = x ^ (x >> 31);
    return (uint32_t)x;
}

static size_t open_start(const OpenMap *map, int key)
{
    return (size_t)(open_hash(key) % (uint32_t)map->capacity);
}

/* Searches for key. Returns true and writes the slot index to *slot when the
 * key is present. Stops only at an empty slot, as linear probing requires.
 * The loop runs at most capacity steps, so a corrupted table cannot hang. */
static bool open_find(const OpenMap *map, int key, size_t *slot)
{
    size_t start = open_start(map, key);
    for (size_t step = 0; step < map->capacity; ++step) {
        size_t index = (start + step) % map->capacity;
        if (map->states[index] == SLOT_EMPTY)
            return false;
        if (map->states[index] == SLOT_OCCUPIED && map->keys[index] == key) {
            *slot = index;
            return true;
        }
    }
    return false;
}

/* Writes key/value into the first slot that is not occupied, which is the
 * first tombstone met (reuse) or the first empty slot. The table always has
 * one of the two while live < capacity. */
static bool open_place(OpenMap *map, int key, int value)
{
    size_t start = open_start(map, key);
    for (size_t step = 0; step < map->capacity; ++step) {
        size_t index = (start + step) % map->capacity;
        if (map->states[index] != SLOT_OCCUPIED) {
            if (map->states[index] == SLOT_TOMBSTONE)
                map->tombstones--;
            map->states[index] = SLOT_OCCUPIED;
            map->keys[index] = key;
            map->values[index] = value;
            return true;
        }
    }
    return false;
}

/* Rebuilds the table at new_capacity (the same capacity or double) and
 * reinserts every live entry, which drops every tombstone. Returns false
 * without touching the table if the new arrays cannot be allocated. */
static bool open_rehash(OpenMap *map, size_t new_capacity)
{
    int *keys = malloc(new_capacity * sizeof *keys);
    int *values = malloc(new_capacity * sizeof *values);
    unsigned char *states = calloc(new_capacity, sizeof *states);
    if (keys == NULL || values == NULL || states == NULL) {
        free(keys);
        free(values);
        free(states);
        return false;
    }
    for (size_t i = 0; i < map->capacity; ++i) {
        if (map->states[i] != SLOT_OCCUPIED)
            continue;
        size_t index = (size_t)(open_hash(map->keys[i]) %
                                (uint32_t)new_capacity);
        while (states[index] != SLOT_EMPTY)
            index = (index + 1) % new_capacity;
        states[index] = SLOT_OCCUPIED;
        keys[index] = map->keys[i];
        values[index] = map->values[i];
    }
    free(map->keys);
    free(map->values);
    free(map->states);
    map->keys = keys;
    map->values = values;
    map->states = states;
    map->capacity = new_capacity;
    map->tombstones = 0;
    return true;
}

/* Starts empty with 8 slots. Returns false on allocation failure. */
bool open_init(OpenMap *map)
{
    map->keys = NULL;
    map->values = NULL;
    map->states = NULL;
    map->capacity = 0;
    map->live = 0;
    map->tombstones = 0;
    int *keys = malloc(8 * sizeof *keys);
    int *values = malloc(8 * sizeof *values);
    unsigned char *states = calloc(8, sizeof *states);
    if (keys == NULL || values == NULL || states == NULL) {
        free(keys);
        free(values);
        free(states);
        return false;
    }
    map->keys = keys;
    map->values = values;
    map->states = states;
    map->capacity = 8;
    return true;
}

void open_free(OpenMap *map)
{
    free(map->keys);
    free(map->values);
    free(map->states);
    map->keys = NULL;
    map->values = NULL;
    map->states = NULL;
    map->capacity = 0;
    map->live = 0;
    map->tombstones = 0;
}

size_t open_size(const OpenMap *map)
{
    return map->live;
}

size_t open_capacity(const OpenMap *map)
{
    return map->capacity;
}

/* Inserts or overwrites. A new key is added only after the table has checked
 * that it can stay under a 3/4 load; overwriting never grows. Returns false on
 * allocation failure, leaving the map unchanged. */
bool open_put(OpenMap *map, int key, int value)
{
    size_t slot = 0;
    if (open_find(map, key, &slot)) {
        map->values[slot] = value;
        return true;
    }
    /* Tombstones count toward the 3/4 threshold, or churn could leave no empty
     * slot and every miss would walk the whole table. Double when the live
     * entries need it; otherwise rebuild at the same size to drop tombstones. */
    size_t limit = (map->capacity * 3) / 4;
    if (map->live + 1 > limit) {
        if (!open_rehash(map, map->capacity * 2))
            return false;
    } else if (map->live + map->tombstones + 1 > limit) {
        if (!open_rehash(map, map->capacity))
            return false;
    }
    if (!open_place(map, key, value))
        return false;
    map->live++;
    return true;
}

/* Returns false for a missing key, and leaves *out untouched. out may be
 * NULL when only the presence of the key matters. */
bool open_get(const OpenMap *map, int key, int *out)
{
    size_t slot = 0;
    if (!open_find(map, key, &slot))
        return false;
    if (out != NULL)
        *out = map->values[slot];
    return true;
}

bool open_contains(const OpenMap *map, int key)
{
    size_t slot = 0;
    return open_find(map, key, &slot);
}

/* Marks the slot as a tombstone: the key is gone but probing continues past
 * it. Returns false for a missing key. */
bool open_remove(OpenMap *map, int key)
{
    size_t slot = 0;
    if (!open_find(map, key, &slot))
        return false;
    map->states[slot] = SLOT_TOMBSTONE;
    map->live--;
    map->tombstones++;
    return true;
}

static void demo_put(OpenMap *map, int key, int value)
{
    if (!open_put(map, key, value)) {
        fputs("out of memory\n", stderr);
        open_free(map);
        exit(EXIT_FAILURE);
    }
}

int main(void)
{
    OpenMap map;
    if (!open_init(&map)) {
        fputs("out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    printf("open addressing, linear probing, capacity %zu\n",
           open_capacity(&map));
    demo_put(&map, 3, 3);
    demo_put(&map, 11, 11);
    demo_put(&map, 19, 19);
    demo_put(&map, 4, 4);
    demo_put(&map, 12, 12);
    printf("put 3, 11, 19, 4, 12 -> size %zu\n", open_size(&map));

    int eleven = 0;
    int nineteen = 0;
    if (!open_get(&map, 11, &eleven) || !open_get(&map, 19, &nineteen)) {
        fputs("lookup of a present key failed\n", stderr);
        open_free(&map);
        return EXIT_FAILURE;
    }
    printf("get 11 -> %d, get 19 -> %d\n", eleven, nineteen);

    /* Separate statements: printf's argument order is unspecified, and the
     * size must be read after the removal. */
    bool removed = open_remove(&map, 11);
    printf("remove 11 -> %s, size %zu\n",
           removed ? "true" : "false", open_size(&map));
    if (open_get(&map, 19, &nineteen))
        printf("get 19 -> %d\n", nineteen);
    int value = 0;
    if (!open_get(&map, 11, &value))
        puts("get 11 -> missing");

    demo_put(&map, 27, 27);
    printf("put 27 -> size %zu\n", open_size(&map));

    for (int key = 0; key < 100; ++key)
        demo_put(&map, key, key);
    printf("put 0 to 99 -> size %zu, capacity %zu\n",
           open_size(&map), open_capacity(&map));

    if (open_get(&map, 42, &value))
        printf("get 42 -> %d\n", value);
    if (!open_get(&map, 142, &value))
        puts("get 142 -> missing");

    open_free(&map);
    return EXIT_SUCCESS;
}
