/* skip_list.c - a probabilistic skip list over unique int keys.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic skip_list.c -o skip_list
 *
 * Every node, including the head sentinel, stores a fixed array of
 * SKIP_LIST_MAX_LEVEL forward pointers, so no node allocates a variable number
 * of them. forward[i] is the next node on level i, and a node with generated
 * level L is linked on levels 0 to L - 1. The head sentinel starts with all 32
 * pointers NULL and is linked on every level the list currently uses.
 *
 * The level generator is the xorshift64 stream: the state is seeded with
 * SKIP_LIST_SEED, each successful insert draws once, and the level starts at 1
 * and is promoted while the low two bits of the draw are zero. That is a
 * promotion probability of 1/4 and a hard cap of 32 levels, which is Redis's
 * choice. The stream is fixed, so every platform produces the same levels for
 * the same insert sequence.
 *
 * The comparisons field counts the key comparisons the operations perform. It
 * can be reset, which is what the lookup experiment does before it measures
 * the searches.
 *
 * main() prints the demo whose output the article checks byte for byte. The
 * demo never prints a level, so its output is the same whatever the generator
 * produces.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define SKIP_LIST_MAX_LEVEL 32
#define SKIP_LIST_SEED 88172645463325252ULL

typedef struct SkipNode {
    int              key;
    unsigned char    level;
    struct SkipNode *forward[SKIP_LIST_MAX_LEVEL];
} SkipNode;

typedef struct {
    SkipNode          *head;
    int                level;
    size_t             size;
    unsigned long long rng;
    size_t             comparisons;
} SkipList;

/* One node with all 32 forward pointers NULL. The level is stored because the
 * level experiment counts the nodes whose generated level is at least k. */
static SkipNode *sl_new_node(int key, unsigned char level)
{
    SkipNode *node = malloc(sizeof *node);
    int index;

    if (node == NULL)
        return NULL;
    node->key = key;
    node->level = level;
    for (index = 0; index < SKIP_LIST_MAX_LEVEL; ++index)
        node->forward[index] = NULL;
    return node;
}

/* An empty list: a head sentinel, level 1, size 0, the seed and no
 * comparisons. Returns false when the sentinel cannot be allocated and leaves
 * a zeroed structure that sl_free accepts. */
bool sl_init(SkipList *list)
{
    list->head = NULL;
    list->level = 0;
    list->size = 0;
    list->rng = SKIP_LIST_SEED;
    list->comparisons = 0;
    list->head = sl_new_node(0, (unsigned char)SKIP_LIST_MAX_LEVEL);
    if (list->head == NULL)
        return false;
    list->level = 1;
    return true;
}

/* Frees every node and leaves a zeroed structure that can be initialized
 * again. The sentinel is the first node on level 0, so the chain visits the
 * whole list. */
void sl_free(SkipList *list)
{
    SkipNode *node = list->head;

    while (node != NULL) {
        SkipNode *next = node->forward[0];

        free(node);
        node = next;
    }
    list->head = NULL;
    list->level = 0;
    list->size = 0;
    list->rng = SKIP_LIST_SEED;
    list->comparisons = 0;
}

/* The next value of the seeded xorshift64 stream, with 64-bit wraparound. */
static unsigned long long sl_next(SkipList *list)
{
    list->rng ^= list->rng << 13;
    list->rng ^= list->rng >> 7;
    list->rng ^= list->rng << 17;
    return list->rng;
}

/* Level 1, promoted once for each draw whose low two bits are zero, capped at
 * SKIP_LIST_MAX_LEVEL. One draw per call. */
static int sl_random_level(SkipList *list)
{
    int level = 1;

    while (level < SKIP_LIST_MAX_LEVEL && (sl_next(list) & 3ULL) == 0)
        ++level;
    return level;
}

/* The last node before key on every level is kept in update, which is what
 * insertion and deletion need to relink. Every non-NULL forward pointer the
 * descent inspects costs one key comparison, including the pointer that ends
 * the walk on a level; the equality test after the descent is not counted. */
static void sl_search_links(SkipList *list, int key,
                            SkipNode *update[SKIP_LIST_MAX_LEVEL])
{
    SkipNode *node = list->head;
    int level;

    for (level = list->level - 1; level >= 0; --level) {
        while (node->forward[level] != NULL) {
            list->comparisons++;
            if (node->forward[level]->key < key)
                node = node->forward[level];
            else
                break;
        }
        update[level] = node;
    }
}

