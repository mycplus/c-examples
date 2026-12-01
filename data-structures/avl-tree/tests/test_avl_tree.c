/* test_avl_tree.c - tests for src/avl_tree.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_avl_tree.c -o test_avl_tree
 *        -lm
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The tests cover the four rotation cases and their exact rotation counts, the
 * duplicate rejection, the delete cases including the two-children successor
 * replacement, a deletion that must rotate, ascending and descending inserts,
 * the height bound, a full invariant check (BST ordering, stored heights,
 * balance factors, size), a random differential test against a sorted model,
 * the demo contract, and destroy and reuse. The random test uses a fixed
 * xorshift seed, so every platform runs the same sequence. Every tree is
 * destroyed, so the tests are LeakSanitizer clean.
 */
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define main avl_tree_demo_main
#include "../src/avl_tree.c"
#undef main

enum {
    MAX_KEYS = 2048,
    ASCENDING_KEYS = 1000,
    DESCENDING_KEYS = 300,
    RANDOM_KEY_RANGE = 1000,
    RANDOM_OPS = 20000,
    CHECK_EVERY_OPS = 4000
};

static int failures = 0;

static void check_impl(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}

#define CHECK(cond) check_impl((cond), #cond, __LINE__)

/* A small deterministic generator so every platform sees the same operations. */
static unsigned long long rng_state = 88172645463325252ULL;

static unsigned long long next_rand(void)
{
    unsigned long long x = rng_state;

    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return x;
}

static unsigned next_below(unsigned bound)
{
    return (unsigned)(next_rand() % (unsigned long long)bound);
}

/* Recursive invariant walk: BST ordering inside the [low, high] window, stored
 * heights, |balance| <= 1 and a node count. Returns the computed height. */
static int check_node_impl(const AvlNode *node, long long low, long long high,
                           int *count, int line)
{
    int left_height;
    int right_height;
    int height;
    int balance;

    if (node == NULL)
        return -1;
    check_impl((long long)node->key > low && (long long)node->key < high,
               "every key is inside its BST window", line);
    left_height = check_node_impl(node->left, low, node->key, count, line);
    right_height = check_node_impl(node->right, node->key, high, count, line);
    height = 1 + (left_height > right_height ? left_height : right_height);
    balance = left_height - right_height;
    check_impl(balance >= -1 && balance <= 1,
               "every balance factor is in -1..1", line);
    check_impl(node->height == height, "every stored height is correct", line);
    (*count)++;
    return height;
}

static int inorder_keys[MAX_KEYS];
static int inorder_count = 0;

static void collect_key(int key)
{
    if (inorder_count < MAX_KEYS)
        inorder_keys[inorder_count++] = key;
}

/* Checks the size field, the invariants and the height accessor and returns
 * the number of nodes found. */
static int check_size_impl(const AvlTree *tree, int line)
{
    int count = 0;
    int computed = check_node_impl(tree->root, (long long)INT_MIN - 1,
                                   (long long)INT_MAX + 1, &count, line);

    check_impl(avl_height(tree) == computed,
               "avl_height equals the computed height", line);
    check_impl(count == tree->size, "size counts the nodes", line);
    return count;
}

static void check_invariants_at(const AvlTree *tree, int line)
{
    (void)check_size_impl(tree, line);
}

/* Checks the whole tree: the size field, the invariants, the height accessor
 * and the in-order sequence against the expected sorted keys. */
static void check_tree_impl(const AvlTree *tree, const int *expected,
                            int expected_count, int line)
{
    int count = check_size_impl(tree, line);
    int index;

    check_impl(count == expected_count, "the tree holds the expected nodes",
               line);
    if (count != expected_count)
        return;
    inorder_count = 0;
    avl_inorder(tree, collect_key);
    check_impl(inorder_count == count, "in-order visits every node", line);
    if (inorder_count != count)
        return;
    for (index = 0; index < expected_count; ++index)
        check_impl(inorder_keys[index] == expected[index],
                   "in-order keys are sorted and complete", line);
}

static void check_empty_at(const AvlTree *tree, int line)
{
    check_impl(tree->root == NULL, "root is NULL", line);
    check_impl(avl_size(tree) == 0, "size is 0", line);
    check_impl(avl_height(tree) == -1, "height is -1", line);
    check_impl(avl_rotations(tree) == 0, "rotations is 0", line);
    check_impl(!avl_contains(tree, 0), "contains is false", line);
}

/* Builds a tree from the keys in order; every insert must succeed. */
static void build(AvlTree *tree, const int *keys, int count)
{
    int index;

    for (index = 0; index < count; ++index)
        CHECK(avl_insert(tree, keys[index]));
}

