/* test_dlist.c - tests for src/dlist.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_dlist.c -o test_dlist
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * A plain int vector is the model. Every random operation is applied to the
 * list and to the model and the results are compared: the size, empty(), the
 * two ends, and after every 1,000 operations the whole sequence in both
 * directions plus the ring invariants. The model is capped at 900 values so its
 * O(n) edits stay cheap; a separate test builds a 10,000 node list and removes
 * every node through its handle. The random tests use a fixed xorshift seed, so
 * every platform sees the same operation sequence.
 */
#define main dlist_demo_main
#include "../src/dlist.c"
#undef main

#include <stdint.h>
#include <string.h>

enum {
    OPS = 100000,
    CHECK_EVERY_OPS = 1000,
    MODEL_SLOTS = 1024,
    MODEL_LIMIT = 900,
    BIG_SIZE = 10000,
    REMOVE_CHECK_EVERY = 100,
    SMALL_CAPACITY = 64,
    ROTATION_SIZE = 37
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

/* The model: a plain int vector with the same operations. */
static int model[MODEL_SLOTS];
static size_t model_size;

static size_t model_find(int value)
{
    size_t index;
    for (index = 0; index < model_size; ++index) {
        if (model[index] == value)
            return index;
    }
    return SIZE_MAX;
}

static void model_insert_at(size_t at, int value)
{
    memmove(&model[at + 1], &model[at], (model_size - at) * sizeof model[0]);
    model[at] = value;
    model_size++;
}

static void model_remove_at(size_t at)
{
    memmove(&model[at], &model[at + 1],
            (model_size - at - 1) * sizeof model[0]);
    model_size--;
}

static bool model_pop_front(int *value)
{
    if (model_size == 0)
        return false;
    *value = model[0];
    model_remove_at(0);
    return true;
}

static bool model_pop_back(int *value)
{
    if (model_size == 0)
        return false;
    model_size--;
    *value = model[model_size];
    return true;
}

static void model_rotate_left(size_t count)
{
    size_t steps = model_size == 0 ? 0 : count % model_size;
    int moved[MODEL_SLOTS];
    if (steps == 0)
        return;
    memcpy(moved, model, steps * sizeof model[0]);
    memmove(&model[0], &model[steps], (model_size - steps) * sizeof model[0]);
    memcpy(&model[model_size - steps], moved, steps * sizeof model[0]);
}

/* The ring invariants: the sentinel points at the two ends, every node's two
 * neighbours point back, and both walks reach the sentinel after exactly size
 * nodes. */
static void check_ring_at(const DlList *list, int line)
{
    const DlNode *sentinel = &list->sentinel;
    const DlNode *node;
    size_t forward_count = 0;
    size_t reverse_count = 0;

    check(sentinel->next->prev == sentinel, "sentinel.next->prev == sentinel",
          line);
    check(sentinel->prev->next == sentinel, "sentinel.prev->next == sentinel",
          line);
    check((sentinel->next == sentinel) == (list->size == 0),
          "the empty ring agrees with size", line);
    for (node = sentinel->next; node != sentinel; node = node->next) {
        if (forward_count >= list->size) {
            check(false, "the forward walk returns to the sentinel", line);
            return;
        }
        check(node->next->prev == node, "node.next->prev == node", line);
        check(node->prev->next == node, "node.prev->next == node", line);
        forward_count++;
    }
    check(forward_count == list->size, "the forward walk length == size", line);
    for (node = sentinel->prev; node != sentinel; node = node->prev) {
        if (reverse_count >= list->size) {
            check(false, "the reverse walk returns to the sentinel", line);
            break;
        }
        reverse_count++;
    }
    check(reverse_count == list->size, "the reverse walk length == size", line);
}
#define CHECK_RING(list) check_ring_at((list), __LINE__)

/* Compares every value of a short list with an expected sequence in both
 * directions, and checks the ring. */
static void check_sequence_at(const DlList *list, const int *expected,
                              size_t count, int line)
{
    int values[SMALL_CAPACITY];
    int reversed[SMALL_CAPACITY];
    size_t got;
    size_t index;

    check(list->size == count, "size matches the expected sequence", line);
    got = dlist_forward(list, values, (size_t)SMALL_CAPACITY);
    check(got == count, "forward walk length matches the expected sequence",
          line);
    for (index = 0; index < count && index < got; ++index) {
        check(values[index] == expected[index],
              "forward value matches the expected sequence", line);
    }
    got = dlist_reverse(list, reversed, (size_t)SMALL_CAPACITY);
    check(got == count, "reverse walk length matches the expected sequence",
          line);
    for (index = 0; index < count && index < got; ++index) {
        check(reversed[index] == expected[count - 1 - index],
              "reverse value matches the expected sequence", line);
    }
    check_ring_at(list, line);
}
#define CHECK_SEQUENCE(list, expected, count) \
    check_sequence_at((list), (expected), (count), __LINE__)

/* Compares the whole list with the whole model, in both directions. */
static void check_matches_model_at(const DlList *list, int line)
{
    int *values;
    int two[2];
    size_t got;
    size_t index;
    int first;
    int last;

    check(list->size == model_size, "size matches the model", line);
    check((list->size == 0) == (model_size == 0), "empty matches the model",
          line);
    if (model_size == 0) {
        int value;
        check(!dlist_front(list, &value), "front absent on the empty list",
              line);
        check(!dlist_back(list, &value), "back absent on the empty list",
              line);
        check_ring_at(list, line);
        return;
    }
    check(dlist_front(list, &first) && first == model[0],
          "front matches the model", line);
    check(dlist_back(list, &last) && last == model[model_size - 1],
          "back matches the model", line);
    values = malloc(2 * model_size * sizeof *values);
    check(values != NULL, "scratch array allocated", line);
    if (values == NULL)
        return;
    got = dlist_forward(list, values, model_size);
    check(got == model_size, "forward walk length matches the model", line);
    for (index = 0; index < got; ++index) {
        check(values[index] == model[index], "forward walk matches the model",
              line);
    }
    got = dlist_reverse(list, values + model_size, model_size);
    check(got == model_size, "reverse walk length matches the model", line);
    for (index = 0; index < got; ++index) {
        check(values[model_size + index] == model[model_size - 1 - index],
              "reverse walk matches the model", line);
        check(values[index] == values[2 * model_size - 1 - index],
              "the reverse walk is the forward walk reversed", line);
    }
    check(dlist_forward(list, two, 2) == (model_size < 2 ? model_size : 2),
          "forward walk honours capacity", line);
    check(dlist_reverse(list, two, 2) == (model_size < 2 ? model_size : 2),
          "reverse walk honours capacity", line);
    check_ring_at(list, line);
    free(values);
}

static void test_empty_list(void)
{
    DlList list;
    int values[2];
    int value = 0;

    dlist_init(&list);
    CHECK(dlist_size(&list) == 0);
    CHECK(dlist_empty(&list));
    CHECK(!dlist_front(&list, &value));
    CHECK(!dlist_back(&list, &value));
    CHECK(!dlist_pop_front(&list, &value));
    CHECK(!dlist_pop_back(&list, &value));
    CHECK(dlist_find(&list, 5) == NULL);
    CHECK(!dlist_insert_before(&list, 5, 6));
    CHECK(!dlist_insert_after(&list, 5, 6));
    CHECK(!dlist_remove(&list, 5));
    CHECK(!dlist_remove_node(&list, NULL));
    CHECK(!dlist_remove_node(&list, &list.sentinel));
    dlist_rotate_left(&list, 7);
    CHECK(dlist_size(&list) == 0);
    CHECK(dlist_forward(&list, values, 2) == 0);
    CHECK(dlist_reverse(&list, values, 2) == 0);
    CHECK_RING(&list);
    dlist_clear(&list);
    CHECK_RING(&list);
}

static void test_single_element(void)
{
    DlList list;
    int value = 0;
    int expected[1];

    dlist_init(&list);
    CHECK(dlist_push_back(&list, 42));
    CHECK(dlist_size(&list) == 1);
    CHECK(!dlist_empty(&list));
    CHECK(dlist_front(&list, &value) && value == 42);
    CHECK(dlist_back(&list, &value) && value == 42);
    expected[0] = 42;
    CHECK_SEQUENCE(&list, expected, 1);
    CHECK(!dlist_remove(&list, 7));
    CHECK(dlist_size(&list) == 1);
    CHECK(dlist_remove(&list, 42));
    CHECK(dlist_empty(&list));
    CHECK_RING(&list);

    CHECK(dlist_push_front(&list, 7));
    CHECK(dlist_pop_back(&list, &value) && value == 7);
    CHECK(dlist_empty(&list));
    CHECK_RING(&list);
    dlist_clear(&list);
}

static void test_ends(void)
{
    DlList list;
    int value = 0;
    int expected[4];

    dlist_init(&list);
    CHECK(dlist_push_back(&list, 1));
    CHECK(dlist_push_back(&list, 2));
    CHECK(dlist_push_back(&list, 3));
    expected[0] = 1;
    expected[1] = 2;
    expected[2] = 3;
    CHECK_SEQUENCE(&list, expected, 3);
    CHECK(dlist_push_front(&list, 0));
    expected[0] = 0;
    expected[1] = 1;
    expected[2] = 2;
    expected[3] = 3;
    CHECK_SEQUENCE(&list, expected, 4);
    CHECK(dlist_pop_front(&list, &value) && value == 0);
    expected[0] = 1;
    expected[1] = 2;
    expected[2] = 3;
    CHECK_SEQUENCE(&list, expected, 3);
    CHECK(dlist_pop_back(&list, &value) && value == 3);
    CHECK(dlist_front(&list, &value) && value == 1);
    CHECK(dlist_back(&list, &value) && value == 2);
    CHECK(dlist_size(&list) == 2);
    dlist_clear(&list);
}

static void test_insert_and_remove(void)
{
    DlList list;
    int expected[6];

    dlist_init(&list);
    CHECK(dlist_push_back(&list, 1));
    CHECK(dlist_push_back(&list, 2));
    CHECK(dlist_push_back(&list, 2));
    CHECK(dlist_push_back(&list, 3));
    expected[0] = 1;
    expected[1] = 2;
    expected[2] = 2;
    expected[3] = 3;
    CHECK_SEQUENCE(&list, expected, 4);
    CHECK(!dlist_insert_before(&list, 9, 8));
    CHECK(dlist_insert_before(&list, 2, 7));
    expected[0] = 1;
    expected[1] = 7;
    expected[2] = 2;
    expected[3] = 2;
    expected[4] = 3;
    CHECK_SEQUENCE(&list, expected, 5);
    CHECK(dlist_insert_after(&list, 2, 8));
    expected[0] = 1;
    expected[1] = 7;
    expected[2] = 2;
    expected[3] = 8;
    expected[4] = 2;
    expected[5] = 3;
    CHECK_SEQUENCE(&list, expected, 6);
    CHECK(dlist_remove(&list, 2));
    expected[0] = 1;
    expected[1] = 7;
    expected[2] = 8;
    expected[3] = 2;
    expected[4] = 3;
    CHECK_SEQUENCE(&list, expected, 5);
    CHECK(!dlist_remove(&list, 99));
    dlist_clear(&list);
}

static void test_node_handles(void)
{
    DlList list;
    DlNode *node;
    int expected[2];

    dlist_init(&list);
    CHECK(dlist_push_back(&list, 10));
    CHECK(dlist_push_back(&list, 20));
    CHECK(dlist_push_back(&list, 30));
    node = dlist_find(&list, 20);
    CHECK(node != NULL);
    if (node != NULL) {
        CHECK(node->value == 20);
        CHECK(dlist_remove_node(&list, node));
    }
    expected[0] = 10;
    expected[1] = 30;
    CHECK_SEQUENCE(&list, expected, 2);
    CHECK(dlist_find(&list, 20) == NULL);
    CHECK(!dlist_remove_node(&list, NULL));
    CHECK(!dlist_remove_node(&list, &list.sentinel));
    CHECK(dlist_find(&list, 999) == NULL);
    dlist_clear(&list);
}

static void test_clear_and_reuse(void)
{
    DlList list;
    int value = 0;
    int index;

    dlist_init(&list);
    for (index = 0; index < 100; ++index)
        CHECK(dlist_push_back(&list, index));
    CHECK(dlist_size(&list) == 100);
    dlist_clear(&list);
    CHECK(dlist_size(&list) == 0);
    CHECK(dlist_empty(&list));
    CHECK(dlist_front(&list, &value) == false);
    CHECK_RING(&list);
    dlist_clear(&list);
    CHECK(dlist_push_back(&list, 5));
    CHECK(dlist_pop_front(&list, &value) && value == 5);
    CHECK(dlist_empty(&list));
    CHECK_RING(&list);
    dlist_clear(&list);
}

static void test_rotation(void)
{
    DlList once;
    DlList many;
    int once_values[ROTATION_SIZE];
    int many_values[ROTATION_SIZE];
    size_t k;
    size_t index;

    for (k = 0; k < 2 * (size_t)ROTATION_SIZE + 3; ++k) {
        dlist_init(&once);
        dlist_init(&many);
        for (index = 0; index < (size_t)ROTATION_SIZE; ++index) {
            CHECK(dlist_push_back(&once, (int)index));
            CHECK(dlist_push_back(&many, (int)index));
        }
        dlist_rotate_left(&once, k);
        for (index = 0; index < k % (size_t)ROTATION_SIZE; ++index)
            dlist_rotate_left(&many, 1);
        CHECK(dlist_forward(&once, once_values, (size_t)ROTATION_SIZE) ==
              (size_t)ROTATION_SIZE);
        CHECK(dlist_forward(&many, many_values, (size_t)ROTATION_SIZE) ==
              (size_t)ROTATION_SIZE);
        for (index = 0; index < (size_t)ROTATION_SIZE; ++index) {
            CHECK(once_values[index] == many_values[index]);
            CHECK(once_values[index] ==
                  (int)((index + k) % (size_t)ROTATION_SIZE));
        }
        CHECK_RING(&once);
        CHECK_RING(&many);
        dlist_clear(&once);
        dlist_clear(&many);
    }

    /* A rotation by exactly the size changes nothing. */
    dlist_init(&once);
    for (index = 0; index < (size_t)ROTATION_SIZE; ++index)
        CHECK(dlist_push_back(&once, (int)index));
    dlist_rotate_left(&once, (size_t)ROTATION_SIZE);
    CHECK(dlist_forward(&once, once_values, (size_t)ROTATION_SIZE) ==
          (size_t)ROTATION_SIZE);
    for (index = 0; index < (size_t)ROTATION_SIZE; ++index)
        CHECK(once_values[index] == (int)index);
    CHECK_RING(&once);
    dlist_clear(&once);
}

/* Builds 10,000 nodes, collects every handle, then removes the nodes in a
 * deterministic shuffled order through remove_node alone. */
static void test_remove_every_node(void)
{
    DlList list;
    DlNode *handles[BIG_SIZE];
    size_t index;

    dlist_init(&list);
    for (index = 0; index < (size_t)BIG_SIZE; ++index)
        CHECK(dlist_push_back(&list, (int)index));
    for (index = 0; index < (size_t)BIG_SIZE; ++index) {
        handles[index] = dlist_find(&list, (int)index);
        CHECK(handles[index] != NULL);
    }
    for (index = 0; index < (size_t)BIG_SIZE; ++index) {
        size_t other = index + next_below((unsigned)((size_t)BIG_SIZE - index));
        DlNode *swap = handles[index];
        handles[index] = handles[other];
        handles[other] = swap;
    }
    for (index = 0; index < (size_t)BIG_SIZE; ++index) {
        CHECK(dlist_remove_node(&list, handles[index]));
        CHECK(dlist_size(&list) == (size_t)BIG_SIZE - 1 - index);
        if (index % REMOVE_CHECK_EVERY == 0)
            CHECK_RING(&list);
    }
    CHECK(dlist_empty(&list));
    CHECK_RING(&list);
    dlist_clear(&list);
}

static void test_demo_contract(void)
{
    DlList list;
    int expected[4];
    int value = 0;

    dlist_init(&list);
    CHECK(dlist_push_back(&list, 30));
    CHECK(dlist_push_back(&list, 10));
    CHECK(dlist_push_back(&list, 20));
    expected[0] = 30;
    expected[1] = 10;
    expected[2] = 20;
    CHECK_SEQUENCE(&list, expected, 3);
    CHECK(dlist_push_front(&list, 5));
    expected[0] = 5;
    expected[1] = 30;
    expected[2] = 10;
    expected[3] = 20;
    CHECK_SEQUENCE(&list, expected, 4);
    CHECK(dlist_front(&list, &value) && value == 5);
    CHECK(dlist_back(&list, &value) && value == 20);
    CHECK(dlist_remove(&list, 30));
    expected[0] = 5;
    expected[1] = 10;
    expected[2] = 20;
    CHECK_SEQUENCE(&list, expected, 3);
    CHECK(dlist_insert_before(&list, 10, 7));
    expected[0] = 5;
    expected[1] = 7;
    expected[2] = 10;
    expected[3] = 20;
    CHECK_SEQUENCE(&list, expected, 4);
    CHECK(dlist_pop_front(&list, &value) && value == 5);
    expected[0] = 7;
    expected[1] = 10;
    expected[2] = 20;
    CHECK_SEQUENCE(&list, expected, 3);
    CHECK(dlist_pop_back(&list, &value) && value == 20);
    expected[0] = 7;
    expected[1] = 10;
    CHECK_SEQUENCE(&list, expected, 2);
    dlist_rotate_left(&list, 1);
    expected[0] = 10;
    expected[1] = 7;
    CHECK_SEQUENCE(&list, expected, 2);
    dlist_clear(&list);
    CHECK(dlist_size(&list) == 0);
    CHECK(dlist_empty(&list));
    CHECK_RING(&list);
}

/* 100,000 random operations against the vector model. The operation mix
 * covers pushes and pops at both ends, insert before and after, remove by value
 * and by node, rotation and clear; when the model reaches MODEL_LIMIT the mix
 * is forced to removals so the fixed model array cannot overflow. */
static void test_differential_random(void)
{
    DlList list;
    size_t step;
    int got = 0;

    model_size = 0;
    dlist_init(&list);
    for (step = 0; step < (size_t)OPS; ++step) {
        unsigned action = next_below(100);
        if (model_size >= (size_t)MODEL_LIMIT) {
            unsigned shrink = next_below(4);
            action = shrink == 0 ? 50 : (shrink == 1 ? 62 : (shrink == 2 ? 90 : 94));
        }
        if (action < 25) {
            int pushed = (int)next_below(1000) + 1;
            CHECK(dlist_push_back(&list, pushed));
            model[model_size++] = pushed;
        } else if (action < 50) {
            int pushed = (int)next_below(1000) + 1;
            CHECK(dlist_push_front(&list, pushed));
            model_insert_at(0, pushed);
        } else if (action < 62) {
            bool expected;
            int expected_value = 0;
            expected = model_pop_front(&expected_value);
            CHECK(dlist_pop_front(&list, &got) == expected);
            if (expected)
                CHECK(got == expected_value);
        } else if (action < 74) {
            bool expected;
            int expected_value = 0;
            expected = model_pop_back(&expected_value);
            CHECK(dlist_pop_back(&list, &got) == expected);
            if (expected)
                CHECK(got == expected_value);
        } else if (action < 82) {
            size_t at;
            int target = (int)next_below(1000) + 1;
            int new_value = (int)next_below(1000) + 1;
            at = model_find(target);
            CHECK(dlist_insert_before(&list, target, new_value) ==
                  (at != SIZE_MAX));
            if (at != SIZE_MAX)
                model_insert_at(at, new_value);
        } else if (action < 90) {
            size_t at;
            int target = (int)next_below(1000) + 1;
            int new_value = (int)next_below(1000) + 1;
            at = model_find(target);
            CHECK(dlist_insert_after(&list, target, new_value) ==
                  (at != SIZE_MAX));
            if (at != SIZE_MAX)
                model_insert_at(at + 1, new_value);
        } else if (action < 94) {
            size_t at;
            int target = (int)next_below(1000) + 1;
            at = model_find(target);
            CHECK(dlist_remove(&list, target) == (at != SIZE_MAX));
            if (at != SIZE_MAX)
                model_remove_at(at);
        } else if (action < 97) {
            if (model_size > 0) {
                size_t at = next_below((unsigned)model_size);
                int target = model[at];
                DlNode *node = dlist_find(&list, target);
                CHECK(node != NULL);
                if (node != NULL)
                    CHECK(dlist_remove_node(&list, node));
                model_remove_at(model_find(target));
            } else {
                CHECK(!dlist_remove_node(&list, NULL));
            }
        } else if (action < 99) {
            size_t count = next_below((unsigned)(2 * model_size + 3));
            dlist_rotate_left(&list, count);
            model_rotate_left(count);
        } else {
            dlist_clear(&list);
            model_size = 0;
        }
        CHECK(dlist_size(&list) == model_size);
        CHECK(dlist_empty(&list) == (model_size == 0));
        if (model_size > 0) {
            CHECK(dlist_front(&list, &got) && got == model[0]);
            CHECK(dlist_back(&list, &got) && got == model[model_size - 1]);
        } else {
            CHECK(!dlist_front(&list, &got));
            CHECK(!dlist_back(&list, &got));
        }
        if ((step + 1) % (size_t)CHECK_EVERY_OPS == 0)
            check_matches_model_at(&list, __LINE__);
    }
    CHECK(dlist_size(&list) == model_size);
    check_matches_model_at(&list, __LINE__);
    dlist_clear(&list);
    CHECK_RING(&list);
}

int main(void)
{
    test_empty_list();
    test_single_element();
    test_ends();
    test_insert_and_remove();
    test_node_handles();
    test_clear_and_reuse();
    test_rotation();
    test_remove_every_node();
    test_demo_contract();
    test_differential_random();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("dlist: all tests passed");
    return EXIT_SUCCESS;
}
