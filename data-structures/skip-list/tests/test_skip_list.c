/* test_skip_list.c - tests for src/skip_list.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_skip_list.c -o
 *        test_skip_list
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The tests cover init and free, empty-list calls, insert, duplicate
 * rejection, contains, erase with the level lowering, min and max, in-order
 * traversal with truncated capacity, the comparison counter, the fixed level
 * generator (a second implementation of the xorshift64 stream checks the
 * generated levels over 200 inserts, and a duplicate must not consume a draw),
 * structural invariants on every level, a random differential run against a
 * boolean model, the demo contract, and free and reuse. Every list is freed,
 * so the tests are LeakSanitizer clean.
 */
#define main skip_list_demo_main
#include "../src/skip_list.c"
#undef main

enum {
    MODEL_KEYS = 200,
    SORTED_KEYS = 1000,
    RANDOM_KEYS = 512,
    RANDOM_OPS = 20000,
    CHECK_EVERY_OPS = 5000
};

#define COUNT(n) ((size_t)(n))

static int failures = 0;

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* A second implementation of the level generator, written from the shared
 * contract rather than taken from the source, so a drift in either copy fails
 * the level test. */
static unsigned long long reference_state;

static unsigned long long reference_next(void)
{
    reference_state ^= reference_state << 13;
    reference_state ^= reference_state >> 7;
    reference_state ^= reference_state << 17;
    return reference_state;
}

static int reference_level(void)
{
    int level = 1;

    while (level < SKIP_LIST_MAX_LEVEL && (reference_next() & 3ULL) == 0)
        ++level;
    return level;
}

/* A small deterministic generator for the random differential test. */
static unsigned long long random_state = 88172645463325252ULL;

static unsigned long long next_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 7;
    random_state ^= random_state << 17;
    return random_state;
}

static unsigned next_below(unsigned bound)
{
    return (unsigned)(next_random() % (unsigned long long)bound);
}

/* The model of the random differential test: one boolean per key. */
static bool model[RANDOM_KEYS];
static size_t model_size;

static void model_reset(void)
{
    int key;

    for (key = 0; key < RANDOM_KEYS; ++key)
        model[key] = false;
    model_size = 0;
}

/* The invariants every list must keep: the bottom chain is sorted and unique,
 * every node's generated level is in 1..32, every forward pointer above a
 * node's level is NULL, the size matches the chain and every level is a sorted
 * subsequence of the bottom chain. */
static void check_structure_at(SkipList *list, int line)
{
    const SkipNode *node;
    const SkipNode *previous = NULL;
    size_t counted = 0;
    int level;

    check(list->head != NULL, "head is allocated", line);
    check(list->level >= 1 && list->level <= SKIP_LIST_MAX_LEVEL,
          "list level is in 1..32", line);
    if (list->size == 0) {
        check(list->head->forward[0] == NULL, "empty list has no bottom node",
              line);
    } else {
        check(list->head->forward[list->level - 1] != NULL,
              "the top level is not empty", line);
    }
    for (node = list->head->forward[0]; node != NULL; node = node->forward[0]) {
        int unused;

        check((int)node->level >= 1 && (int)node->level <= SKIP_LIST_MAX_LEVEL,
              "node level is in 1..32", line);
        for (unused = (int)node->level; unused < SKIP_LIST_MAX_LEVEL; ++unused)
            check(node->forward[unused] == NULL,
                  "a forward pointer above the node level is NULL", line);
        if (previous != NULL)
            check(previous->key < node->key, "bottom keys ascend", line);
        previous = node;
        counted++;
    }
    check(counted == list->size, "size matches the bottom chain", line);
    for (level = 0; level < list->level; ++level) {
        const SkipNode *walk;
        const SkipNode *level_previous = NULL;

        for (walk = list->head->forward[level]; walk != NULL;
             walk = walk->forward[level]) {
            check((int)walk->level > level,
                  "a node linked on a level has a higher level", line);
            if (level_previous != NULL)
                check(level_previous->key < walk->key, "level keys ascend",
                      line);
            level_previous = walk;
        }
    }
}

/* min and max must agree with the bottom chain of a non-empty list and both
 * must fail on an empty one. */