static void test_empty(void)
{
    AvlTree tree;

    avl_init(&tree);
    check_empty_at(&tree, __LINE__);
    CHECK(!avl_contains(&tree, 0));
    CHECK(!avl_contains(&tree, -1));
    CHECK(!avl_delete(&tree, 0));
    CHECK(!avl_delete(&tree, -1));
    inorder_count = 0;
    avl_inorder(&tree, collect_key);
    CHECK(inorder_count == 0);
    check_empty_at(&tree, __LINE__);
    avl_destroy(&tree);
    check_empty_at(&tree, __LINE__);
}

static void test_single(void)
{
    AvlTree tree;
    int keys[1];

    avl_init(&tree);
    CHECK(avl_insert(&tree, 42));
    CHECK(avl_height(&tree) == 0);
    CHECK(avl_size(&tree) == 1);
    CHECK(avl_rotations(&tree) == 0);
    CHECK(tree.root->key == 42);
    CHECK(avl_contains(&tree, 42));
    CHECK(!avl_contains(&tree, 41));
    keys[0] = 42;
    check_tree_impl(&tree, keys, 1, __LINE__);
    CHECK(avl_delete(&tree, 42));
    check_empty_at(&tree, __LINE__);
    CHECK(!avl_delete(&tree, 42));
    avl_destroy(&tree);
}

/* The four rotation cases, one fresh tree each, with the exact count: an LL or
 * RR case costs one single rotation, an LR or RL case costs two. */
static void test_rotations(void)
{
    AvlTree tree;
    int keys[3];

    /* LL: the left child of the left child grew, so one right rotation. */
    avl_init(&tree);
    {
        static const int order[3] = {30, 20, 10};
        build(&tree, order, 3);
    }
    CHECK(avl_rotations(&tree) == 1);
    CHECK(tree.root->key == 20);
    CHECK(avl_height(&tree) == 1);
    keys[0] = 10;
    keys[1] = 20;
    keys[2] = 30;
    check_tree_impl(&tree, keys, 3, __LINE__);
    avl_destroy(&tree);

    /* RR: one left rotation. */
    avl_init(&tree);
    {
        static const int order[3] = {10, 20, 30};
        build(&tree, order, 3);
    }
    CHECK(avl_rotations(&tree) == 1);
    CHECK(tree.root->key == 20);
    CHECK(avl_height(&tree) == 1);
    check_tree_impl(&tree, keys, 3, __LINE__);
    avl_destroy(&tree);

    /* LR: two rotations. */
    avl_init(&tree);
    {
        static const int order[3] = {30, 10, 20};
        build(&tree, order, 3);
    }
    CHECK(avl_rotations(&tree) == 2);
    CHECK(tree.root->key == 20);
    CHECK(avl_height(&tree) == 1);
    check_tree_impl(&tree, keys, 3, __LINE__);
    avl_destroy(&tree);

    /* RL: two rotations. */
    avl_init(&tree);
    {
        static const int order[3] = {10, 30, 20};
        build(&tree, order, 3);
    }
    CHECK(avl_rotations(&tree) == 2);
    CHECK(tree.root->key == 20);
    CHECK(avl_height(&tree) == 1);
    check_tree_impl(&tree, keys, 3, __LINE__);
    avl_destroy(&tree);
}

static void test_duplicates(void)
{
    AvlTree tree;
    int keys[2];

    avl_init(&tree);
    CHECK(avl_insert(&tree, 10));
    CHECK(!avl_insert(&tree, 10));
    CHECK(avl_size(&tree) == 1);
    CHECK(avl_rotations(&tree) == 0);
    CHECK(avl_insert(&tree, 20));
    CHECK(!avl_insert(&tree, 20));
    CHECK(!avl_insert(&tree, 10));
    CHECK(avl_size(&tree) == 2);
    CHECK(avl_height(&tree) == 1);
    CHECK(avl_rotations(&tree) == 0);
    keys[0] = 10;
    keys[1] = 20;
    check_tree_impl(&tree, keys, 2, __LINE__);
    avl_destroy(&tree);
}

