/* test_union_find.c - tests for src/union_find.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_union_find.c -o
 *        test_union_find
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The tests cover init validation, singleton sets, find with full path
 * compression, the union-by-rank convention including the equal-rank tie, the
 * connected, component_count, rank and tree_size diagnostics, out-of-range
 * calls, free and reuse, a random differential test against a plain
 * parent-array model, and the demo contract. The random test uses a fixed
 * xorshift seed, so every platform runs the same sequence. Every forest is
 * freed, so the tests are LeakSanitizer clean.
 */
#define main union_find_demo_main
#include "../src/union_find.c"
#undef main

enum {
    SINGLETON_ELEMENTS = 6,
    SMALL_ELEMENTS = 4,
    MEDIUM_ELEMENTS = 16,
    RANDOM_ELEMENTS = 512,
    RANDOM_OPS = 100000,
    CHECK_EVERY_OPS = 20000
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

/* A small deterministic generator so every platform sees the same operations. */
static unsigned long long rng_state = 88172645463325252ULL;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static unsigned next_below(unsigned bound)
{
    return (unsigned)(next_rand() % (unsigned long long)bound);
}

/* The model: a plain parent array with no rank and no compression. */
static int model_parent[RANDOM_ELEMENTS];
static int model_count;

static int model_find(int x)
{
    while (model_parent[x] != x)
        x = model_parent[x];
    return x;
}

static void model_reset(int n)
{
    int index;

    for (index = 0; index < n; ++index)
        model_parent[index] = index;
    model_count = n;
}

/* A structure that init rejected or that was freed must be zeroed and every
 * call on it must fail cleanly. */
static void check_zeroed_at(const UnionFind *uf, int line)
{
    check(uf->parent == NULL, "parent is NULL", line);
    check(uf->rank == NULL, "rank is NULL", line);
    check(uf->size == NULL, "size is NULL", line);
    check(uf->count == 0, "count is 0", line);
    check(uf->elements == 0, "elements is 0", line);
    check(uf_component_count(uf) == 0, "component_count is 0", line);
}

/* The invariants every union must keep: parent links stay inside the array,
 * every walk reaches a root, one root per set, and rank is at most log2(size). */
static void check_structure_at(UnionFind *uf, int line)
{
    int index;
    int roots = 0;

    check(uf->parent != NULL, "parent is allocated", line);
    check(uf->rank != NULL, "rank is allocated", line);
    check(uf->size != NULL, "size is allocated", line);
    check(uf->elements >= 1, "elements is at least 1", line);
    check(uf->count >= 1 && uf->count <= uf->elements,
          "count is in 1..elements", line);
    for (index = 0; index < uf->elements; ++index) {
        int node = index;
        int steps = 0;

        check(uf->parent[index] >= 0 && uf->parent[index] < uf->elements,
              "parent is an element index", line);
        while (uf->parent[node] != node) {
            node = uf->parent[node];
            if (++steps > uf->elements) {
                check(false, "a parent walk reaches a root", line);
                break;
            }
        }
        if (uf->parent[index] == index) {
            long long capacity = 1;
            int bit;

            roots++;
            for (bit = 0; bit < uf->rank[index]; ++bit)
                capacity *= 2;
            check((long long)uf->size[index] >= capacity,
                  "rank is at most log2(size)", line);
            check(uf->size[index] >= 1 && uf->size[index] <= uf->elements,
                  "size is a tree size", line);
        }
    }
    check(roots == uf->count, "one root per set", line);
}

/* tree_size agrees with a direct count of the members of the tree. */
static void check_components_at(UnionFind *uf, int line)
{
    int index;
    int other;

    for (index = 0; index < uf->elements; ++index) {
        int root = uf_find(uf, index);
        int members = 0;

        check(root >= 0, "find returns a root", line);
        for (other = 0; other < uf->elements; ++other) {
            if (uf_find(uf, other) == root)
                members++;
        }
        check(uf_tree_size(uf, index) == members,
              "tree_size matches the tree", line);
    }
}

/* The partition of the forest agrees with the model partition. */
static void check_partition_at(UnionFind *uf, int line)
{
    int mapping[RANDOM_ELEMENTS];
    int index;
    int model_roots = 0;

    for (index = 0; index < uf->elements; ++index)
        mapping[index] = -1;
    for (index = 0; index < uf->elements; ++index) {
        int model_root = model_find(index);
        int uf_root = uf_find(uf, index);

        if (mapping[model_root] < 0) {
            mapping[model_root] = uf_root;
            model_roots++;
        } else {
            check(mapping[model_root] == uf_root,
                  "the partition matches the model", line);
        }
    }
    check(model_roots == uf_component_count(uf),
          "the model and the forest have the same number of sets", line);
}

static void test_init_validation(void)
{
    UnionFind uf;

    CHECK(!uf_init(&uf, 0));
    check_zeroed_at(&uf, __LINE__);
    CHECK(!uf_init(&uf, -1));
    check_zeroed_at(&uf, __LINE__);
    CHECK(!uf_init(&uf, -1000));
    check_zeroed_at(&uf, __LINE__);

    CHECK(uf_init(&uf, 1));
    check_structure_at(&uf, __LINE__);
    CHECK(uf.elements == 1);
    CHECK(uf.count == 1);
    CHECK(uf.parent[0] == 0);
    CHECK(uf.rank[0] == 0);
    CHECK(uf.size[0] == 1);
    uf_free(&uf);
    check_zeroed_at(&uf, __LINE__);

    CHECK(uf_init(&uf, 1024));
    check_structure_at(&uf, __LINE__);
    CHECK(uf.elements == 1024);
    CHECK(uf_component_count(&uf) == 1024);
    uf_free(&uf);
}

static void test_singletons(void)
{
    UnionFind uf;
    int a;
    int b;

    CHECK(uf_init(&uf, SINGLETON_ELEMENTS));
    check_structure_at(&uf, __LINE__);
    CHECK(uf_component_count(&uf) == SINGLETON_ELEMENTS);
    for (a = 0; a < SINGLETON_ELEMENTS; ++a) {
        CHECK(uf_find(&uf, a) == a);
        CHECK(uf_rank(&uf, a) == 0);
        CHECK(uf_tree_size(&uf, a) == 1);
        CHECK(uf_connected(&uf, a, a));
        CHECK(!uf_union(&uf, a, a));
        for (b = 0; b < SINGLETON_ELEMENTS; ++b) {
            if (a != b)
                CHECK(!uf_connected(&uf, a, b));
        }
    }
    CHECK(uf_component_count(&uf) == SINGLETON_ELEMENTS);
    check_structure_at(&uf, __LINE__);
    uf_free(&uf);
}

/* A hand-built chain 0 -> 1 -> 2 -> 3 -> 4 -> 5; union is not involved here,
 * only find's walk and rewrite are under test. */
static void test_find_compression(void)
{
    UnionFind uf;
    int index;

    CHECK(uf_init(&uf, 6));
    for (index = 0; index < 5; ++index)
        uf.parent[index] = index + 1;
    CHECK(uf_find(&uf, 0) == 5);
    for (index = 0; index <= 4; ++index)
        CHECK(uf.parent[index] == 5);
    CHECK(uf.parent[5] == 5);
    CHECK(uf_find(&uf, 0) == 5);
    CHECK(uf.parent[0] == 5);
    uf_free(&uf);
}

/* The eight-node tree of the article's forest figure: find(7) walks
 * 7 -> 6 -> 5 -> 4 -> 1 -> 0 and compression points that path at 0. */
static void test_figure_compression(void)
{
    UnionFind uf;
    static const int tree[8] = {0, 0, 1, 1, 1, 4, 5, 6};
    static const int path[5] = {7, 6, 5, 4, 1};
    int index;

    CHECK(uf_init(&uf, 8));
    for (index = 0; index < 8; ++index)
        uf.parent[index] = tree[index];
    CHECK(uf_find(&uf, 7) == 0);
    for (index = 0; index < 5; ++index)
        CHECK(uf.parent[path[index]] == 0);
    CHECK(uf.parent[2] == 1);
    CHECK(uf.parent[3] == 1);
    uf_free(&uf);
}

/* Equal ranks attach the second root under the first and increment the first
 * rank; a lower rank attaches under a higher one. */
static void test_union_by_rank(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 4));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf.parent[1] == 0);
    CHECK(uf.parent[0] == 0);
    CHECK(uf.rank[0] == 1);
    CHECK(uf.size[0] == 2);
    CHECK(uf_component_count(&uf) == 3);

    CHECK(uf_union(&uf, 2, 3));
    CHECK(uf.parent[3] == 2);
    CHECK(uf.rank[2] == 1);
    CHECK(uf.size[2] == 2);
    CHECK(uf_component_count(&uf) == 2);

    CHECK(uf_union(&uf, 1, 3));
    CHECK(uf_find(&uf, 0) == 0);
    CHECK(uf_find(&uf, 3) == 0);
    CHECK(uf.parent[2] == 0);
    CHECK(uf.rank[0] == 2);
    CHECK(uf.size[0] == 4);
    CHECK(uf_component_count(&uf) == 1);

    CHECK(!uf_union(&uf, 3, 1));
    CHECK(uf_component_count(&uf) == 1);
    CHECK(uf.rank[0] == 2);
    CHECK(uf.size[0] == 4);
    check_structure_at(&uf, __LINE__);
    uf_free(&uf);
}

