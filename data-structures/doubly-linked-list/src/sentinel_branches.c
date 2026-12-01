/* sentinel_branches.c - the branch count of the circular sentinel ring against
 * a head/tail list with null checks.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic sentinel_branches.c
 *        -o sentinel_branches
 *
 * Both lists hold int values and support the same five operations: push_back,
 * push_front, pop_front, pop_back and remove_node. The workload is a fixed plan
 * of 200,000 operations, generated before either run from a fixed xorshift
 * seed; the same plan runs against both lists, and the size band in the plan
 * generator keeps every pop and every remove_node successful. The workload
 * records every value it removes and the final forward walk, so the two runs
 * must end with the same checksum and the same final list.
 *
 * The counter: every conditional evaluated inside the list functions goes
 * through the COUNTED macro, which increments branch_checks and then evaluates
 * the condition once. The && and || short-circuit rules therefore decide which
 * conditions are evaluated, exactly as they do in production. The node
 * allocator, the five operations, the forward walk and the clear function are
 * instrumented; the plan generator, the workload loop and the workload's
 * bookkeeping are not. The count is reset at the start of each run and read
 * after the clear, so both variants are measured from the same empty state
 * through the same 200,000 operations plus the identical final walk.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum {
    OPERATIONS = 200000,
    MIN_SIZE = 1000,
    MAX_SIZE = 4000,
    VALUE_LIMIT = OPERATIONS,      /* at most one unique value per push */
    FINAL_CAPACITY = MAX_SIZE + 2
};

typedef struct BranchNode {
    int value;
    struct BranchNode *prev;
    struct BranchNode *next;
} BranchNode;

typedef struct {
    BranchNode sentinel;
    size_t size;
} SentinelRing;

typedef struct {
    BranchNode *head;
    BranchNode *tail;
    size_t size;
} NullList;

/* The one counter both instrumented implementations share. It is reset between
 * the two runs, so each row of the table reports its own variant. */
static unsigned long long branch_checks = 0;

/* COUNTED evaluates its argument exactly once, so the compiler's normal
 * short-circuit rules apply to the && and || around it. */
#define COUNTED(cond) (branch_checks++, (cond))

/* Both variants allocate their nodes here. The allocation test is the only
 * conditional every push has in common, and it is counted the same way in both
 * runs. The experiment runs out of memory as a hard failure: a list operation
 * that cannot allocate a node stops the program instead of returning false. */
static BranchNode *branch_node_new(int value)
{
    BranchNode *node = malloc(sizeof *node);
    if (COUNTED(node == NULL)) {
        fputs("out of memory\n", stderr);
        exit(EXIT_FAILURE);
    }
    node->value = value;
    node->prev = NULL;
    node->next = NULL;
    return node;
}

/* The circular sentinel ring: the sentinel is embedded in the list and is
 * never a stored value. An empty ring is sentinel.next == sentinel.prev ==
 * sentinel, so no operation has to check for an end. */
static void sentinel_init(void *state)
{
    SentinelRing *list = state;
    list->sentinel.prev = &list->sentinel;
    list->sentinel.next = &list->sentinel;
    list->size = 0;
}

static void sentinel_link_before(BranchNode *node, BranchNode *before)
{
    node->prev = before->prev;
    node->next = before;
    before->prev->next = node;
    before->prev = node;
}

static void sentinel_unlink(BranchNode *node)
{
    node->prev->next = node->next;
    node->next->prev = node->prev;
}

static BranchNode *sentinel_push_back(void *state, int value)
{
    SentinelRing *list = state;
    BranchNode *node = branch_node_new(value);
    sentinel_link_before(node, &list->sentinel);
    list->size++;
    return node;
}

static BranchNode *sentinel_push_front(void *state, int value)
{
    SentinelRing *list = state;
    BranchNode *node = branch_node_new(value);
    sentinel_link_before(node, list->sentinel.next);
    list->size++;
    return node;
}

static bool sentinel_pop_front(void *state, int *value)
{
    SentinelRing *list = state;
    BranchNode *first;
    if (COUNTED(list->size == 0))
        return false;
    first = list->sentinel.next;
    *value = first->value;
    sentinel_unlink(first);
    free(first);
    list->size--;
    return true;
}