/* The article's demo keys, checked as one unit against the printed values. */
static void test_demo_contract(void)
{
    AvlTree tree;
    int keys[6];

    avl_init(&tree);
    CHECK(avl_insert(&tree, 10));
    CHECK(avl_insert(&tree, 20));
    CHECK(avl_insert(&tree, 30));
    CHECK(tree.root->key == 20);
    CHECK(avl_height(&tree) == 1);
    CHECK(avl_rotations(&tree) == 1);

    CHECK(avl_insert(&tree, 40));
    CHECK(avl_insert(&tree, 50));
    CHECK(tree.root->key == 20);
    CHECK(avl_height(&tree) == 2);
    CHECK(avl_rotations(&tree) == 2);

    CHECK(avl_insert(&tree, 25));
    CHECK(tree.root->key == 30);
    CHECK(avl_height(&tree) == 2);
    CHECK(avl_rotations(&tree) == 4);
    keys[0] = 10;
    keys[1] = 20;
    keys[2] = 25;
    keys[3] = 30;
    keys[4] = 40;
    keys[5] = 50;
    check_tree_impl(&tree, keys, 6, __LINE__);

    CHECK(avl_delete(&tree, 10));
    CHECK(tree.root->key == 30);
    CHECK(avl_height(&tree) == 2);
    CHECK(avl_size(&tree) == 5);
    CHECK(avl_rotations(&tree) == 4);

    CHECK(avl_delete(&tree, 50));
    CHECK(tree.root->key == 30);
    CHECK(avl_height(&tree) == 2);
    CHECK(avl_size(&tree) == 4);
    CHECK(avl_rotations(&tree) == 4);
    keys[0] = 20;
    keys[1] = 25;
    keys[2] = 30;
    keys[3] = 40;
    check_tree_impl(&tree, keys, 4, __LINE__);

    CHECK(avl_contains(&tree, 25));
    CHECK(!avl_contains(&tree, 10));
    CHECK(avl_contains(&tree, 30));
    CHECK(!avl_contains(&tree, 50));
    CHECK(avl_height(&tree) == 2);
    CHECK(avl_size(&tree) == 4);
    CHECK(avl_rotations(&tree) == 4);
    avl_destroy(&tree);
}

/* Every delete shape: a missing key, a leaf, a node with one child, a node
 * with two children (successor replacement), and the last node. */
static void test_delete_cases(void)
{
    AvlTree tree;
    int keys[6];

    avl_init(&tree);
    {
        static const int order[6] = {10, 5, 15, 3, 7, 20};
        build(&tree, order, 6);
    }
    CHECK(avl_size(&tree) == 6);
    CHECK(avl_rotations(&tree) == 0);
    CHECK(!avl_delete(&tree, 99));
    CHECK(avl_size(&tree) == 6);

    /* Two children: 5 is replaced by its in-order successor 7. */
    CHECK(avl_delete(&tree, 5));
    CHECK(avl_size(&tree) == 5);
    CHECK(avl_contains(&tree, 7));
    CHECK(!avl_contains(&tree, 5));
    keys[0] = 3;
    keys[1] = 7;
    keys[2] = 10;
    keys[3] = 15;
    keys[4] = 20;
    check_tree_impl(&tree, keys, 5, __LINE__);

    /* Leaf, then the node with one child, both without a rotation here. */
    CHECK(avl_delete(&tree, 3));
    CHECK(avl_delete(&tree, 20));
    keys[0] = 7;
    keys[1] = 10;
    keys[2] = 15;
    check_tree_impl(&tree, keys, 3, __LINE__);

    /* Root with two children: 10 is replaced by the successor 15. */
    CHECK(avl_delete(&tree, 10));
    CHECK(tree.root->key == 15);
    CHECK(avl_size(&tree) == 2);
    keys[0] = 7;
    keys[1] = 15;
    check_tree_impl(&tree, keys, 2, __LINE__);

    /* Down to the empty tree. */
    CHECK(avl_delete(&tree, 7));
    CHECK(avl_size(&tree) == 1);
    CHECK(avl_delete(&tree, 15));
    check_empty_at(&tree, __LINE__);
    CHECK(!avl_delete(&tree, 15));
    CHECK(avl_rotations(&tree) == 0);
    avl_destroy(&tree);
}

/* A deletion that must rebalance: inserting 2 and 4 under 3 leaves the root
 * left-heavy but legal; deleting 20 then makes the root balance +2 and the
 * left child left-heavy, the LL case, so the delete costs one right rotation. */
static void test_delete_rotation(void)
{
    AvlTree tree;
    int keys[7];

    avl_init(&tree);
    {
        static const int order[8] = {10, 5, 15, 3, 7, 20, 2, 4};
        build(&tree, order, 8);
    }
    CHECK(avl_rotations(&tree) == 0);
    CHECK(avl_delete(&tree, 20));
    CHECK(avl_rotations(&tree) == 1);
    CHECK(tree.root->key == 5);
    CHECK(avl_height(&tree) == 2);
    keys[0] = 2;
    keys[1] = 3;
    keys[2] = 4;
    keys[3] = 5;
    keys[4] = 7;
    keys[5] = 10;
    keys[6] = 15;
    check_tree_impl(&tree, keys, 7, __LINE__);
    avl_destroy(&tree);
}

/* Inserts 1..ASCENDING_KEYS: the tree stays balanced, the order and size are
 * right, the height meets the 1.44 log2(n + 2) bound and rotations happened. */
