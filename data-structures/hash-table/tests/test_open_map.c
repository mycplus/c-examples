/* Tests for src/open_map.c: differential tests against a plain-array model,
 * the growth threshold, tombstone probe continuity and reuse, rehashing that
 * drops tombstones, and a long remove and reinsert churn. The source file is
 * included with main() renamed, so the tests exercise the same file the
 * article shows. */
#define main open_map_demo_main
#include "../src/open_map.c"
#undef main

#include <limits.h>

enum { DOMAIN = 402, OPS = 200000, CHURN = 100000 };

static int failures = 0;
static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* Small deterministic generator so every platform sees the same sequence. */
static unsigned long long rng_state = 88172645463325252ULL;
static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

/* Keys cover a small domain plus INT_MIN and INT_MAX, so removals of absent
 * keys and duplicate updates happen constantly. */
static int random_key(unsigned long long r)
{
    if (r % 997 == 0)
        return INT_MIN;
    if (r % 991 == 0)
        return INT_MAX;
    return (int)(r % 400) - 200;
}

/* Values include INT_MIN, INT_MAX, 0 and small repeated values. */
static int random_value(unsigned long long r)
{
    if (r % 17 == 0)
        return INT_MIN;
    if (r % 19 == 0)
        return INT_MAX;
    if (r % 23 == 0)
        return 0;
    if (r % 5 == 0)
        return (int)(r % 7) - 3;
    return (int)(r >> 33);
}

typedef struct {
    int  key;
    int  value;
    bool live;
} ModelEntry;

static ModelEntry model[DOMAIN];
static size_t model_live = 0;

static ModelEntry *model_find(int key)
{
    for (size_t i = 0; i < DOMAIN; ++i)
        if (model[i].live && model[i].key == key)
            return &model[i];
    return NULL;
}

/* The model's put: updates a live key in place, otherwise takes the first
 * unused row. The key domain is DOMAIN, so a row is always free. */
static ModelEntry *model_put(int key)
{
    ModelEntry *entry = model_find(key);
    if (entry != NULL)
        return entry;
    for (size_t i = 0; i < DOMAIN; ++i) {
        if (!model[i].live) {
            entry = &model[i];
            entry->key = key;
            entry->live = true;
            model_live++;
            return entry;
        }
    }
    return NULL;
}

static void reset_model(void)
{
    for (size_t i = 0; i < DOMAIN; ++i)
        model[i].live = false;
    model_live = 0;
}

static void test_empty(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    CHECK(open_capacity(&map) == 8);
    CHECK(open_size(&map) == 0);
    int out = 12345;
    CHECK(!open_get(&map, 7, &out));
    CHECK(out == 12345);                   /* untouched on failure */
    CHECK(!open_get(&map, 7, NULL));
    CHECK(!open_contains(&map, 7));
    CHECK(!open_remove(&map, 7));
    CHECK(open_size(&map) == 0);
    CHECK(open_put(&map, INT_MIN, INT_MAX));
    CHECK(open_put(&map, INT_MAX, INT_MIN));
    CHECK(open_size(&map) == 2);
    CHECK(open_get(&map, INT_MIN, &out) && out == INT_MAX);
    CHECK(open_get(&map, INT_MAX, &out) && out == INT_MIN);
    CHECK(open_remove(&map, INT_MIN));
    CHECK(!open_contains(&map, INT_MIN));
    CHECK(open_contains(&map, INT_MAX));
    open_free(&map);
}

/* The map holds 6 keys in 8 slots, updates do not grow it, and the 7th new
 * key doubles it to 16. */
static void test_growth_threshold(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    int expected[7];
    for (int i = 0; i < 6; ++i) {
        CHECK(open_put(&map, i, i));
        expected[i] = i;
    }
    CHECK(open_capacity(&map) == 8);
    for (int i = 0; i < 100; ++i) {        /* updates never grow */
        int key = i % 6;
        CHECK(open_put(&map, key, i));
        expected[key] = i;
    }
    CHECK(open_capacity(&map) == 8);
    CHECK(open_size(&map) == 6);
    CHECK(open_put(&map, 6, 6));
    expected[6] = 6;
    CHECK(open_capacity(&map) == 16);
    CHECK(open_size(&map) == 7);
    for (int i = 0; i < 7; ++i) {
        int out = 0;
        CHECK(open_get(&map, i, &out));
        CHECK(out == expected[i]);
    }
    open_free(&map);
}

