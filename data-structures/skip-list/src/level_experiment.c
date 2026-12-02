/* level_experiment.c - the article's measured level distribution.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic level_experiment.c -o
 *        level_experiment
 *
 * Inserts the N = 100,000 keys 0..N-1 into an empty skip list with the seeded
 * xorshift64 generator of the shared contract, then walks the bottom-level
 * chain once and counts the nodes whose generated level is at least k for
 * k = 1..12. The measured column is that count divided by N; the theory column
 * is p^(k-1) with p = 1/4, the probability that a node reaches level k. Both
 * columns print with six decimals.
 *
 * The skip list is src/skip_list.c with its demo main renamed, so the
 * experiment measures exactly the shipped implementation. Nothing here reads
 * a clock, so the table is deterministic on every platform.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define main skip_list_demo_main
#include "../src/skip_list.c"
#undef main

enum {
    ELEMENTS = 100000,
    LEVELS_PRINTED = 12
};

int main(void)
{
    SkipList list;
    const SkipNode *node;
    int counts[LEVELS_PRINTED];
    int level;
    int key;
    size_t nodes = 0;
    double theory = 1.0;
    bool ok = true;

    if (!sl_init(&list)) {
        fputs("level_experiment: out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    for (key = 0; key < ELEMENTS; ++key) {
        if (!sl_insert(&list, key)) {
            fputs("level_experiment: insert failed\n", stderr);
            sl_free(&list);
            return EXIT_FAILURE;
        }
    }
    for (level = 0; level < LEVELS_PRINTED; ++level)
        counts[level] = 0;
    for (node = list.head->forward[0]; node != NULL; node = node->forward[0]) {
        nodes++;
        for (level = 0; level < (int)node->level; ++level)
            counts[level]++;
    }
    if (nodes != (size_t)ELEMENTS || sl_size(&list) != (size_t)ELEMENTS)
        ok = false;
    if (list.level < 1 || list.level > SKIP_LIST_MAX_LEVEL)
        ok = false;
    if (counts[0] != ELEMENTS)
        ok = false;
    for (level = 1; level < LEVELS_PRINTED; ++level) {
        if (counts[level] > counts[level - 1])
            ok = false;
    }

    puts("level distribution: N=100000, p=0.25, max level 32");
    printf("%-7s%-9s%-10s%s\n", "level", "nodes", "measured", "theory");
    for (level = 1; level <= LEVELS_PRINTED; ++level) {
        printf("%-7d%-9d%-10.6f%.6f\n", level, counts[level - 1],
               (double)counts[level - 1] / (double)ELEMENTS, theory);
        theory *= 0.25;
    }
    sl_free(&list);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