static bool sentinel_pop_back(void *state, int *value)
{
    SentinelRing *list = state;
    BranchNode *last;
    if (COUNTED(list->size == 0))
        return false;
    last = list->sentinel.prev;
    *value = last->value;
    sentinel_unlink(last);
    free(last);
    list->size--;
    return true;
}

static bool sentinel_remove_node(void *state, BranchNode *node)
{
    SentinelRing *list = state;
    if (COUNTED(node == NULL) || COUNTED(node == &list->sentinel))
        return false;
    sentinel_unlink(node);
    free(node);
    list->size--;
    return true;
}

static size_t sentinel_forward(const void *state, int *values, size_t capacity)
{
    const SentinelRing *list = state;
    const BranchNode *node;
    size_t count = 0;
    for (node = list->sentinel.next;
         COUNTED(node != &list->sentinel) && COUNTED(count < capacity);
         node = node->next) {
        values[count] = node->value;
        count++;
    }
    return count;
}

static void sentinel_clear(void *state)
{
    SentinelRing *list = state;
    BranchNode *node = list->sentinel.next;
    while (COUNTED(node != &list->sentinel)) {
        BranchNode *next = node->next;
        free(node);
        node = next;
    }
    sentinel_init(state);
}

/* The head/tail null list: head and tail are separate pointers, each NULL when
 * the list has no node. Every operation tests the boundary it touches and
 * fixes up the opposite end when the list becomes empty or stops being
 * empty. */
static void null_init(void *state)
{
    NullList *list = state;
    list->head = NULL;
    list->tail = NULL;
    list->size = 0;
}

static BranchNode *null_push_back(void *state, int value)
{
    NullList *list = state;
    BranchNode *node = branch_node_new(value);
    node->prev = list->tail;
    node->next = NULL;
    if (COUNTED(list->tail != NULL))
        list->tail->next = node;
    else
        list->head = node;
    list->tail = node;
    list->size++;
    return node;
}

static BranchNode *null_push_front(void *state, int value)
{
    NullList *list = state;
    BranchNode *node = branch_node_new(value);
    node->prev = NULL;
    node->next = list->head;
    if (COUNTED(list->head != NULL))
        list->head->prev = node;
    else
        list->tail = node;
    list->head = node;
    list->size++;
    return node;
}

static bool null_pop_front(void *state, int *value)
{
    NullList *list = state;
    BranchNode *first = list->head;
    if (COUNTED(first == NULL))
        return false;
    *value = first->value;
    list->head = first->next;
    if (COUNTED(list->head != NULL))
        list->head->prev = NULL;
    else
        list->tail = NULL;
    free(first);
    list->size--;
    return true;
}

static bool null_pop_back(void *state, int *value)
{
    NullList *list = state;
    BranchNode *last = list->tail;
    if (COUNTED(last == NULL))
        return false;
    *value = last->value;
    list->tail = last->prev;
    if (COUNTED(list->tail != NULL))
        list->tail->next = NULL;
    else
        list->head = NULL;
    free(last);
    list->size--;
    return true;
}

static bool null_remove_node(void *state, BranchNode *node)
{
    NullList *list = state;
    if (COUNTED(node == NULL))
        return false;
    if (COUNTED(node->prev != NULL))
        node->prev->next = node->next;
    else
        list->head = node->next;
    if (COUNTED(node->next != NULL))
        node->next->prev = node->prev;
    else
        list->tail = node->prev;
    free(node);
    list->size--;
    return true;
}

static size_t null_forward(const void *state, int *values, size_t capacity)
{
    const NullList *list = state;
    const BranchNode *node;
    size_t count = 0;
    for (node = list->head;
         COUNTED(node != NULL) && COUNTED(count < capacity);
         node = node->next) {
        values[count] = node->value;
        count++;
    }
    return count;
}

static void null_clear(void *state)
{
    NullList *list = state;
    BranchNode *node = list->head;
    while (COUNTED(node != NULL)) {
        BranchNode *next = node->next;
        free(node);
        node = next;
    }
    null_init(state);
}

/* The operations both variants provide, so the workload below has one body and
 * runs it against either representation. */