/* Delete an earlier key in the same probe run and the later key must still be
 * found: probing continues past a tombstone and stops only at an empty slot. */
static void test_tombstone_probe(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    int first = -1;
    int second = -1;
    size_t first_start = 0;
    for (int candidate = 0; candidate < 100000 && second < 0; ++candidate) {
        size_t start = open_start(&map, candidate);
        if (first < 0) {
            first = candidate;
            first_start = start;
        } else if (start == first_start) {
            second = candidate;
        }
    }
    CHECK(first >= 0 && second >= 0);
    CHECK(open_put(&map, first, 1));
    CHECK(open_put(&map, second, 2));
    CHECK(open_remove(&map, first));
    CHECK(map.tombstones == 1);
    int out = 0;
    CHECK(open_get(&map, second, &out));
    CHECK(out == 2);
    CHECK(open_size(&map) == 1);
    open_free(&map);
}

/* A new key whose probe starts at a tombstone reuses that slot. */
static void test_tombstone_reuse(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    CHECK(open_put(&map, 3, 30));
    size_t slot = 0;
    CHECK(open_find(&map, 3, &slot));
    CHECK(open_remove(&map, 3));
    CHECK(map.tombstones == 1);
    int candidate = -1;
    for (int c = 100; c < 100000 && candidate < 0; ++c) {
        if (open_contains(&map, c))
            continue;
        if (open_start(&map, c) == slot)
            candidate = c;
    }
    CHECK(candidate >= 0);
    CHECK(open_put(&map, candidate, 7));
    CHECK(map.tombstones == 0);            /* the tombstone was reused */
    CHECK(open_size(&map) == 1);
    int out = 0;
    CHECK(open_get(&map, candidate, &out));
    CHECK(out == 7);
    CHECK(!open_contains(&map, 3));
    open_free(&map);
}

/* Tombstones count toward the 3/4 threshold. With 5 live entries and one
 * tombstone in 8 slots, a new key would make 7 > 6, so the table is rebuilt
 * at the same size and the tombstone is dropped; the next new key pushes the
 * live count to 7 and doubles the table. */
static void test_tombstones_count_toward_load(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    for (int i = 0; i < 6; ++i)
        CHECK(open_put(&map, i, i));
    CHECK(open_capacity(&map) == 8);
    CHECK(open_remove(&map, 0));
    CHECK(map.tombstones == 1);

    CHECK(open_put(&map, 123, 123));       /* 5 + 1 tombstone + 1 = 7 > 6 */
    CHECK(open_capacity(&map) == 8);       /* rebuilt in place, not doubled */
    CHECK(map.tombstones == 0);
    CHECK(open_size(&map) == 6);

    CHECK(open_put(&map, 456, 456));       /* live + 1 = 7 > 6: doubles */
    CHECK(open_capacity(&map) == 16);
    CHECK(map.tombstones == 0);
    CHECK(open_size(&map) == 7);
    for (int i = 1; i < 6; ++i) {
        int out = 0;
        CHECK(open_get(&map, i, &out));
        CHECK(out == i);
    }
    CHECK(!open_contains(&map, 0));
    open_free(&map);
}

/* Removing one key and inserting a different one, 10,000 times at a fixed
 * live count, must not let tombstones eat the empty slots: live entries plus
 * tombstones stay at or under 3/4, so every miss still ends at an empty slot. */
static void test_churn_keeps_empty_slots(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    for (int i = 0; i < 5; ++i)
        CHECK(open_put(&map, i, i));
    for (int i = 5; i < 10005; ++i) {
        CHECK(open_remove(&map, i - 5));
        CHECK(open_put(&map, i, i));
        CHECK((map.live + map.tombstones) * 4 <= map.capacity * 3);
    }
    CHECK(open_capacity(&map) == 8);
    CHECK(open_size(&map) == 5);
    for (int i = 10000; i < 10005; ++i)
        CHECK(open_contains(&map, i));
    CHECK(!open_contains(&map, 0));
    open_free(&map);
}