/* The tie is symmetric: whichever root is found second goes under the first. */
static void test_second_under_first(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 4));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf_union(&uf, 2, 3));
    CHECK(uf_union(&uf, 3, 1));
    CHECK(uf_find(&uf, 0) == 2);
    CHECK(uf_find(&uf, 1) == 2);
    CHECK(uf.parent[0] == 2);
    CHECK(uf.rank[2] == 2);
    CHECK(uf.size[2] == 4);
    check_structure_at(&uf, __LINE__);
    uf_free(&uf);
}

/* A rank-2 tree keeps its root against singletons from either argument order. */
static void test_rank_order(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 10));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf_union(&uf, 2, 3));
    CHECK(uf_union(&uf, 1, 3));
    CHECK(uf_rank(&uf, 0) == 2);
    CHECK(uf_tree_size(&uf, 0) == 4);

    CHECK(uf_union(&uf, 4, 0));
    CHECK(uf.parent[4] == 0);
    CHECK(uf_rank(&uf, 0) == 2);
    CHECK(uf_tree_size(&uf, 0) == 5);
    CHECK(uf_tree_size(&uf, 4) == 5);

    CHECK(uf_union(&uf, 0, 5));
    CHECK(uf.parent[5] == 0);
    CHECK(uf_rank(&uf, 5) == 2);
    CHECK(uf_tree_size(&uf, 0) == 6);
    check_structure_at(&uf, __LINE__);
    uf_free(&uf);
}