typedef struct {
    const char *name;
    void (*init)(void *state);
    BranchNode *(*push_back)(void *state, int value);
    BranchNode *(*push_front)(void *state, int value);
    bool (*pop_front)(void *state, int *value);
    bool (*pop_back)(void *state, int *value);
    bool (*remove_node)(void *state, BranchNode *node);
    size_t (*forward)(const void *state, int *values, size_t capacity);
    void (*clear)(void *state);
} ListOps;

static const ListOps sentinel_ops = {
    "sentinel", sentinel_init, sentinel_push_back, sentinel_push_front,
    sentinel_pop_front, sentinel_pop_back, sentinel_remove_node,
    sentinel_forward, sentinel_clear
};

static const ListOps null_ops = {
    "null", null_init, null_push_back, null_push_front,
    null_pop_front, null_pop_back, null_remove_node,
    null_forward, null_clear
};

typedef union {
    SentinelRing sentinel;
    NullList null;
} ListState;

/* The plan: five operation kinds with the value for the pushes and a random
 * number for the handle a remove_node picks. It is generated once and applied
 * unchanged to both lists. */
typedef enum {
    OP_PUSH_BACK,
    OP_PUSH_FRONT,
    OP_POP_FRONT,
    OP_POP_BACK,
    OP_REMOVE_NODE
} OpKind;

typedef struct {
    OpKind kind;
    int value;
    unsigned long long pick;
} Operation;

static Operation plan[OPERATIONS];

/* xorshift64 with a fixed seed, the generator the other C examples use. */
static unsigned long long rng_state = 0x9e3779b97f4a7c15ULL;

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

/* Workload bookkeeping, all outside the instrumented list code: the handle of
 * every live value, a compact array of the live values for an O(1) pick and
 * the position of each value in that array. The band in build_plan keeps the
 * live count far from zero, so a pop and a remove_node always have a node. */
static BranchNode *handles[VALUE_LIMIT + 1];
static int live_values[VALUE_LIMIT + 1];
static size_t live_position[VALUE_LIMIT + 1];
static size_t live_count = 0;

static void live_reset(void)
{
    live_count = 0;
}

static void live_add(int value, BranchNode *node)
{
    handles[value] = node;
    live_position[value] = live_count;
    live_values[live_count] = value;
    live_count++;
}

static void live_remove(int value)
{
    size_t at = live_position[value];
    int last = live_values[live_count - 1];
    live_values[at] = last;
    live_position[last] = at;
    live_count--;
}

static BranchNode *live_pick(unsigned long long random, int *value)
{
    size_t at;
    int picked;
    if (live_count == 0) {
        *value = 0;
        return NULL;
    }
    at = (size_t)(random % (unsigned long long)live_count);
    picked = live_values[at];
    *value = picked;
    return handles[picked];
}

/* Builds the deterministic 200,000-operation plan. Pushes are forced below
 * MIN_SIZE, removals above MAX_SIZE, so the size stays in the band and every
 * removal in the plan is expected to succeed. The generator keeps its own size
 * counter; neither list is touched here. */
static void build_plan(void)
{
    size_t size = 0;
    int next_value = 1;
    size_t step;

    rng_state = 0x9e3779b97f4a7c15ULL;
    for (step = 0; step < (size_t)OPERATIONS; ++step) {
        unsigned draw = next_below(100u);
        OpKind kind;
        if (size <= (size_t)MIN_SIZE) {
            kind = draw < 50u ? OP_PUSH_BACK : OP_PUSH_FRONT;
        } else if (size >= (size_t)MAX_SIZE) {
            kind = draw < 34u ? OP_POP_FRONT
                 : draw < 68u ? OP_POP_BACK : OP_REMOVE_NODE;
        } else if (draw < 30u) {
            kind = OP_PUSH_BACK;
        } else if (draw < 55u) {
            kind = OP_PUSH_FRONT;
        } else if (draw < 73u) {
            kind = OP_POP_FRONT;
        } else if (draw < 91u) {
            kind = OP_POP_BACK;
        } else {
            kind = OP_REMOVE_NODE;
        }
        plan[step].kind = kind;
        plan[step].pick = next_rand();
        if (kind == OP_PUSH_BACK || kind == OP_PUSH_FRONT) {
            plan[step].value = next_value;
            next_value++;
            size++;
        } else {
            plan[step].value = 0;
            size--;
        }
    }
}