/* 200,000 random puts, gets and removes checked against a live model. */
static void test_differential(void)
{
    reset_model();
    OpenMap map;
    CHECK(open_init(&map));
    int resizes = 0;
    size_t previous = open_capacity(&map);

    for (int step = 0; step < OPS; ++step) {
        unsigned long long r = next_rand();
        int key = random_key(r);
        unsigned action = (unsigned)((r >> 40) % 10);
        if (action < 5) {                   /* put, 50 percent */
            ModelEntry *entry = model_put(key);
            CHECK(entry != NULL);
            if (entry == NULL)
                break;
            int value = random_value(r);
            entry->value = value;
            CHECK(open_put(&map, key, value));
        } else if (action < 8) {            /* get, 30 percent */
            ModelEntry *entry = model_find(key);
            int out = 12345;
            bool got = open_get(&map, key, &out);
            CHECK(got == (entry != NULL));
            if (entry != NULL)
                CHECK(out == entry->value);
            else
                CHECK(out == 12345);
            CHECK(open_contains(&map, key) == (entry != NULL));
        } else {                            /* remove, 20 percent */
            ModelEntry *entry = model_find(key);
            bool removed = open_remove(&map, key);
            CHECK(removed == (entry != NULL));
            if (entry != NULL) {
                entry->live = false;
                model_live--;
            }
        }
        if (open_capacity(&map) != previous) {
            resizes++;
            previous = open_capacity(&map);
        }
        CHECK(open_size(&map) == model_live);
        CHECK(open_size(&map) * 4 <= open_capacity(&map) * 3);
        CHECK((map.live + map.tombstones) * 4 <= map.capacity * 3);
    }
    CHECK(resizes >= 5);

    /* Every value ever put and not removed is still found. */
    for (size_t i = 0; i < DOMAIN; ++i) {
        if (!model[i].live)
            continue;
        int out = 0;
        CHECK(open_contains(&map, model[i].key));
        CHECK(open_get(&map, model[i].key, &out));
        CHECK(out == model[i].value);
    }
    int out = 12345;
    CHECK(!open_get(&map, 424242, &out));
    CHECK(out == 12345);
    open_free(&map);
}

/* 100,000 remove and reinsert cycles keep the size and the values exact; the
 * fill from an empty map forces at least five resizes and keeps tombstones
 * coming and going. */
static void test_churn(void)
{
    OpenMap map;
    CHECK(open_init(&map));
    int resizes = 0;
    size_t previous = open_capacity(&map);
    for (int i = 0; i < 400; ++i) {
        CHECK(open_put(&map, i, i));
        if (open_capacity(&map) != previous) {
            resizes++;
            previous = open_capacity(&map);
        }
    }
    CHECK(resizes >= 5);
    CHECK(open_size(&map) == 400);

    for (int round = 0; round < CHURN; ++round) {
        int key = round % 400;
        CHECK(open_remove(&map, key));
        CHECK(open_remove(&map, key) == false);  /* already removed */
        CHECK(!open_contains(&map, key));
        CHECK(open_put(&map, key, -key));
        int out = 0;
        CHECK(open_get(&map, key, &out));
        CHECK(out == -key);
        CHECK(open_size(&map) == 400);
        CHECK((map.live + map.tombstones) * 4 <= map.capacity * 3);
    }
    for (int i = 0; i < 400; ++i) {
        int out = 0;
        CHECK(open_get(&map, i, &out));
        CHECK(out == -i);
    }
    CHECK(open_size(&map) * 4 <= open_capacity(&map) * 3);
    open_free(&map);
}

int main(void)
{
    test_empty();
    test_growth_threshold();
    test_tombstone_probe();
    test_tombstone_reuse();
    test_tombstones_count_toward_load();
    test_churn_keeps_empty_slots();
    test_differential();
    test_churn();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("open_map: all tests passed");
    return EXIT_SUCCESS;
}
