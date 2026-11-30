/* Tests for src/chain_map.c: differential tests against a plain-array model,
 * the growth threshold, updates that must not grow, and a long remove and
 * reinsert churn. The source file is included with main() renamed, so the
 * tests exercise the same file the article shows. */
#define main chain_map_demo_main
#include "../src/chain_map.c"
#undef main

#include <limits.h>

enum { DOMAIN = 400, OPS = 200000, CHURN = 100000 };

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
    char key[16];
    int  value;
    bool live;
} ModelEntry;

static ModelEntry model[DOMAIN];
static size_t model_live = 0;

static ModelEntry *model_find(const char *key)
{
    for (size_t i = 0; i < DOMAIN; ++i)
        if (model[i].live && strcmp(model[i].key, key) == 0)
            return &model[i];
    return NULL;
}

/* The model's put: updates a live key in place, otherwise takes the first
 * unused row. The key domain is DOMAIN, so a row is always free. */
static ModelEntry *model_put(const char *key)
{
    ModelEntry *entry = model_find(key);
    if (entry != NULL)
        return entry;
    for (size_t i = 0; i < DOMAIN; ++i) {
        if (!model[i].live) {
            entry = &model[i];
            snprintf(entry->key, sizeof entry->key, "%s", key);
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

static void make_key(char key[16], int n)
{
    snprintf(key, 16, "k%d", n);
}

static void test_empty(void)
{
    ChainMap map;
    CHECK(chain_init(&map));
    CHECK(chain_capacity(&map) == 8);
    CHECK(chain_size(&map) == 0);
    int out = 12345;
    CHECK(!chain_get(&map, "missing", &out));
    CHECK(out == 12345);                   /* untouched on failure */
    CHECK(!chain_get(&map, "missing", NULL));
    CHECK(!chain_contains(&map, "missing"));
    CHECK(!chain_remove(&map, "missing"));
    CHECK(chain_size(&map) == 0);
    chain_free(&map);
}

/* The table holds 6 keys in 8 buckets, updates do not grow it, and the 7th
 * new key doubles it to 16. */
static void test_growth_threshold(void)
{
    ChainMap map;
    CHECK(chain_init(&map));
    char key[16];
    int expected[7];
    for (int i = 0; i < 6; ++i) {
        make_key(key, i);
        CHECK(chain_put(&map, key, i));
        expected[i] = i;
    }
    CHECK(chain_capacity(&map) == 8);
    for (int i = 0; i < 100; ++i) {        /* updates never grow */
        int n = i % 6;
        make_key(key, n);
        CHECK(chain_put(&map, key, i));
        expected[n] = i;
    }
    CHECK(chain_capacity(&map) == 8);
    CHECK(chain_size(&map) == 6);
    make_key(key, 6);
    CHECK(chain_put(&map, key, 6));
    CHECK(chain_capacity(&map) == 16);
    CHECK(chain_size(&map) == 7);
    expected[6] = 6;
    for (int i = 0; i < 7; ++i) {
        make_key(key, i);
        int out = 0;
        CHECK(chain_get(&map, key, &out));
        CHECK(out == expected[i]);
    }
    chain_free(&map);
}

/* 200,000 random puts, gets and removes checked against a live model. */
static void test_differential(void)
{
    reset_model();
    ChainMap map;
    CHECK(chain_init(&map));
    char keys[DOMAIN][16];
    for (int i = 0; i < DOMAIN; ++i)
        make_key(keys[i], i);

    for (int step = 0; step < OPS; ++step) {
        unsigned long long r = next_rand();
        const char *key = keys[r % DOMAIN];
        unsigned action = (unsigned)((r >> 40) % 10);
        if (action < 5) {                   /* put, 50 percent */
            ModelEntry *entry = model_put(key);
            CHECK(entry != NULL);
            if (entry == NULL)
                break;
            int value = random_value(r);
            entry->value = value;
            CHECK(chain_put(&map, key, value));
        } else if (action < 8) {            /* get, 30 percent */
            ModelEntry *entry = model_find(key);
            int out = 12345;
            bool got = chain_get(&map, key, &out);
            CHECK(got == (entry != NULL));
            if (entry != NULL)
                CHECK(out == entry->value);
            else
                CHECK(out == 12345);
            CHECK(chain_contains(&map, key) == (entry != NULL));
        } else {                            /* remove, 20 percent */
            ModelEntry *entry = model_find(key);
            bool removed = chain_remove(&map, key);
            CHECK(removed == (entry != NULL));
            if (entry != NULL) {
                entry->live = false;
                model_live--;
            }
        }
        CHECK(chain_size(&map) == model_live);
        CHECK(chain_size(&map) * 4 <= chain_capacity(&map) * 3);
    }

    /* Every value ever put and not removed is still found. */
    for (size_t i = 0; i < DOMAIN; ++i) {
        if (!model[i].live)
            continue;
        int out = 0;
        CHECK(chain_contains(&map, model[i].key));
        CHECK(chain_get(&map, model[i].key, &out));
        CHECK(out == model[i].value);
    }
    int out = 12345;
    CHECK(!chain_get(&map, "absent", &out));
    CHECK(out == 12345);
    chain_free(&map);
}

/* 100,000 remove and reinsert cycles keep the size and the values exact, and
 * the fill from an empty table forces at least five resizes. */
static void test_churn(void)
{
    ChainMap map;
    CHECK(chain_init(&map));
    int resizes = 0;
    size_t previous = chain_capacity(&map);
    char key[16];
    for (int i = 0; i < DOMAIN; ++i) {
        make_key(key, i);
        CHECK(chain_put(&map, key, i));
        if (chain_capacity(&map) != previous) {
            resizes++;
            previous = chain_capacity(&map);
        }
    }
    CHECK(resizes >= 5);
    CHECK(chain_size(&map) == (size_t)DOMAIN);

    for (int round = 0; round < CHURN; ++round) {
        int n = round % DOMAIN;
        make_key(key, n);
        CHECK(chain_remove(&map, key));
        CHECK(!chain_contains(&map, key));
        CHECK(chain_put(&map, key, -n));
        int out = 0;
        CHECK(chain_get(&map, key, &out));
        CHECK(out == -n);
        CHECK(chain_size(&map) == (size_t)DOMAIN);
    }
    for (int i = 0; i < DOMAIN; ++i) {
        make_key(key, i);
        int out = 0;
        CHECK(chain_get(&map, key, &out));
        CHECK(out == -i);
    }
    CHECK(chain_size(&map) * 4 <= chain_capacity(&map) * 3);
    chain_free(&map);
}

int main(void)
{
    test_empty();
    test_growth_threshold();
    test_differential();
    test_churn();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("chain_map: all tests passed");
    return EXIT_SUCCESS;
}