static void test_connected_and_count(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, SINGLETON_ELEMENTS));
    CHECK(!uf_connected(&uf, 0, 1));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf_connected(&uf, 0, 1));
    CHECK(uf_component_count(&uf) == 5);

    CHECK(uf_union(&uf, 2, 3));
    CHECK(uf_union(&uf, 1, 2));
    CHECK(uf_connected(&uf, 0, 3));
    CHECK(!uf_connected(&uf, 0, 4));
    CHECK(uf_component_count(&uf) == 3);

    CHECK(uf_union(&uf, 4, 5));
    CHECK(uf_component_count(&uf) == 2);
    CHECK(!uf_union(&uf, 5, 4));
    CHECK(uf_component_count(&uf) == 2);

    CHECK(uf_union(&uf, 5, 0));
    CHECK(uf_component_count(&uf) == 1);
    CHECK(uf_connected(&uf, 0, 5));
    check_structure_at(&uf, __LINE__);
    check_components_at(&uf, __LINE__);
    uf_free(&uf);
}

static void test_diagnostics(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 9));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf_union(&uf, 2, 3));
    CHECK(uf_union(&uf, 1, 3));
    CHECK(uf_rank(&uf, 0) == 2);
    CHECK(uf_rank(&uf, 1) == 2);
    CHECK(uf_rank(&uf, 2) == 2);
    CHECK(uf_rank(&uf, 3) == 2);
    CHECK(uf_tree_size(&uf, 0) == 4);
    CHECK(uf_tree_size(&uf, 2) == 4);
    CHECK(uf_tree_size(&uf, 3) == 4);
    CHECK(uf_rank(&uf, 4) == 0);
    CHECK(uf_tree_size(&uf, 4) == 1);
    CHECK(uf_tree_size(&uf, 8) == 1);
    check_structure_at(&uf, __LINE__);
    uf_free(&uf);
}

/* Mixed unions over a medium forest: the sizes of the trees must agree with a
 * direct count of their members. */
static void test_tree_sizes(void)
{
    UnionFind uf;
    int index;

    CHECK(uf_init(&uf, MEDIUM_ELEMENTS));
    for (index = 0; index + 1 < MEDIUM_ELEMENTS; index += 2)
        CHECK(uf_union(&uf, index, index + 1));
    for (index = 0; index + 3 < MEDIUM_ELEMENTS; index += 4)
        CHECK(uf_union(&uf, index, index + 2));
    for (index = 0; index < MEDIUM_ELEMENTS; ++index)
        (void)uf_union(&uf, index, MEDIUM_ELEMENTS - 1 - index);
    CHECK(uf_union(&uf, 0, MEDIUM_ELEMENTS / 2));
    CHECK(uf_component_count(&uf) == 1);
    check_structure_at(&uf, __LINE__);
    check_components_at(&uf, __LINE__);
    uf_free(&uf);
}