static void check_min_max_at(SkipList *list, int line)
{
    const SkipNode *last;
    int min_key = 0;
    int max_key = 0;
    bool has_min = sl_min(list, &min_key);
    bool has_max = sl_max(list, &max_key);
    bool empty = list->head == NULL || list->head->forward[0] == NULL;

    check(has_min == !empty, "min reports emptiness", line);
    check(has_max == !empty, "max reports emptiness", line);
    if (empty)
        return;
    check(min_key == list->head->forward[0]->key, "min is the first key", line);
    last = list->head->forward[0];
    while (last->forward[0] != NULL)
        last = last->forward[0];
    check(max_key == last->key, "max is the last key", line);
}

static void test_init_and_free(void)
{
    SkipList list;
    int key = 0;

    CHECK(sl_init(&list));
    CHECK(sl_size(&list) == COUNT(0));
    CHECK(sl_max_level(&list) == 1);
    CHECK(sl_comparisons(&list) == COUNT(0));
    check_structure_at(&list, __LINE__);
    check_min_max_at(&list, __LINE__);
    CHECK(!sl_contains(&list, 5));
    CHECK(!sl_erase(&list, 5));
    CHECK(sl_inorder(&list, &key, COUNT(1)) == COUNT(0));

    sl_free(&list);
    CHECK(list.head == NULL);
    CHECK(sl_size(&list) == COUNT(0));
    CHECK(sl_max_level(&list) == 0);
    CHECK(!sl_contains(&list, 5));
    CHECK(!sl_insert(&list, 5));
    CHECK(!sl_erase(&list, 5));
    CHECK(sl_inorder(&list, &key, COUNT(1)) == COUNT(0));
    CHECK(!sl_min(&list, &key));
    CHECK(!sl_max(&list, &key));
    sl_free(&list);
    CHECK(list.head == NULL);

    CHECK(sl_init(&list));
    CHECK(sl_max_level(&list) == 1);
    CHECK(sl_insert(&list, 7));
    CHECK(sl_size(&list) == COUNT(1));
    sl_free(&list);
}

static void test_insert_and_search(void)
{
    SkipList list;
    int min_key = 0;
    int max_key = 0;
    int keys[4];

    CHECK(sl_init(&list));
    CHECK(sl_insert(&list, 42));
    CHECK(sl_size(&list) == COUNT(1));
    CHECK(sl_contains(&list, 42));
    CHECK(!sl_contains(&list, 41));
    CHECK(!sl_contains(&list, 43));
    CHECK(sl_min(&list, &min_key));
    CHECK(sl_max(&list, &max_key));
    CHECK(min_key == 42);
    CHECK(max_key == 42);

    CHECK(!sl_insert(&list, 42));
    CHECK(sl_size(&list) == COUNT(1));

    CHECK(sl_insert(&list, 7));
    CHECK(sl_insert(&list, 99));
    CHECK(sl_insert(&list, 60));
    CHECK(sl_size(&list) == COUNT(4));
    CHECK(sl_contains(&list, 7));
    CHECK(sl_contains(&list, 60));
    CHECK(sl_contains(&list, 99));
    CHECK(!sl_contains(&list, 8));
    CHECK(sl_min(&list, &min_key));
    CHECK(sl_max(&list, &max_key));
    CHECK(min_key == 7);
    CHECK(max_key == 99);
    CHECK(sl_inorder(&list, keys, COUNT(4)) == COUNT(4));
    CHECK(keys[0] == 7 && keys[1] == 42 && keys[2] == 60 && keys[3] == 99);
    check_structure_at(&list, __LINE__);
    check_min_max_at(&list, __LINE__);
    sl_free(&list);
}

/* The fixed stream: the first ten inserted keys generate the levels 2, 2 and
 * eight 1s. Inserting ascending keys keeps that order in the bottom chain. */
static void test_first_generated_levels(void)
{
    SkipList list;
    static const int expected[10] = {2, 2, 1, 1, 1, 1, 1, 1, 1, 2};
    const SkipNode *node;
    int index = 0;
    int key;

    CHECK(sl_init(&list));
    for (key = 0; key < 10; ++key)
        CHECK(sl_insert(&list, key));
    for (node = list.head->forward[0]; node != NULL; node = node->forward[0]) {
        if (index < 10)
            CHECK((int)node->level == expected[index]);
        index++;
    }
    CHECK(index == 10);
    CHECK(sl_max_level(&list) == 2);
    sl_free(&list);
}

