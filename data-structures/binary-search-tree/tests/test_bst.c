/* test_bst.c - tests for src/bst.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_bst.c -o test_bst
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The differential test keeps a plain sorted array as the model and checks
 * every operation against it over 200,000 random insert, erase, contains, min,
 * max, successor, predecessor, floor, ceiling, rank and select calls. After
 * every 1,000 operations it checks the augmented subtree sizes against a
 * recursive count, the in-order sequence against the model, and the height
 * against an iterative walk. A 100,000-operation churn deletes and reinserts,
 * a 100,000-node random tree is freed with the iterative walk, and a
 * 10,000-key sorted chain exercises the degenerate shape. select is
 * rank-indexed: select(0) is the minimum, select(size - 1) is the maximum,
 * and select(size) is absent.
 */
#define main bst_demo_main
#include "../src/bst.c"
#undef main

#include <limits.h>
#include <stdint.h>
#include <string.h>

enum {
    OPS = 200000,
    MODEL_KEYS = 1003,      /* keys -501 to 501, plus INT_MIN and INT_MAX */
    MODEL_MAX = 1024,
    CHURN_KEYS = 400,
    CHURN_ROUNDS = 100000,
    SORTED_KEYS = 10000,
    RANDOM_KEYS = 100000
};

static int failures = 0;

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* A small deterministic generator so every platform sees the same sequence. */
static unsigned long long rng_state = 88172645463325252ULL;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static void shuffle(int *items, size_t count)
{
    size_t i;
    for (i = count; i > 1; --i) {
        size_t j = (size_t)(next_rand() % i);
        int swap = items[i - 1];
        items[i - 1] = items[j];
        items[j] = swap;
    }
}

/* An int vector for collecting keys out of the tree. */
typedef struct {
    int   *items;
    size_t len;
    size_t cap;
} IntVec;

static void push_key(int key, void *ctx)
{
    IntVec *vec = ctx;
    if (vec->len < vec->cap) {
        vec->items[vec->len++] = key;
    } else {
        fprintf(stderr, "%s: collector full, key %d dropped\n", __FILE__, key);
        failures++;
    }
}

static void count_key(int key, void *ctx)
{
    int *count = ctx;
    (void)key;
    (*count)++;
}

/* The subtree sizes, checked against a recursive count. Returns the count. */
static size_t count_nodes(const BstNode *node)
{
    size_t total;
    if (node == NULL)
        return 0;
    total = count_nodes(node->left) + count_nodes(node->right) + 1;
    if (node->size != total) {
        fprintf(stderr, "%s:%d: node %d stores size %zu, subtree has %zu\n",
                __FILE__, __LINE__, node->key, node->size, total);
        failures++;
    }
    return total;
}

/* A stack of node pointers for the independent height walk. */
typedef struct {
    const BstNode **items;
    size_t         len;
    size_t         cap;
} NodeVec;

static bool vec_push(NodeVec *vec, const BstNode *node)
{
    if (vec->len == vec->cap) {
        size_t cap = vec->cap == 0 ? 16 : vec->cap * 2;
        const BstNode **items;
        if (cap > SIZE_MAX / sizeof *items)
            return false;
        items = realloc(vec->items, cap * sizeof *items);
        if (items == NULL)
            return false;
        vec->items = items;
        vec->cap = cap;
    }
    vec->items[vec->len++] = node;
    return true;
}

/* Height in edges from a level-order walk, independent of bst_height. */
static int iterative_height(const BstNode *root)
{
    NodeVec level = { NULL, 0, 0 };
    NodeVec next = { NULL, 0, 0 };
    int height = -1;
    bool ok = true;
    if (root != NULL)
        ok = vec_push(&level, root);
    while (ok && level.len > 0) {
        size_t i;
        height++;
        next.len = 0;
        for (i = 0; i < level.len; ++i) {
            if (level.items[i]->left != NULL)
                ok = vec_push(&next, level.items[i]->left);
            if (ok && level.items[i]->right != NULL)
                ok = vec_push(&next, level.items[i]->right);
        }
        {
            NodeVec swap = level;
            level = next;
            next = swap;
        }
    }
    free(level.items);
    free(next.items);
    if (!ok) {
        fprintf(stderr, "%s: out of memory in iterative_height\n", __FILE__);
        failures++;
    }
    return height;
}

