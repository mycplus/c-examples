# Union-Find (Disjoint Set) in C

[![union-find](https://github.com/mycplus/c-examples/actions/workflows/union-find.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/union-find.yml)

Companion code for [Union-Find (Disjoint Set) in C, C++ and Python: Path Compression and Union by Rank](https://www.mycplus.com/computer-science/data-structures/union-find/) on MYCPLUS: a disjoint-set forest over `int` elements `0` to `n - 1` with an iterative find that compresses every path fully, union by rank with the equal-rank tie, the measured final find depth under four policies, the component diagnostics, and two pitfalls.

| File | What it is |
| --- | --- |
| `src/union_find.c` | The article's `UnionFind`: `uf_init`, `uf_free`, `uf_find`, `uf_union`, `uf_connected`, `uf_component_count`, `uf_rank`, `uf_tree_size`, the parent, rank and size arrays, iterative full path compression, the equal-rank union convention, init validation that rejects `n < 1`, out-of-range calls that fail cleanly, and the demo `main` |
| `src/depth_experiment.c` | 10,000 elements and 9,999 chain unions `union(i, i + 1)`, then the final find of every element under the `neither`, `compression only`, `rank only` and `both` policies: total parent hops, the largest single depth and the average depth |
| `pitfalls/` | Two programs with the mistakes the article warns about: a recursive find that overflows the stack on a 2,000,000-node chain under AddressSanitizer, and a 10,000-node chain with no path compression where `find(0)` walks 9,999 hops |
| `tests/` | Init, singleton, compression, union-by-rank, diagnostics, out-of-range, free and reuse, differential model and demo-contract tests, and the expected byte-for-byte output of the demo |

## Union-find conventions

- A disjoint-set forest over the `int` ids `0` to `n - 1`. `parent[i]` is the next element on the path to the root and `parent[i] == i` marks a root. `rank[i]` is the union-by-rank bound and `size[i]` counts the elements of the tree; both are read through the root, and both are only meaningful at a root.
- `uf_init` allocates three arrays of `n` `int` and starts `n` singleton sets: `parent[i] = i`, rank 0, size 1, `count = n`. It returns `false` for `n < 1` or a failed allocation and leaves a zeroed structure.
- `uf_find` is iterative. The first walk finds the root and the second points every node on the path straight at it, which is full path compression; the next find of the same element is one hop. It returns `-1` for an index outside `0..n - 1`.
- `uf_union` merges the two roots: the lower-rank root goes under the higher-rank root, and equal ranks attach the second root under the first and increment the first rank. It returns `false` when the elements are already connected or either index is out of range, and nothing changes then.
- `uf_connected` compares the two roots, `uf_component_count` returns the maintained count, and `uf_rank` and `uf_tree_size` follow the find first, so any element of a tree reports the root's rank and the tree's size. Out-of-range calls return `-1` or `false`.
- `uf_free` releases the three arrays and leaves a zeroed structure that can be initialized again; the operations on a freed structure fail cleanly.
- The depth experiment measures the final find of every element in ascending order. A union that ignores rank attaches the first root under the second one, which is what the 9,999 chain unions use, so `neither` leaves `parent[i] = i + 1`. Rank and compression are the two heuristics the article measures.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests include the `src/` file with `main` renamed, so they test the same code the article shows rather than a copy. The build runs the depth experiment and checks the chain row; run it by hand to see the whole table:

```sh
./build/depth_experiment
```

## The depth experiment

The experiment builds the same 9,999 chain unions under four policies and measures one final find per element:

- `neither` keeps the chain, so the finds walk 49,995,000 parent hops in total, the deepest find walks 9,999 hops and the average is 4,999.50.
- `compression only` leaves the same chain during the build; the first measured find pays the 9,999 hops once and rewrites the path, so the 10,000 finds total 19,997 hops and average 2.00, even though the largest single depth is still 9,999.
- `rank only` and `both` merge each new singleton under the root that union by rank keeps, so the final forest is a star: 9,999 total hops and one hop at most. The two rows are identical because the chain of unions never merges two trees of nonzero rank, and compression has nothing left to flatten.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- `uf_init` rejects 0 and negative sizes and leaves a zeroed structure; `uf_free` leaves a zeroed structure and a second free is safe.
- `uf_find` points every node on a hand-built path and on the article's eight-node tree straight at the root, and the second find of the same element is one hop.
- Equal ranks attach the second root under the first, whichever element is passed first, and increment the first rank; a lower-rank tree attaches under a higher-rank one from either argument order.
- `uf_connected`, `uf_component_count`, `uf_rank` and `uf_tree_size` agree with a plain parent-array model over 100,000 random union and connected calls, and the structure invariants hold throughout.
- Out-of-range calls return `-1` or `false`, change nothing, and are safe on a freed structure.
- `pitfall_no_compression` prints `find(0) without compression: 9999 hops to root 9999`, and the build checks the line.
- `pitfall_recursive_find` is compiled by every build and run by the sanitizer job of the workflow, which checks the AddressSanitizer `stack-overflow` report.
- The depth experiment prints `49995000` total hops and a depth of `9999` for the chain, and the build checks the row.
- The tests, the demo and the depth experiment run clean under AddressSanitizer and UndefinedBehaviorSanitizer.