/* 200 ascending keys, each followed by an attempt to insert a duplicate, and a
 * second copy of the generator as the reference. A duplicate must be rejected
 * without consuming a draw, so the two level sequences stay aligned. */
static void test_generator_reference(void)
{
    SkipList list;
    static int expected[MODEL_KEYS];
    const SkipNode *node;
    int index = 0;
    int key;

    reference_state = SKIP_LIST_SEED;
    CHECK(sl_init(&list));
    for (key = 0; key < MODEL_KEYS; ++key) {
        CHECK(sl_insert(&list, key));
        expected[key] = reference_level();
        if (key > 0)
            CHECK(!sl_insert(&list, key - 1));
    }
    CHECK(sl_size(&list) == COUNT(MODEL_KEYS));
    for (node = list.head->forward[0]; node != NULL; node = node->forward[0]) {
        if (index < MODEL_KEYS)
            CHECK((int)node->level == expected[index]);
        index++;
    }
    CHECK(index == MODEL_KEYS);
    sl_free(&list);
}

/* The comparison counter is reset before a measured phase, counts one key
 * comparison per non-NULL forward pointer the search inspects, and the
 * post-descent equality test is not counted. The counts below are the exact
 * contract of this list shape. */
static void test_comparisons(void)
{
    SkipList list;
    int key;

    CHECK(sl_init(&list));
    CHECK(sl_comparisons(&list) == COUNT(0));
    CHECK(!sl_contains(&list, 5));
    CHECK(sl_comparisons(&list) == COUNT(0));
    for (key = 0; key < 10; ++key)
        CHECK(sl_insert(&list, key));
    sl_reset_comparisons(&list);
    CHECK(sl_comparisons(&list) == COUNT(0));
    CHECK(sl_contains(&list, 5));
    CHECK(sl_comparisons(&list) == COUNT(7));
    sl_reset_comparisons(&list);
    CHECK(!sl_contains(&list, 99));
    CHECK(sl_comparisons(&list) == COUNT(3));
    sl_reset_comparisons(&list);
    CHECK(sl_contains(&list, 0));
    CHECK(sl_comparisons(&list) == COUNT(2));
    sl_free(&list);
}

static void test_inorder_capacity(void)
{
    SkipList list;
    int keys[3];
    int key;

    CHECK(sl_init(&list));
    for (key = 9; key >= 0; --key)
        CHECK(sl_insert(&list, key));
    CHECK(sl_inorder(&list, keys, COUNT(3)) == COUNT(3));
    CHECK(keys[0] == 0 && keys[1] == 1 && keys[2] == 2);
    CHECK(sl_inorder(&list, keys, COUNT(0)) == COUNT(0));
    sl_free(&list);
}

/* Erase every key of a 1,000-key list in a deterministic order: every erase
 * must report true, the key must be gone, the size must drop, and the list
 * must end empty with level 1 and no min or max. */
static void test_erase_all(void)
{
    SkipList list;
    int key;
    size_t expected_size = COUNT(SORTED_KEYS);

    CHECK(sl_init(&list));
    for (key = 0; key < SORTED_KEYS; ++key)
        CHECK(sl_insert(&list, key));
    CHECK(sl_size(&list) == COUNT(SORTED_KEYS));
    for (key = 0; key < SORTED_KEYS; key += 2) {
        CHECK(sl_erase(&list, key));
        CHECK(!sl_contains(&list, key));
        expected_size--;
        CHECK(sl_size(&list) == expected_size);
    }
    for (key = SORTED_KEYS - 1; key > 0; key -= 2) {
        CHECK(sl_erase(&list, key));
        CHECK(!sl_contains(&list, key));
        expected_size--;
        CHECK(sl_size(&list) == expected_size);
    }
    CHECK(!sl_erase(&list, 0));
    CHECK(!sl_erase(&list, SORTED_KEYS));
    CHECK(sl_size(&list) == COUNT(0));
    CHECK(sl_max_level(&list) == 1);
    check_min_max_at(&list, __LINE__);
    CHECK(sl_insert(&list, 123));
    CHECK(sl_size(&list) == COUNT(1));
    CHECK(sl_contains(&list, 123));
    check_structure_at(&list, __LINE__);
    sl_free(&list);
}

