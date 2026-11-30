/* clear_on_delete.c - the bug: a deletion that marks the slot empty instead of
 * leaving a tombstone. Keys 3, 11 and 19 all start their probe at slot 3, so
 * clearing slot 4 cuts the run that leads to 19 and later lookups miss it.
 * The hash is the simplified key % 8, so the collision is visible on purpose.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic clear_on_delete.c
 *        -o clear_on_delete
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 8, EMPTY = 0, OCCUPIED = 1 };

typedef struct {
    int  keys[CAPACITY];
    int  states[CAPACITY];
    int  live;
} ProbeMap;

static size_t slot_for(int key)
{
    return (size_t)(key % CAPACITY);
}

static void map_init(ProbeMap *map)
{
    for (size_t i = 0; i < (size_t)CAPACITY; ++i) {
        map->keys[i] = 0;
        map->states[i] = EMPTY;
    }
    map->live = 0;
}

static void map_put(ProbeMap *map, int key)
{
    size_t index = slot_for(key);
    while (map->states[index] == OCCUPIED)
        index = (index + 1) % (size_t)CAPACITY;
    map->keys[index] = key;
    map->states[index] = OCCUPIED;
    map->live++;
}

/* The bug: the slot is cleared, not tombstoned, so a probe run stops here. */
static void map_remove_clearing(ProbeMap *map, int key)
{
    size_t index = slot_for(key);
    while (map->states[index] == OCCUPIED) {
        if (map->keys[index] == key) {
            map->states[index] = EMPTY;
            map->live--;
            return;
        }
        index = (size_t)((index + 1) % (size_t)CAPACITY);
    }
}

/* Correct probing: stop only at a slot that was never occupied since the last
 * rehash. A cleared slot looks the same as one, which is the failure. */
static bool map_get(const ProbeMap *map, int key, int *out)
{
    size_t index = slot_for(key);
    while (map->states[index] == OCCUPIED) {
        if (map->keys[index] == key) {
            *out = map->keys[index];
            return true;
        }
        index = (size_t)((index + 1) % (size_t)CAPACITY);
    }
    return false;
}

int main(void)
{
    ProbeMap map;
    map_init(&map);
    map_put(&map, 3);
    map_put(&map, 11);
    map_put(&map, 19);
    printf("clear_on_delete: clearing a deleted slot cuts the probe run\n");
    printf("insert 3, 11, 19 -> slots 3, 4, 5\n");
    map_remove_clearing(&map, 11);
    printf("remove 11 -> true\n");
    int out = 0;
    if (map_get(&map, 19, &out))
        printf("get 19 -> %d\n", out);
    else
        printf("get 19 -> missing, because slot 4 is now empty\n");
    return EXIT_SUCCESS;
}
