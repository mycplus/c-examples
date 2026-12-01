# AVL Tree in C

[![avl-tree](https://github.com/mycplus/c-examples/actions/workflows/avl-tree.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/avl-tree.yml)

Companion code for [AVL Tree in C and C++: Rotations, Insertion and Deletion](https://www.mycplus.com/computer-science/data-structures/avl-tree/) on MYCPLUS: a height-balanced binary search tree over unique `int` keys that stores every node's height in edges, keeps the balance factor in `-1..1` with the LL, RR, LR and RL rotations, retraces after every insertion and deletion, counts every single rotation, and measures its height against an ascending-key BST, a random BST and the `1.44 log2(n + 2)` bound.

| File | What it is |
| --- | --- |
| `src/avl_tree.c` | The article's `AvlTree`: `avl_init`, `avl_destroy`, `avl_insert`, `avl_delete`, `avl_contains`, `avl_height`, `avl_size`, `avl_inorder` and `avl_rotations`, the `AvlNode` with `key`, `left`, `right` and height in edges, the balance factor, the four rotations with their height updates, duplicate rejection, deletion with the in-order successor replacement and the retrace, the rotation counter, and the demo `main` |
| `src/height_experiment.c` | N = 100, 1,000, 10,000 and 100,000: the height of a BST built from the ascending keys, the height of the same keys in a fixed pseudo-random permutation, the AVL height from the same ascending keys, the `ceil(1.4405 * log2(N + 2) - 0.3277)` bound and the rotation counts |
| `pitfalls/` | Two programs with the mistakes the article warns about: a single rotation applied to the LR case, which leaves node 10 with balance factor `-2`, and a reversed balance sign, which rotates a left-heavy root left and grows the height from 3 to 4 |
| `tests/` | The four rotation cases and their exact rotation counts, duplicate rejection, every delete shape including the successor replacement and a deletion that must rotate, ascending and descending inserts, the height bound, a full invariant checker, a random differential test against a sorted model, the demo contract, destroy and reuse, and the expected byte-for-byte output of the demo |

## AVL tree conventions

- Keys are unique `int`. A node holds `key`, `left`, `right` and `height`; the height counts edges, so a leaf has height 0, an empty subtree has height -1 and an empty tree has height -1.
- The balance factor is `height(left) - height(right)`, so a positive value is left-heavy. Every node keeps it in `-1..1`, which bounds the height of an n-node tree by `1.44 log2(n + 2)`.
- `avl_insert` returns `false` for a key that is already present and changes nothing then. On the way back up it refreshes the heights and rebalances: balance `> 1` with a left child that is not right-heavy is the LL case and costs one right rotation; balance `> 1` with a right-heavy left child is the LR case and costs a left rotation at the child followed by a right rotation at the node. The right side mirrors that: RR is one left rotation and RL is two.
- Every single rotation increments the counter, so LL and RR add 1 while LR and RL add 2.
- `avl_delete` handles a node with at most one child by unlinking it, and a node with two children by copying the in-order successor's key into the node and deleting the successor, then rebalances on the way back up. It returns `false` for an absent key.
- `avl_contains` searches iteratively. `avl_height`, `avl_size` and `avl_rotations` are O(1). `avl_inorder` visits the keys in ascending order. `avl_destroy` frees every node and leaves the tree empty, ready for `avl_init` again.
- Every tree operation is recursive only down its height, which is logarithmic by the invariant, so a large tree cannot overflow the call stack. A plain binary search tree of the same sorted keys can, which is why the experiment tracks the sorted BST height during insertion and frees it with a rotation walk instead of recursion.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests include `src/avl_tree.c` with `main` renamed, so they test the same file the article shows rather than a copy. The height experiment includes the same source, so it measures the shipped tree. Run it by hand to see the whole table:

```sh
./build/height_experiment
```

## The height experiment

The experiment builds three trees per row: a plain BST from the ascending keys 1..N, a plain BST from the same keys in a fixed pseudo-random permutation, and the AVL tree from the ascending keys. The permutation uses a xorshift64 generator seeded once with `88172645463325252ULL` whose state carries across the four rows, so every platform prints the same table:

| N | bst_sorted | bst_random | avl_height | avl_bound | avl_rotations |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 100 | 99 | 13 | 6 | 10 | 93 |
| 1,000 | 999 | 24 | 9 | 15 | 990 |
| 10,000 | 9,999 | 28 | 13 | 19 | 9,986 |
| 100,000 | 99,999 | 38 | 16 | 24 | 99,983 |

- The ascending BST is a right chain: its height is exactly `N - 1`, and building it revisits the growing chain on every insert, which is O(N^2) comparisons and dominates the experiment's runtime.
- The random BST heights, 13, 24, 28 and 38, are the measured values for that fixed permutation. They sit near the expected height of a random-order BST; the `2.99 log2 N` figure the article mentions is the leading asymptotic term and overestimates at these sizes.
- The AVL height meets the bound in every row with room to spare, and it is what makes the tree's operations logarithmic. The program itself fails (nonzero exit, message on stderr) if a row ever exceeds its bound, so a regression cannot hide behind the table.
- The rotation counts are linear, not small: ascending insertion is the worst case for the shape, and most inserts turn one node. At N = 100,000 the tree cost 99,983 single rotations over 100,000 inserts, about one per insert.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- The four rotation cases set the expected root and height and count exactly one rotation for LL and RR and two for LR and RL.
- Duplicates are rejected and leave the size, the rotation count and the order unchanged.
- Every delete shape is covered: a missing key, a leaf, a node with one child, a node with two children (the successor replacement) and the last node, plus a deletion that must rotate the root.
- The full invariant checker walks every test tree: keys inside their BST window, stored heights recomputed, every balance factor in `-1..1`, and the size field equal to the node count; the in-order sequence is compared with the expected sorted keys.
- 20,000 random insert, delete and contains calls agree with a sorted array model, and the tree invariants hold throughout.
- Inserting 1..1,000 ascending keeps the order right, meets the height bound and performs rotations; inserting 300 down to 1 and deleting all of them leaves an empty tree.
- `pitfall_wrong_rotation_case` prints `largest balance factor magnitude 2`, and `pitfall_balance_sign_reversed` prints `largest balance factor magnitude 4`; the build checks both lines.
- The height experiment prints the deterministic table and the build checks the `100000 99999` sorted row.
- The tests, the demo, the height experiment and both pitfalls run clean under AddressSanitizer and UndefinedBehaviorSanitizer.