/* The keys the tree visits, compared with the expected sequence. */
static void check_in_order(const Bst *tree, const int *expected, size_t count)
{
    int keys[32];
    IntVec vec = { keys, 0, sizeof keys / sizeof keys[0] };
    size_t i;
    CHECK(count <= sizeof keys / sizeof keys[0]);
    bst_in_order(tree, push_key, &vec);
    CHECK(vec.len == count);
    for (i = 0; i < vec.len && i < count; ++i)
        CHECK(vec.items[i] == expected[i]);
}

/* The model: a sorted plain array of the keys that are present. */
static int model[MODEL_MAX];
static size_t model_size = 0;

static size_t model_lower_bound(int key)
{
    size_t lo = 0;
    size_t hi = model_size;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (model[mid] < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static size_t model_upper_bound(int key)
{
    size_t lo = 0;
    size_t hi = model_size;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (model[mid] <= key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static bool model_contains(int key)
{
    size_t at = model_lower_bound(key);
    return at < model_size && model[at] == key;
}

static bool model_insert(int key)
{
    size_t at = model_lower_bound(key);
    if (at < model_size && model[at] == key)
        return false;
    if (model_size >= (size_t)MODEL_MAX) {
        fprintf(stderr, "%s: model full\n", __FILE__);
        failures++;
        return false;
    }
    memmove(&model[at + 1], &model[at], (model_size - at) * sizeof model[0]);
    model[at] = key;
    model_size++;
    return true;
}

static bool model_erase(int key)
{
    size_t at = model_lower_bound(key);
    if (at == model_size || model[at] != key)
        return false;
    memmove(&model[at], &model[at + 1],
            (model_size - at - 1) * sizeof model[0]);
    model_size--;
    return true;
}

/* A key that covers the small domain, plus INT_MIN and INT_MAX. */
static int random_key(unsigned long long r)
{
    if (r % 997 == 0)
        return INT_MIN;
    if (r % 991 == 0)
        return INT_MAX;
    return (int)(r % MODEL_KEYS) - 501;
}

/* Full check of the tree against the model after a batch of operations. */
static void check_model_tree(const Bst *tree)
{
    static int keys[MODEL_MAX];
    IntVec vec = { keys, 0, (size_t)MODEL_MAX };
    size_t i;

    CHECK(count_nodes(tree->root) == bst_size(tree));
    CHECK(bst_size(tree) == model_size);
    bst_in_order(tree, push_key, &vec);
    CHECK(vec.len == model_size);
    for (i = 0; i < vec.len && i < model_size; ++i)
        CHECK(vec.items[i] == model[i]);
    CHECK(bst_height(tree) == iterative_height(tree->root));
}

static void test_empty(void)
{
    Bst tree;
    int value = 12345;
    int count = 0;

    bst_init(&tree);
    CHECK(bst_size(&tree) == 0);
    CHECK(bst_height(&tree) == -1);
    CHECK(!bst_contains(&tree, 0));
    CHECK(!bst_min(&tree, &value));
    CHECK(value == 12345);
    CHECK(!bst_max(&tree, &value));
    CHECK(value == 12345);
    CHECK(!bst_successor(&tree, 0, &value));
    CHECK(!bst_predecessor(&tree, 0, &value));
    CHECK(!bst_floor(&tree, 0, &value));
    CHECK(!bst_ceiling(&tree, 0, &value));
    CHECK(value == 12345);
    CHECK(bst_rank(&tree, 0) == 0);
    CHECK(!bst_select(&tree, 0, &value));
    CHECK(value == 12345);
    CHECK(!bst_erase(&tree, 0));
    bst_in_order(&tree, count_key, &count);
    CHECK(count == 0);
    bst_free(&tree);
    CHECK(bst_size(&tree) == 0);
    bst_free(&tree);                        /* freeing an empty tree is fine */

    CHECK(bst_insert(&tree, INT_MIN));
    CHECK(!bst_insert(&tree, INT_MIN));     /* duplicate changes nothing */
    CHECK(bst_size(&tree) == 1);
    CHECK(bst_height(&tree) == 0);
    CHECK(bst_min(&tree, &value) && value == INT_MIN);
    CHECK(bst_max(&tree, &value) && value == INT_MIN);
    CHECK(!bst_successor(&tree, INT_MIN, &value));
    CHECK(!bst_predecessor(&tree, INT_MIN, &value));
    bst_free(&tree);
}

static void test_delete_cases(void)
{
    static const int keys[] = { 50, 30, 70, 20, 40, 60, 80, 25 };
    static const int all[] = { 20, 25, 30, 40, 50, 60, 70, 80 };
    static const int after20[] = { 25, 30, 40, 50, 60, 70, 80 };
    static const int after25[] = { 30, 40, 50, 60, 70, 80 };
    static const int after50[] = { 30, 40, 60, 70, 80 };
    static const int left_only[] = { 20, 50 };
    static const int right_only[] = { 40, 50 };
    Bst tree;
    size_t i;

    bst_init(&tree);
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        CHECK(bst_insert(&tree, keys[i]));
    check_in_order(&tree, all, sizeof all / sizeof all[0]);
    CHECK(bst_size(&tree) == 8);
    CHECK(bst_height(&tree) == 3);
    CHECK(!bst_insert(&tree, 50));
    CHECK(bst_size(&tree) == 8);

    CHECK(bst_erase(&tree, 20));            /* one child: 25 takes its place */
    check_in_order(&tree, after20, sizeof after20 / sizeof after20[0]);
    CHECK(bst_size(&tree) == 7);
    CHECK(count_nodes(tree.root) == bst_size(&tree));

    CHECK(bst_erase(&tree, 25));            /* leaf */
    check_in_order(&tree, after25, sizeof after25 / sizeof after25[0]);
    CHECK(bst_size(&tree) == 6);

    CHECK(bst_erase(&tree, 50));            /* two children: successor 60 */
    check_in_order(&tree, after50, sizeof after50 / sizeof after50[0]);
    CHECK(tree.root != NULL && tree.root->key == 60);
    CHECK(bst_size(&tree) == 5);
    CHECK(bst_height(&tree) == 2);
    CHECK(count_nodes(tree.root) == bst_size(&tree));

    CHECK(!bst_erase(&tree, 50));           /* already removed */
    CHECK(bst_size(&tree) == 5);
    bst_free(&tree);

    bst_init(&tree);                        /* one child on the left only */
    CHECK(bst_insert(&tree, 50));
    CHECK(bst_insert(&tree, 30));
    CHECK(bst_insert(&tree, 20));
    CHECK(bst_erase(&tree, 30));
    check_in_order(&tree, left_only, sizeof left_only / sizeof left_only[0]);
    CHECK(count_nodes(tree.root) == bst_size(&tree));
    bst_free(&tree);

    bst_init(&tree);                        /* one child on the right only */
    CHECK(bst_insert(&tree, 50));
    CHECK(bst_insert(&tree, 30));
    CHECK(bst_insert(&tree, 40));
    CHECK(bst_erase(&tree, 30));
    check_in_order(&tree, right_only, sizeof right_only / sizeof right_only[0]);
    bst_free(&tree);

    bst_init(&tree);                        /* the root is a leaf */
    CHECK(bst_insert(&tree, 10));
    CHECK(bst_erase(&tree, 10));
    CHECK(bst_size(&tree) == 0);
    CHECK(tree.root == NULL);
    bst_free(&tree);
}

static void test_rank_and_select(void)
{
    static const int keys[] = { 10, 20, 30, 40, 50 };
    static const int sorted[] = { 10, 20, 30, 40, 50 };
    Bst tree;
    int value = 0;
    size_t i;

    bst_init(&tree);
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        CHECK(bst_insert(&tree, keys[i]));
    check_in_order(&tree, sorted, sizeof sorted / sizeof sorted[0]);

    CHECK(bst_rank(&tree, 5) == 0);         /* below the minimum */
    CHECK(bst_rank(&tree, 60) == 5);        /* above the maximum */
    CHECK(bst_rank(&tree, 10) == 0);
    CHECK(bst_rank(&tree, 30) == 2);
    CHECK(bst_rank(&tree, 50) == 4);

    CHECK(bst_select(&tree, 0, &value) && value == 10);
    CHECK(bst_select(&tree, 4, &value) && value == 50);
    value = 12345;
    CHECK(!bst_select(&tree, 5, &value));   /* one past the maximum */
    CHECK(value == 12345);                  /* untouched on failure */

    for (i = 0; i < 5; ++i) {
        CHECK(bst_select(&tree, i, &value));
        CHECK(bst_rank(&tree, value) == i);
    }
    bst_free(&tree);
}

static void test_extremes(void)
{
    Bst tree;
    int value = 0;

    bst_init(&tree);
    CHECK(bst_insert(&tree, INT_MIN));
    CHECK(bst_insert(&tree, INT_MAX));
    CHECK(bst_insert(&tree, 0));
    CHECK(bst_size(&tree) == 3);

    CHECK(bst_min(&tree, &value) && value == INT_MIN);
    CHECK(bst_max(&tree, &value) && value == INT_MAX);
    CHECK(bst_successor(&tree, INT_MIN, &value) && value == 0);
    CHECK(!bst_successor(&tree, INT_MAX, &value));
    CHECK(bst_predecessor(&tree, INT_MAX, &value) && value == 0);
    CHECK(!bst_predecessor(&tree, INT_MIN, &value));
    CHECK(bst_floor(&tree, INT_MIN, &value) && value == INT_MIN);
    CHECK(bst_ceiling(&tree, INT_MAX, &value) && value == INT_MAX);
    CHECK(bst_rank(&tree, INT_MIN) == 0);
    CHECK(bst_rank(&tree, INT_MAX) == 2);
    CHECK(bst_select(&tree, 0, &value) && value == INT_MIN);
    CHECK(bst_select(&tree, 2, &value) && value == INT_MAX);
    CHECK(!bst_select(&tree, 3, &value));

    CHECK(bst_erase(&tree, INT_MIN));
    CHECK(bst_erase(&tree, INT_MAX));
    CHECK(bst_size(&tree) == 1);
    CHECK(bst_min(&tree, &value) && value == 0);
    CHECK(bst_erase(&tree, 0));
    CHECK(bst_size(&tree) == 0);
    CHECK(tree.root == NULL);
    bst_free(&tree);
}

/* 200,000 random operations against the sorted-array model. */
static void test_differential(void)
{
    Bst tree;
    int step;
    size_t i;

    model_size = 0;
    bst_init(&tree);
    for (step = 0; step < OPS; ++step) {
        unsigned long long r = next_rand();
        int key = random_key(r);
        unsigned action = (unsigned)((r >> 40) % 100);
        int value = 12345;
        int expected = 0;
        bool has = false;
        bool got = false;

        if (action < 37) {                  /* insert */
            CHECK(bst_insert(&tree, key) == model_insert(key));
        } else if (action < 60) {           /* erase */
            CHECK(bst_erase(&tree, key) == model_erase(key));
        } else if (action < 65) {           /* contains */
            CHECK(bst_contains(&tree, key) == model_contains(key));
        } else if (action < 69) {           /* min */
            has = model_size > 0;
            expected = has ? model[0] : 0;
            got = bst_min(&tree, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        } else if (action < 73) {           /* max */
            has = model_size > 0;
            expected = has ? model[model_size - 1] : 0;
            got = bst_max(&tree, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        } else if (action < 79) {           /* successor */
            size_t at = model_upper_bound(key);
            has = at < model_size;
            expected = has ? model[at] : 0;
            got = bst_successor(&tree, key, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        } else if (action < 85) {           /* predecessor */
            size_t at = model_lower_bound(key);
            has = at > 0;
            expected = has ? model[at - 1] : 0;
            got = bst_predecessor(&tree, key, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        } else if (action < 90) {           /* floor */
            size_t at = model_upper_bound(key);
            has = at > 0;
            expected = has ? model[at - 1] : 0;
            got = bst_floor(&tree, key, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        } else if (action < 95) {           /* ceiling */
            size_t at = model_lower_bound(key);
            has = at < model_size;
            expected = has ? model[at] : 0;
            got = bst_ceiling(&tree, key, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        } else if (action < 98) {           /* rank */
            CHECK(bst_rank(&tree, key) == model_lower_bound(key));
        } else {                            /* select, 0 based */
            size_t k = (size_t)(r % (unsigned long long)(model_size + 2));
            has = k < model_size;
            expected = has ? model[k] : 0;
            got = bst_select(&tree, k, &value);
            CHECK(got == has);
            if (got)
                CHECK(value == expected);
        }
        CHECK(bst_size(&tree) == model_size);
        if ((step + 1) % 1000 == 0)
            check_model_tree(&tree);
    }
    for (i = 0; i < model_size; ++i)
        CHECK(bst_contains(&tree, model[i]));
    CHECK(!bst_contains(&tree, 123456));
    CHECK(bst_size(&tree) == model_size);
    bst_free(&tree);
}

/* 100,000 rounds that each erase one key and insert it again. */
static void test_churn(void)
{
    int keys[CHURN_KEYS];
    Bst tree;
    size_t i;
    int round;

    for (i = 0; i < (size_t)CHURN_KEYS; ++i)
        keys[i] = (int)i;
    shuffle(keys, (size_t)CHURN_KEYS);
    bst_init(&tree);
    for (i = 0; i < (size_t)CHURN_KEYS; ++i)
        CHECK(bst_insert(&tree, keys[i]));
    CHECK(bst_size(&tree) == (size_t)CHURN_KEYS);
    CHECK(count_nodes(tree.root) == bst_size(&tree));
    CHECK(bst_height(&tree) == iterative_height(tree.root));

    for (round = 0; round < CHURN_ROUNDS; ++round) {
        unsigned long long r = next_rand();
        int key = (int)(r % (unsigned long long)CHURN_KEYS);
        CHECK(bst_erase(&tree, key));
        CHECK(!bst_contains(&tree, key));
        CHECK(bst_size(&tree) == (size_t)CHURN_KEYS - 1);
        CHECK(bst_insert(&tree, key));
        CHECK(bst_contains(&tree, key));
        CHECK(bst_size(&tree) == (size_t)CHURN_KEYS);
        if (round % 1000 == 0) {
            CHECK(count_nodes(tree.root) == bst_size(&tree));
            CHECK(bst_height(&tree) == iterative_height(tree.root));
        }
    }

    for (i = 0; i < (size_t)CHURN_KEYS; ++i)
        CHECK(bst_contains(&tree, (int)i));
    shuffle(keys, (size_t)CHURN_KEYS);
    for (i = 0; i < (size_t)CHURN_KEYS; ++i)
        CHECK(bst_erase(&tree, keys[i]));
    CHECK(bst_size(&tree) == 0);
    CHECK(tree.root == NULL);
    bst_free(&tree);
}

/* A 100,000-node random tree: sizes, height, in-order and the iterative free. */
static void test_large_random(void)
{
    int *keys = malloc((size_t)RANDOM_KEYS * sizeof *keys);
    int *seen = malloc((size_t)RANDOM_KEYS * sizeof *seen);
    Bst tree;
    IntVec vec;
    int value = 0;
    size_t i;

    CHECK(keys != NULL && seen != NULL);
    if (keys == NULL || seen == NULL) {
        free(keys);
        free(seen);
        return;
    }
    for (i = 0; i < (size_t)RANDOM_KEYS; ++i)
        keys[i] = (int)i;
    shuffle(keys, (size_t)RANDOM_KEYS);
    bst_init(&tree);
    for (i = 0; i < (size_t)RANDOM_KEYS; ++i)
        CHECK(bst_insert(&tree, keys[i]));
    CHECK(bst_size(&tree) == (size_t)RANDOM_KEYS);
    CHECK(!bst_insert(&tree, keys[0]));     /* the root key, already present */
    CHECK(count_nodes(tree.root) == bst_size(&tree));
    CHECK(bst_height(&tree) == iterative_height(tree.root));

    CHECK(bst_min(&tree, &value) && value == 0);
    CHECK(bst_max(&tree, &value) && value == RANDOM_KEYS - 1);
    CHECK(bst_select(&tree, 0, &value) && value == 0);
    CHECK(bst_select(&tree, (size_t)RANDOM_KEYS - 1, &value));
    CHECK(value == RANDOM_KEYS - 1);
    CHECK(!bst_select(&tree, (size_t)RANDOM_KEYS, &value));
    for (i = 0; i < (size_t)RANDOM_KEYS; i += 997) {
        CHECK(bst_select(&tree, i, &value) && value == (int)i);
        CHECK(bst_rank(&tree, value) == i);
    }

    vec.items = seen;
    vec.len = 0;
    vec.cap = (size_t)RANDOM_KEYS;
    bst_in_order(&tree, push_key, &vec);
    CHECK(vec.len == (size_t)RANDOM_KEYS);
    for (i = 0; i < (size_t)RANDOM_KEYS; ++i)
        CHECK(seen[i] == (int)i);

    bst_free(&tree);                        /* no recursion over 100,000 nodes */
    CHECK(bst_size(&tree) == 0);
    free(keys);
    free(seen);
}

/* A 10,000-key ascending chain: the shape sorted insertion builds. */
static void test_sorted_chain(void)
{
    Bst tree;
    const BstNode *node = NULL;
    int expected = 0;
    int value = 0;
    size_t i;

    bst_init(&tree);
    for (i = 0; i < (size_t)SORTED_KEYS; ++i)
        CHECK(bst_insert(&tree, (int)i));
    CHECK(bst_size(&tree) == (size_t)SORTED_KEYS);
    CHECK(bst_min(&tree, &value) && value == 0);
    CHECK(bst_max(&tree, &value) && value == SORTED_KEYS - 1);
    CHECK(bst_rank(&tree, SORTED_KEYS / 2) == (size_t)(SORTED_KEYS / 2));
    CHECK(bst_select(&tree, (size_t)(SORTED_KEYS / 2), &value));
    CHECK(value == SORTED_KEYS / 2);

    /* Walk the right spine with a loop: every node has no left child and the
     * subtree size is the number of keys from it to the maximum. */
    for (node = tree.root; node != NULL; node = node->right) {
        CHECK(node->left == NULL);
        CHECK(node->key == expected);
        CHECK(node->size == (size_t)(SORTED_KEYS - expected));
        expected++;
    }
    CHECK(expected == SORTED_KEYS);

    for (i = 0; i < (size_t)SORTED_KEYS; ++i)
        CHECK(bst_erase(&tree, (int)i));
    CHECK(bst_size(&tree) == 0);
    CHECK(tree.root == NULL);
    bst_free(&tree);
}

int main(void)
{
    test_empty();
    test_delete_cases();
    test_rank_and_select();
    test_extremes();
    test_differential();
    test_churn();
    test_large_random();
    test_sorted_chain();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("bst: all tests passed");
    return EXIT_SUCCESS;
}
