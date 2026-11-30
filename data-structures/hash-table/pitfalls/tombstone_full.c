/* tombstone_full.c - the bug: an insert that treats tombstones as occupied can
 * only use slots that were never used. Five keys are inserted and deleted, so
 * five tombstones sit in eight slots; three more keys find the three empty
 * slots, and the next insert reports the table full with three live keys and
 * five tombstones.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic tombstone_full.c
 *        -o tombstone_full
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 8, EMPTY = 0, OCCUPIED = 1, TOMBSTONE = 2 };

typedef struct {
    int keys[CAPACITY];
    int states[CAPACITY];
    int live;
    int tombstones;
    int empty;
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
    map->tombstones = 0;
    map->empty = CAPACITY;
}

/* Correct insertion for a key that is not present: the first slot that is not
 * occupied, tombstone or empty, takes the key and the tombstone is reused. */
static bool map_put(ProbeMap *map, int key)
{
    size_t index = slot_for(key);
    for (size_t step = 0; step < (size_t)CAPACITY; ++step) {
        if (map->states[index] == OCCUPIED && map->keys[index] == key)
            return true;
        if (map->states[index] != OCCUPIED) {
            if (map->states[index] == TOMBSTONE) {
                map->tombstones--;
            } else {
                map->empty--;
            }
            map->states[index] = OCCUPIED;
            map->keys[index] = key;
            map->live++;
            return true;
        }
        index = (index + 1) % (size_t)CAPACITY;
    }
    return false;
}

/* The bug: tombstones count as occupied, so they are never reused. */
static bool map_put_ignoring_tombstones(ProbeMap *map, int key)
{
    size_t index = slot_for(key);
    for (size_t step = 0; step < (size_t)CAPACITY; ++step) {
        if (map->states[index] == OCCUPIED && map->keys[index] == key)
            return true;
        if (map->states[index] == EMPTY) {
            map->states[index] = OCCUPIED;
            map->keys[index] = key;
            map->empty--;
            map->live++;
            return true;
        }
        index = (index + 1) % (size_t)CAPACITY;
    }
    return false;                      /* no empty slot left: "full"      */
}

static bool map_remove(ProbeMap *map, int key)
{
    size_t index = slot_for(key);
    for (size_t step = 0; step < (size_t)CAPACITY; ++step) {
        if (map->states[index] == OCCUPIED && map->keys[index] == key) {
            map->states[index] = TOMBSTONE;
            map->live--;
            map->tombstones++;
            return true;
        }
        if (map->states[index] == EMPTY)
            return false;
        index = (index + 1) % (size_t)CAPACITY;
    }
    return false;
}

static void print_state(const char *label, const ProbeMap *map)
{
    printf("%s -> live %d, tombstones %d, empty %d\n",
           label, map->live, map->tombstones, map->empty);
}

int main(void)
{
    ProbeMap map;
    map_init(&map);
    printf("tombstone_full: inserts skip tombstones, so deletion space is lost\n");
    for (int key = 0; key < 5; ++key)
        map_put(&map, key);
    for (int key = 0; key < 5; ++key)
        map_remove(&map, key);
    print_state("delete all 5 keys", &map);
    for (int key = 8; key < 11; ++key)
        map_put_ignoring_tombstones(&map, key);
    print_state("insert 8, 9, 10", &map);
    bool inserted = map_put_ignoring_tombstones(&map, 11);
    printf("insert 11 -> full %s, live %d, tombstones %d\n",
           inserted ? "false" : "true", map.live, map.tombstones);
    return EXIT_SUCCESS;
}