/* Inserts a unique key with a generated level and links it on every level up
 * to that level. Returns false for a duplicate or a failed allocation and
 * changes nothing then. */
bool sl_insert(SkipList *list, int key)
{
    SkipNode *update[SKIP_LIST_MAX_LEVEL] = {NULL};
    SkipNode *fresh;
    int new_level;
    int index;

    if (list->head == NULL)
        return false;
    sl_search_links(list, key, update);
    if (update[0]->forward[0] != NULL && update[0]->forward[0]->key == key)
        return false;
    new_level = sl_random_level(list);
    fresh = sl_new_node(key, (unsigned char)new_level);
    if (fresh == NULL)
        return false;
    if (new_level > list->level) {
        for (index = list->level; index < new_level; ++index)
            update[index] = list->head;
        list->level = new_level;
    }
    for (index = 0; index < new_level; ++index) {
        fresh->forward[index] = update[index]->forward[index];
        update[index]->forward[index] = fresh;
    }
    list->size++;
    return true;
}

/* Searches from the top level down and counts one comparison for every
 * non-NULL forward pointer it inspects. The descent ends on the last node
 * before the key on level 0, so the equality test below is not counted. */
bool sl_contains(SkipList *list, int key)
{
    SkipNode *node;
    int level;

    if (list->head == NULL)
        return false;
    node = list->head;
    for (level = list->level - 1; level >= 0; --level) {
        while (node->forward[level] != NULL) {
            list->comparisons++;
            if (node->forward[level]->key < key)
                node = node->forward[level];
            else
                break;
        }
    }
    return node->forward[0] != NULL && node->forward[0]->key == key;
}

/* Unlinks the key from every level, frees the node and lowers the list level
 * while the top level is empty. Returns false when the key is absent. */
bool sl_erase(SkipList *list, int key)
{
    SkipNode *update[SKIP_LIST_MAX_LEVEL] = {NULL};
    SkipNode *victim;
    int index;

    if (list->head == NULL)
        return false;
    sl_search_links(list, key, update);
    victim = update[0]->forward[0];
    if (victim == NULL || victim->key != key)
        return false;
    for (index = 0; index < list->level; ++index) {
        if (update[index]->forward[index] == victim)
            update[index]->forward[index] = victim->forward[index];
    }
    free(victim);
    list->size--;
    while (list->level > 1 && list->head->forward[list->level - 1] == NULL)
        --list->level;
    return true;
}

/* The number of keys in the list. */
size_t sl_size(const SkipList *list)
{
    return list->size;
}

/* The number of levels the list currently uses, 1..SKIP_LIST_MAX_LEVEL. */
int sl_max_level(const SkipList *list)
{
    return list->level;
}

/* The smallest key, false on an empty or freed list. */
bool sl_min(const SkipList *list, int *key)
{
    if (list->head == NULL || list->head->forward[0] == NULL)
        return false;
    *key = list->head->forward[0]->key;
    return true;
}

/* The largest key, false on an empty or freed list. */
bool sl_max(const SkipList *list, int *key)
{
    const SkipNode *node;

    if (list->head == NULL || list->head->forward[0] == NULL)
        return false;
    node = list->head->forward[0];
    while (node->forward[0] != NULL)
        node = node->forward[0];
    *key = node->key;
    return true;
}

/* Copies the keys in ascending order into out, at most capacity of them, and
 * returns the number written. */
size_t sl_inorder(const SkipList *list, int *out, size_t capacity)
{
    const SkipNode *node;
    size_t count = 0;

    if (list->head == NULL)
        return 0;
    node = list->head->forward[0];
    while (node != NULL && count < capacity) {
        out[count] = node->key;
        count++;
        node = node->forward[0];
    }
    return count;
}

/* The key comparisons performed since the last reset. */
size_t sl_comparisons(const SkipList *list)
{
    return list->comparisons;
}

/* Zeroes the comparison counter so an experiment can measure one phase. */
void sl_reset_comparisons(SkipList *list)
{
    list->comparisons = 0;
}

static const char *demo_bool(bool value)
{
    return value ? "true" : "false";
}

static void demo_fail(const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    exit(EXIT_FAILURE);
}

