# Binary Search Tree in C

[![binary-search-tree](https://github.com/mycplus/c-examples/actions/workflows/binary-search-tree.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/binary-search-tree.yml)

Companion code for [Binary Search Tree in C, C++, Java, Python and C#: Ordered Operations and the Three Delete Cases](https://www.mycplus.com/computer-science/data-structures/binary-search-tree/) on MYCPLUS: an `int` binary search tree augmented with subtree sizes, the ordered operations the article covers, the shape, delete-case and ordered-operation experiments it quotes, and four pitfalls.

| File | What it is |
| --- | --- |
| `src/bst.c` | The article's binary search tree of `int`: unique keys, every node carrying its subtree size, `insert`, `contains`, `erase` (leaf, one child, two children with the in-order successor), `min`, `max`, `successor`, `predecessor`, `floor`, `ceiling`, `rank`, `select`, `height`, `size`, `in_order` and an iterative free, plus the ordered demo `main` |
| `src/shape_experiment.c` | The same 100,000 keys inserted in random order and in ascending order: height, mean depth, build time and lookup comparisons, then size and height after 25,000, 50,000 and 75,000 deterministic deletions |
| `src/delete_experiment.c` | A 100,000-key random tree deleted in random order: how many of each delete case occurred and the average comparisons spent finding the key |
| `src/ordered_experiment.c` | A 100,000-key random tree: average comparisons for contains, min, max, successor, predecessor, floor, ceiling, rank and select over 100,000 deterministic queries each |
| `pitfalls/` | Four programs with the mistakes the article warns about: a successor that only looks in the right subtree, swapped floor and ceiling, a two-child delete that leaks the successor node, and duplicate keys stored twice |
| `tests/` | Unit, differential, augmentation and churn tests, and the expected byte-for-byte output of the demo |

## API conventions

- Absence is reported by a `bool` return value, and the out-parameter is written only when the answer exists.
- Keys are unique. Inserting a key that is already present returns `false` and changes nothing.
- Height is counted in edges: an empty tree is -1 and a single node is 0.
- `select` is rank-indexed, not 1-based: `select(0)` is the minimum, `select(size - 1)` is the maximum, and `rank(select(k))` equals k. A k outside 0 to size - 1 is absent. The tests and the demo use this indexing.
- `successor` and `predecessor` are defined for keys that are not in the tree too, like `upper_bound` and `lower_bound`.
- Insert, erase, the ordered lookups and the free walk use loops, so a tree built by sorted insertion is safe for them. `bst_height` and `bst_in_order` are recursive, one frame per level.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The three experiments are built but not diffed by the build. They use fixed seeds, so their output is deterministic apart from the `build_ms` column; run them by hand to see the tables:

```sh
./build/shape_experiment
./build/delete_experiment
./build/ordered_experiment
```

`shape_experiment` inserts the 100,000-key sorted tree once on purpose: that build costs about 5e9 key comparisons and several seconds, which is the degeneration the article measures. The ordered experiment counts key comparisons, so the min, max and select rows print 0.00: those three operations follow child pointers or subtree sizes and compare no keys.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- A differential test runs 200,000 random insert, erase, contains, min, max, successor, predecessor, floor, ceiling, rank and select calls against a plain sorted-array model, including `INT_MIN` and `INT_MAX`, absent keys and duplicate inserts.
- After every 1,000 operations the augmented subtree sizes are checked against a recursive count, the in-order sequence against the model, and the height against an independent iterative walk.
- Every delete case is covered: a leaf, a node with a left child only, a node with a right child only, a node with two children (the in-order successor replaces it) and the root.
- Rank and select boundaries are covered: rank below the minimum and above the maximum, `select(0)`, `select(size - 1)` and `select(size)` out of range, and an empty tree that reports absence for every lookup.
- 100,000 churn rounds delete and reinsert a key; a 100,000-node random tree is built, checked and freed with the iterative free walk under LeakSanitizer; and a 10,000-key ascending chain is built and deleted.
- `pitfall_successor_no_ancestor`, `pitfall_floor_ceiling_swapped`, `pitfall_delete_two_children_leak` and `pitfall_duplicate_keys` print the wrong results the article describes: a missing ancestor successor, reversed floor and ceiling, a leaked successor node and a size and rank that count a duplicate key. The workflow runs the leak pitfall under LeakSanitizer and greps the direct leak.
- The tests and the demo run clean under AddressSanitizer and UndefinedBehaviorSanitizer.

The tests include the `src/` files with `main` renamed, so they test the same code the article shows rather than a copy.