static void test_out_of_range(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 3));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf_component_count(&uf) == 2);

    CHECK(uf_find(&uf, -1) == -1);
    CHECK(uf_find(&uf, 3) == -1);
    CHECK(uf_find(&uf, 1000000) == -1);
    CHECK(uf_rank(&uf, -1) == -1);
    CHECK(uf_rank(&uf, 3) == -1);
    CHECK(uf_tree_size(&uf, -1) == -1);
    CHECK(uf_tree_size(&uf, 3) == -1);
    CHECK(!uf_connected(&uf, 0, 3));
    CHECK(!uf_connected(&uf, 3, 0));
    CHECK(!uf_connected(&uf, -1, 0));
    CHECK(!uf_union(&uf, 0, 3));
    CHECK(!uf_union(&uf, 3, 0));
    CHECK(!uf_union(&uf, -1, 1));
    CHECK(uf_component_count(&uf) == 2);
    CHECK(uf.parent[1] == 0);
    check_structure_at(&uf, __LINE__);

    uf_free(&uf);
    /* Every call on the freed structure fails cleanly, and a second free is
     * safe because the pointers are NULL. */
    CHECK(uf_find(&uf, 0) == -1);
    CHECK(uf_rank(&uf, 0) == -1);
    CHECK(uf_tree_size(&uf, 0) == -1);
    CHECK(!uf_union(&uf, 0, 1));
    CHECK(!uf_connected(&uf, 0, 0));
    CHECK(uf_component_count(&uf) == 0);
    uf_free(&uf);
    check_zeroed_at(&uf, __LINE__);
}

static void test_free_and_reuse(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 4));
    CHECK(uf_union(&uf, 0, 1));
    uf_free(&uf);
    check_zeroed_at(&uf, __LINE__);
    uf_free(&uf);
    check_zeroed_at(&uf, __LINE__);

    CHECK(uf_init(&uf, 3));
    CHECK(uf.elements == 3);
    CHECK(uf_component_count(&uf) == 3);
    CHECK(!uf_connected(&uf, 0, 1));
    check_structure_at(&uf, __LINE__);
    uf_free(&uf);
}

/* The operations and values the demo prints, checked as a unit. */
static void test_demo_contract(void)
{
    UnionFind uf;

    CHECK(uf_init(&uf, 6));
    CHECK(uf_union(&uf, 0, 1));
    CHECK(uf_component_count(&uf) == 5);
    CHECK(uf_union(&uf, 2, 3));
    CHECK(uf_component_count(&uf) == 4);
    CHECK(uf_union(&uf, 1, 3));
    CHECK(uf_component_count(&uf) == 3);
    CHECK(!uf_union(&uf, 0, 3));
    CHECK(uf_component_count(&uf) == 3);
    CHECK(uf_union(&uf, 4, 5));
    CHECK(uf_component_count(&uf) == 2);
    CHECK(uf_connected(&uf, 0, 2));
    CHECK(!uf_connected(&uf, 0, 4));
    CHECK(uf_union(&uf, 0, 5));
    CHECK(uf_component_count(&uf) == 1);
    CHECK(uf_find(&uf, 0) == 0);
    CHECK(uf_find(&uf, 5) == 0);
    CHECK(uf_rank(&uf, 0) == 2);
    CHECK(uf_tree_size(&uf, 0) == 6);
    CHECK(uf_tree_size(&uf, 5) == 6);
    check_structure_at(&uf, __LINE__);
    check_components_at(&uf, __LINE__);
    uf_free(&uf);
}

/* 100,000 random union and connected calls against the parent-array model. */
static void test_random_differential(void)
{
    UnionFind uf;
    int step;

    CHECK(uf_init(&uf, RANDOM_ELEMENTS));
    model_reset(RANDOM_ELEMENTS);
    for (step = 0; step < RANDOM_OPS; ++step) {
        int a = (int)next_below(RANDOM_ELEMENTS);
        int b = (int)next_below(RANDOM_ELEMENTS);

        if (next_below(100) < 55) {
            int model_root_a = model_find(a);
            int model_root_b = model_find(b);
            bool expected = model_root_a != model_root_b;

            CHECK(uf_union(&uf, a, b) == expected);
            if (expected) {
                model_parent[model_root_a] = model_root_b;
                model_count--;
            }
        } else {
            CHECK(uf_connected(&uf, a, b) ==
                  (model_find(a) == model_find(b)));
        }
        CHECK(uf_component_count(&uf) == model_count);
        if ((step + 1) % CHECK_EVERY_OPS == 0) {
            check_structure_at(&uf, __LINE__);
            check_partition_at(&uf, __LINE__);
        }
        if (failures != 0)
            break;
    }
    check_structure_at(&uf, __LINE__);
    check_partition_at(&uf, __LINE__);
    uf_free(&uf);
}

int main(void)
{
    test_init_validation();
    test_singletons();
    test_find_compression();
    test_figure_compression();
    test_union_by_rank();
    test_second_under_first();
    test_rank_order();
    test_connected_and_count();
    test_diagnostics();
    test_tree_sizes();
    test_out_of_range();
    test_free_and_reuse();
    test_demo_contract();
    test_random_differential();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_union_find: all tests passed");
    return EXIT_SUCCESS;
}
