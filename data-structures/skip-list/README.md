# Skip List in C

[![skip-list](https://github.com/mycplus/c-examples/actions/workflows/skip-list.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/skip-list.yml)

Companion code for [Skip List in C and C++: Layered Search, Measured Levels and the Redis Sorted Set](https://www.mycplus.com/computer-science/data-structures/skip-list/) on MYCPLUS: a probabilistic skip list over unique `int` keys with a fixed 32-forward-pointer node layout, the seeded xorshift64 level generator with promotion probability 1/4, search, insertion and deletion across the levels, the measured level distribution against the theoretical one, the successful-lookup comparison counts against an insert-only AVL tree, and three pitfalls.

| File | What it is |
| --- | --- |
| `src/skip_list.c` | The article's `SkipList`: `sl_init`, `sl_free`, `sl_insert`, `sl_contains`, `sl_erase`, `sl_min`, `sl_max`, `sl_size`, `sl_max_level`, `sl_inorder`, `sl_comparisons` and `sl_reset_comparisons`, the head sentinel, nodes with a key, a generated level and a fixed array of 32 forward pointers, the xorshift64 level generator, the comparison counter and the demo `main` |
| `src/level_experiment.c` | N = 100,000 inserts of keys 0 to 99,999 with the seeded generator, then the nodes whose generated level is at least k for k = 1 to 12, printed as the measured fraction and the theoretical `p^(k-1)` with six decimals |
| `src/lookup_experiment.c` | N = 1,000, 10,000 and 100,000: a skip list and an insert-only AVL tree built from the same ascending keys, every key searched once in each, the average comparisons per successful lookup, the skip list's current level and the AVL tree's height in edges |
| `pitfalls/` | Three programs with the mistakes the article warns about: a search that stops one level too early and misses bottom-level keys, a delete that unlinks only level 0 and leaves the higher forward pointers dangling (the AddressSanitizer heap-use-after-free), and a forward array allocated with `level` entries but written at `level + 1` of them (the AddressSanitizer heap-buffer-overflow) |
| `tests/` | Initialization, free and reuse, empty-list calls, insertion, duplicate rejection, search, deletion with the level lowering, min and max, in-order traversal with a truncated capacity, the fixed level generator against a second implementation, the exact comparison counts, structural invariants on every level, a 20,000-operation differential test against a boolean model, the demo contract, and the expected byte-for-byte output of the demo |

## Skip list conventions

- Keys are unique `int`. A node stores its key, the generated level and a fixed array of 32 forward pointers, so no node allocates a variable number of pointers. `forward[i]` is the next node on level `i`, a node with level L is linked on levels 0 to L - 1, and the level is stored so the experiment can count it. The head sentinel has the same layout.
- The level generator is xorshift64: the state is seeded with `88172645463325252`, the step is `state ^= state << 13; state ^= state >> 7; state ^= state << 17` with 64-bit wraparound, and every successful insert draws once after the duplicate check. The level starts at 1 and is promoted while the low two bits of the draw are zero, capped at 32.
- `sl_init` allocates the sentinel, starts at level 1 and sets the seed; `sl_free` frees every node and leaves a zeroed structure whose calls fail cleanly. `sl_size` and `sl_max_level` are O(1), and `sl_min`, `sl_max` and `sl_inorder` read the bottom chain.
- `sl_contains` descends from the top level to the bottom one and reports whether the key is the next node after the descent. It counts one key comparison for every non-NULL forward pointer it inspects; the equality test after the descent is not counted. The C++ companion uses the same definition, so the two lookup tables are byte-identical.
- `sl_insert` descends the same way, keeping the last node before the key on every level. It rejects a duplicate with `false` and changes nothing, draws a level only for a new key, links the new node on levels 0 to new level - 1 and raises the list level when the new level is higher.
- `sl_erase` descends to the links, unlinks the node from every level that linked it, frees it, decrements the size and lowers the list level while the top level is empty. It returns `false` for an absent key.
- `sl_comparisons` returns the key comparisons since the last `sl_reset_comparisons`, which is what the lookup experiment resets before the search phase.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests include `src/skip_list.c` with `main` renamed, so they test the same file the article shows rather than a copy. Both experiments include the same source too. Run them by hand to see the tables:

```sh
./build/level_experiment
./build/lookup_experiment
```

## The level experiment

The experiment inserts the 100,000 keys 0 to 99,999 into an empty list with the seeded generator, walks the bottom-level chain once and counts the nodes whose generated level is at least k. The measured column is that count divided by 100,000; the theory column is `p^(k-1)` with p = 1/4.

| level | nodes | measured | theory |
| ---: | ---: | ---: | ---: |
| 1 | 100000 | 1.000000 | 1.000000 |
| 2 | 25248 | 0.252480 | 0.250000 |
| 3 | 6266 | 0.062660 | 0.062500 |
| 4 | 1550 | 0.015500 | 0.015625 |
| 5 | 390 | 0.003900 | 0.003906 |
| 6 | 92 | 0.000920 | 0.000977 |
| 7 | 24 | 0.000240 | 0.000244 |
| 8 | 10 | 0.000100 | 0.000061 |
| 9 | 1 | 0.000010 | 0.000015 |
| 10 | 0 | 0.000000 | 0.000004 |
| 11 | 0 | 0.000000 | 0.000001 |
| 12 | 0 | 0.000000 | 0.000000 |

The measured fractions follow the 1/4 decay closely: 25,248 nodes reach level 2 against 25,000 expected, 6,266 reach level 3 against 6,250. The largest generated level in these 100,000 inserts is 9, so rows 10 to 12 print zero nodes; the theory column there is a fraction well below one node and rounds to 0.000000 by level 12. The 10 nodes at level 8 against 6.1 expected is a one-node-scale difference in a tail that is dominated by which single draws happened to promote. The table is deterministic: the same seed and the same insert order print the same 12 rows on every platform and both compilers.

## The lookup experiment

For each row the experiment builds a fresh skip list from the ascending keys 0 to N - 1 with the seed, searches every key and counts comparisons, then builds a fresh insert-only AVL tree from the same keys, searches every key and counts comparisons. A skip list search counts one comparison per forward pointer inspected; an AVL search counts one comparison per node visited. The averages are total comparisons divided by N, and the AVL height is in edges, so a leaf has height 0.

| N | skip_cmp | avl_cmp | skip_max_level | avl_height |
| ---: | ---: | ---: | ---: | ---: |
| 1000 | 17.873 | 8.987 | 5 | 9 |
| 10000 | 23.173 | 12.363 | 8 | 13 |
| 100000 | 29.906 | 15.689 | 9 | 16 |

The skip list pays more comparisons per successful lookup than the AVL tree: it inspects the boundary node on every level during the descent, and with p = 1/4 it has about log4 N = 8.3 levels at N = 100,000, while a height-balanced tree of 100,000 ascending keys has height 16 and almost every search visits nearly its full depth. The measured AVL heights are 9, 13 and 16, which are exactly `floor(log2 N)`, the smallest height an N-node binary tree can have, so the tree is as balanced in height as the node count allows at these sizes. The skip list's current level grows like log4 N and reaches 5, 8 and 9. The trade is on the update side: the AVL tree performs rotations and height updates on every insert, while the skip list relinks only the levels its generated level uses. The experiment measures lookups, so the comparison columns are the whole comparison; the article's Redis use case needs both sides.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform, and the demo never prints a level, so its output does not depend on the generator.
- Initialization starts at level 1 with size 0; the free leaves a zeroed structure; a second free is safe; every operation on the freed structure fails cleanly; a reinitialized structure works.
- Insertion, duplicate rejection, search, min and max, and in-order traversal with a capacity smaller than the list are covered as units.
- The fixed generator is checked two ways: the first ten inserted keys must produce the levels 2, 2 and eight 1s, and a second implementation of the xorshift64 stream checks the generated level of 200 ascending inserts while duplicate attempts must not consume a draw.
- The comparison counter is reset before a measured phase and the exact counts on a ten-key list are 7 for `5`, 3 for `99` and 2 for `0`.
- Erasing all 1,000 keys in two parity passes returns `true` every time, drops the size each time, leaves level 1 and no min or max, and deletes on an empty list return `false`.
- Erasing the node on the top level lowers the list level until the top is not empty, and the maintained level is the highest one with a node.
- The full invariant checker walks every level of every test list: keys inside their order, generated levels in 1 to 32, unused forward pointers NULL, the size equal to the bottom chain length, and every level chain a sorted subsequence of level 0.
- 20,000 random insert, erase and contains calls agree with a boolean model and the invariants hold throughout.
- The level experiment prints the deterministic table and the build checks the level 1 row; the lookup experiment prints the deterministic table and the build checks the N = 100,000 row.
- `pitfall_search_misses_level` prints the wrong answer `false` and the correct answer `true` for the same existing key, and the build checks both the failure line and the fix.
- `pitfall_delete_leaves_dangling` and `pitfall_forward_array_off_by_one` are compiled by every build; the sanitizer job of the workflow runs them and checks the AddressSanitizer `heap-use-after-free` and `heap-buffer-overflow` reports.
- The tests, the demo, both experiments and the deterministic pitfall run clean under AddressSanitizer and UndefinedBehaviorSanitizer, including LeakSanitizer.

There are no third-party dependencies.