#define FNV_OFFSET 1469598103934665603ULL
#define FNV_PRIME  1099511628211ULL

static unsigned long long checksum_add(unsigned long long sum, int value)
{
    unsigned long long encoded = (unsigned long long)(unsigned int)value;
    int shift;
    for (shift = 0; shift < 32; shift += 8) {
        sum ^= (encoded >> shift) & 0xFFu;
        sum *= FNV_PRIME;
    }
    return sum;
}

static double now_ms(void)
{
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static long elapsed_ms(double started)
{
    return (long)(now_ms() - started + 0.5);
}

typedef struct {
    unsigned long long branch_checks;
    unsigned long long checksum;
    long time_ms;
    size_t final_size;
} RunResult;

/* Applies the plan to one variant. The 200,000 operations are the timed
 * region; the final forward walk and the clear follow it, outside the timer. */
static bool run_variant(const ListOps *ops, ListState *state,
                        const Operation *operations, RunResult *result)
{
    int final_values[FINAL_CAPACITY];
    unsigned long long checksum = FNV_OFFSET;
    double started;
    size_t step;
    size_t count;
    size_t index;
    bool ok = true;

    ops->init(state);
    live_reset();
    branch_checks = 0;
    started = now_ms();
    for (step = 0; step < (size_t)OPERATIONS && ok; ++step) {
        const Operation *op = &operations[step];
        switch (op->kind) {
        case OP_PUSH_BACK: {
            BranchNode *node = ops->push_back(state, op->value);
            live_add(op->value, node);
            break;
        }
        case OP_PUSH_FRONT: {
            BranchNode *node = ops->push_front(state, op->value);
            live_add(op->value, node);
            break;
        }
        case OP_POP_FRONT: {
            int value = 0;
            if (ops->pop_front(state, &value)) {
                live_remove(value);
                checksum = checksum_add(checksum, value);
            } else {
                ok = false;
            }
            break;
        }
        case OP_POP_BACK: {
            int value = 0;
            if (ops->pop_back(state, &value)) {
                live_remove(value);
                checksum = checksum_add(checksum, value);
            } else {
                ok = false;
            }
            break;
        }
        case OP_REMOVE_NODE: {
            int value = 0;
            BranchNode *node = live_pick(op->pick, &value);
            if (node != NULL && ops->remove_node(state, node)) {
                live_remove(value);
                checksum = checksum_add(checksum, value);
            } else {
                ok = false;
            }
            break;
        }
        default:
            ok = false;
            break;
        }
    }
    result->time_ms = elapsed_ms(started);
    if (!ok)
        return false;

    count = ops->forward(state, final_values, (size_t)FINAL_CAPACITY);
    for (index = 0; index < count; ++index)
        checksum = checksum_add(checksum, final_values[index]);
    result->checksum = checksum;
    result->final_size = count;
    ops->clear(state);
    result->branch_checks = branch_checks;
    return true;
}

int main(void)
{
    ListState sentinel_state;
    ListState null_state;
    RunResult sentinel_result;
    RunResult null_result;

    build_plan();
    if (!run_variant(&sentinel_ops, &sentinel_state, plan, &sentinel_result)) {
        fputs("the sentinel run failed\n", stderr);
        return EXIT_FAILURE;
    }
    if (!run_variant(&null_ops, &null_state, plan, &null_result)) {
        fputs("the null-checked run failed\n", stderr);
        return EXIT_FAILURE;
    }
    if (sentinel_result.checksum != null_result.checksum ||
        sentinel_result.final_size != null_result.final_size) {
        fputs("the two variants disagree on the final values\n", stderr);
        return EXIT_FAILURE;
    }

    printf("200,000 operations, identical results\n");
    printf("%-10s%-15s%-9s%s\n", "variant", "branch_checks", "time_ms",
           "checksum");
    printf("%-10s%-15llu%-9ld%llu\n", sentinel_ops.name,
           sentinel_result.branch_checks, sentinel_result.time_ms,
           sentinel_result.checksum);
    printf("%-10s%-15llu%-9ld%llu\n", null_ops.name,
           null_result.branch_checks, null_result.time_ms,
           null_result.checksum);
    return EXIT_SUCCESS;
}