static void test_ascending(void)
{
    AvlTree tree;
    int expected[ASCENDING_KEYS];
    int index;
    int bound;

    avl_init(&tree);
    for (index = 1; index <= ASCENDING_KEYS; ++index) {
        CHECK(avl_insert(&tree, index));
        expected[index - 1] = index;
    }
    check_tree_impl(&tree, expected, ASCENDING_KEYS, __LINE__);
    bound = (int)ceil(1.4405 * log2((double)ASCENDING_KEYS + 2.0) - 0.3277);
    CHECK(avl_height(&tree) <= bound);
    CHECK(avl_rotations(&tree) > 0);
    avl_destroy(&tree);
    check_empty_at(&tree, __LINE__);
}

/* Inserts DESCENDING_KEYS down to 1, the mirror image, then deletes every key
 * from the smallest up and checks the tree after each one. */
static void test_descending_and_delete_all(void)
{
    AvlTree tree;
    int key;
    int rotations;

    avl_init(&tree);
    for (key = DESCENDING_KEYS; key >= 1; --key)
        CHECK(avl_insert(&tree, key));
    CHECK(avl_size(&tree) == DESCENDING_KEYS);
    rotations = avl_rotations(&tree);
    CHECK(rotations > 0);
    for (key = 1; key <= DESCENDING_KEYS; ++key) {
        CHECK(avl_delete(&tree, key));
        CHECK(avl_size(&tree) == DESCENDING_KEYS - key);
        if (key % 50 == 0)
            check_invariants_at(&tree, __LINE__);
    }
    CHECK(tree.root == NULL);
    CHECK(avl_size(&tree) == 0);
    CHECK(avl_height(&tree) == -1);
    CHECK(!avl_contains(&tree, 1));
    CHECK(avl_rotations(&tree) >= rotations);
    avl_destroy(&tree);
}

/* The sorted model behind the random differential test. */
static int model_keys[RANDOM_KEY_RANGE];
static int model_size = 0;

static int model_find(int key)
{
    int index;

    for (index = 0; index < model_size; ++index) {
        if (model_keys[index] == key)
            return index;
    }
    return -1;
}

static bool model_insert(int key)
{
    int index = model_size;

    if (model_find(key) >= 0)
        return false;
    while (index > 0 && model_keys[index - 1] > key) {
        model_keys[index] = model_keys[index - 1];
        index--;
    }
    model_keys[index] = key;
    model_size++;
    return true;
}

static bool model_delete(int key)
{
    int index = model_find(key);

    if (index < 0)
        return false;
    for (; index + 1 < model_size; ++index)
        model_keys[index] = model_keys[index + 1];
    model_size--;
    return true;
}

/* 20,000 random insert, delete and contains calls against the sorted model. */
static void test_random_differential(void)
{
    AvlTree tree;
    int step;

    avl_init(&tree);
    model_size = 0;
    rng_state = 88172645463325252ULL;
    for (step = 0; step < RANDOM_OPS; ++step) {
        int key = (int)next_below(RANDOM_KEY_RANGE);
        unsigned operation = next_below(100);
        bool actual;
        bool expected;

        if (operation < 60) {
            actual = avl_insert(&tree, key);
            expected = model_insert(key);
        } else if (operation < 90) {
            actual = avl_delete(&tree, key);
            expected = model_delete(key);
        } else {
            actual = avl_contains(&tree, key);
            expected = model_find(key) >= 0;
        }
        CHECK(actual == expected);
        CHECK(avl_size(&tree) == model_size);
        if ((step + 1) % CHECK_EVERY_OPS == 0)
            check_tree_impl(&tree, model_keys, model_size, __LINE__);
        if (failures != 0)
            break;
    }
    check_tree_impl(&tree, model_keys, model_size, __LINE__);
    avl_destroy(&tree);
}

static void test_destroy_and_reuse(void)
{
    AvlTree tree;

    avl_init(&tree);
    CHECK(avl_insert(&tree, 1));
    CHECK(avl_insert(&tree, 2));
    CHECK(avl_insert(&tree, 3));
    avl_destroy(&tree);
    check_empty_at(&tree, __LINE__);
    avl_destroy(&tree);
    check_empty_at(&tree, __LINE__);

    avl_init(&tree);
    CHECK(avl_insert(&tree, 7));
    CHECK(avl_size(&tree) == 1);
    CHECK(avl_height(&tree) == 0);
    CHECK(avl_contains(&tree, 7));
    avl_destroy(&tree);
}

int main(void)
{
    test_empty();
    test_single();
    test_rotations();
    test_duplicates();
    test_demo_contract();
    test_delete_cases();
    test_delete_rotation();
    test_ascending();
    test_descending_and_delete_all();
    test_random_differential();
    test_destroy_and_reuse();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_avl_tree: all tests passed");
    return EXIT_SUCCESS;
}