/* Erasing the only node on the top levels must lower the list level. The
 * remaining single node keeps its own generated level, so the top level is
 * exactly the node's level. */
static void test_level_lowering(void)
{
    SkipList list;
    int key;

    CHECK(sl_init(&list));
    for (key = 0; key < 40; ++key)
        CHECK(sl_insert(&list, key));
    for (key = 0; key < 40; ++key) {
        CHECK(sl_erase(&list, key));
        check_structure_at(&list, __LINE__);
    }
    CHECK(sl_size(&list) == COUNT(0));
    CHECK(sl_max_level(&list) == 1);

    CHECK(sl_insert(&list, 5));
    CHECK(sl_max_level(&list) == (int)list.head->forward[0]->level);
    check_structure_at(&list, __LINE__);
    sl_free(&list);
}

/* The operations and values the demo prints, checked as a unit. */
static void test_demo_contract(void)
{
    SkipList list;
    int min_key = 0;
    int max_key = 0;
    int keys[8];

    CHECK(sl_init(&list));
    CHECK(sl_insert(&list, 3));
    CHECK(sl_insert(&list, 1));
    CHECK(sl_insert(&list, 2));
    CHECK(sl_size(&list) == COUNT(3));
    CHECK(sl_min(&list, &min_key));
    CHECK(sl_max(&list, &max_key));
    CHECK(min_key == 1 && max_key == 3);
    CHECK(sl_contains(&list, 2));
    CHECK(!sl_contains(&list, 4));

    CHECK(sl_insert(&list, 5));
    CHECK(sl_insert(&list, 4));
    CHECK(sl_size(&list) == COUNT(5));
    CHECK(sl_inorder(&list, keys, COUNT(8)) == COUNT(5));
    CHECK(keys[0] == 1 && keys[1] == 2 && keys[2] == 3 && keys[3] == 4 &&
          keys[4] == 5);

    CHECK(sl_erase(&list, 3));
    CHECK(sl_size(&list) == COUNT(4));
    CHECK(!sl_contains(&list, 3));
    CHECK(sl_min(&list, &min_key));
    CHECK(sl_max(&list, &max_key));
    CHECK(min_key == 1 && max_key == 5);
    CHECK(sl_inorder(&list, keys, COUNT(8)) == COUNT(4));
    CHECK(keys[0] == 1 && keys[1] == 2 && keys[2] == 4 && keys[3] == 5);

    CHECK(!sl_erase(&list, 99));
    CHECK(sl_size(&list) == COUNT(4));
    check_structure_at(&list, __LINE__);
    check_min_max_at(&list, __LINE__);
    sl_free(&list);
}

static size_t model_count(void)
{
    size_t count = 0;
    int key;

    for (key = 0; key < RANDOM_KEYS; ++key) {
        if (model[key])
            count++;
    }
    return count;
}

/* 20,000 random insert, erase and contains calls against a boolean model. */
static void test_random_differential(void)
{
    SkipList list;
    size_t step;
    int key;

    model_reset();
    CHECK(sl_init(&list));
    for (step = 0; step < RANDOM_OPS; ++step) {
        unsigned action = next_below(100);

        key = (int)next_below(RANDOM_KEYS);
        if (action < 45) {
            bool expected = !model[key];

            CHECK(sl_insert(&list, key) == expected);
            if (expected) {
                model[key] = true;
                model_size++;
            }
        } else if (action < 75) {
            bool expected = model[key];

            CHECK(sl_erase(&list, key) == expected);
            if (expected) {
                model[key] = false;
                model_size--;
            }
        } else {
            CHECK(sl_contains(&list, key) == model[key]);
        }
        CHECK(sl_size(&list) == model_size);
        if ((step + 1) % CHECK_EVERY_OPS == 0)
            check_structure_at(&list, __LINE__);
        if (failures != 0)
            break;
    }
    CHECK(sl_size(&list) == model_count());
    check_structure_at(&list, __LINE__);
    check_min_max_at(&list, __LINE__);
    sl_free(&list);
}

int main(void)
{
    test_init_and_free();
    test_insert_and_search();
    test_first_generated_levels();
    test_generator_reference();
    test_comparisons();
    test_inorder_capacity();
    test_erase_all();
    test_level_lowering();
    test_demo_contract();
    test_random_differential();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_skip_list: all tests passed");
    return EXIT_SUCCESS;
}