static void demo_print_inorder(const SkipList *list)
{
    int keys[8];
    size_t count = sl_inorder(list, keys, sizeof keys / sizeof keys[0]);
    size_t index;

    fputs("inorder:", stdout);
    for (index = 0; index < count; ++index)
        printf(" %d", keys[index]);
    putchar('\n');
}

/* The structural checks behind the final "all checks pass": every node on
 * level 0 in ascending order, one node per size count, every generated level
 * inside 1..32, every unused forward pointer NULL, every level chain a sorted
 * subsequence of level 0, and the maintained list level the highest one with a
 * node. The comparison counter is reset and checked here too. */
static bool demo_check(SkipList *list)
{
    const SkipNode *node;
    size_t counted = 0;
    int level;
    int min_key;
    int max_key;
    int keys[8];
    size_t written;

    if (list->head == NULL || list->level < 1 ||
        list->level > SKIP_LIST_MAX_LEVEL)
        return false;
    if (list->size == 0) {
        if (list->head->forward[0] != NULL)
            return false;
    } else if (list->head->forward[list->level - 1] == NULL) {
        return false;
    }
    for (node = list->head->forward[0]; node != NULL; node = node->forward[0]) {
        if (node->level < 1 || node->level > SKIP_LIST_MAX_LEVEL)
            return false;
        for (level = node->level; level < SKIP_LIST_MAX_LEVEL; ++level) {
            if (node->forward[level] != NULL)
                return false;
        }
        counted++;
    }
    if (counted != list->size)
        return false;
    for (level = 0; level < list->level; ++level) {
        int previous = 0;
        bool first = true;

        for (node = list->head->forward[level]; node != NULL;
             node = node->forward[level]) {
            if ((int)node->level <= level)
                return false;
            if (!first && node->key <= previous)
                return false;
            previous = node->key;
            first = false;
        }
    }
    if (!sl_min(list, &min_key) || !sl_max(list, &max_key))
        return false;
    if (min_key != 1 || max_key != 5)
        return false;
    written = sl_inorder(list, keys, sizeof keys / sizeof keys[0]);
    if (written != 4 || keys[0] != 1 || keys[1] != 2 || keys[2] != 4 ||
        keys[3] != 5)
        return false;
    sl_reset_comparisons(list);
    if (sl_comparisons(list) != 0)
        return false;
    if (sl_contains(list, 3))
        return false;
    if (sl_comparisons(list) == 0)
        return false;
    if (!sl_contains(list, 1) || !sl_contains(list, 2) ||
        !sl_contains(list, 4) || !sl_contains(list, 5))
        return false;
    if (sl_contains(list, 99) || sl_contains(list, 0))
        return false;
    return true;
}

int main(void)
{
    SkipList list;
    int min_key = 0;
    int max_key = 0;
    bool erased;

    if (!sl_init(&list))
        demo_fail("init");
    puts("skip list: insert, search and delete");

    if (!sl_insert(&list, 3) || !sl_insert(&list, 1) ||
        !sl_insert(&list, 2))
        demo_fail("insert 3, 1, 2");
    if (!sl_min(&list, &min_key) || !sl_max(&list, &max_key))
        demo_fail("min and max");
    printf("insert 3, 1, 2 -> size %d, min %d, max %d\n",
           (int)sl_size(&list), min_key, max_key);

    printf("search 2 -> %s, search 4 -> %s\n",
           demo_bool(sl_contains(&list, 2)),
           demo_bool(sl_contains(&list, 4)));

    if (!sl_insert(&list, 5) || !sl_insert(&list, 4))
        demo_fail("insert 5, 4");
    printf("insert 5, 4 -> size %d\n", (int)sl_size(&list));
    demo_print_inorder(&list);

    erased = sl_erase(&list, 3);
    printf("delete 3 -> %s, size %d\n", demo_bool(erased),
           (int)sl_size(&list));

    if (!sl_min(&list, &min_key) || !sl_max(&list, &max_key))
        demo_fail("min and max after delete");
    printf("search 3 -> %s, min %d, max %d\n",
           demo_bool(sl_contains(&list, 3)), min_key, max_key);
    demo_print_inorder(&list);

    erased = sl_erase(&list, 99);
    if (erased)
        demo_fail("delete 99 must fail");
    if (!demo_check(&list))
        demo_fail("final checks");
    printf("delete 99 -> false, size %d, all checks pass\n",
           (int)sl_size(&list));

    sl_free(&list);
    return EXIT_SUCCESS;
}
