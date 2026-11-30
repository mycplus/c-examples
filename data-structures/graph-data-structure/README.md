# Graph in C

[![graph-data-structure](https://github.com/mycplus/c-examples/actions/workflows/graph-data-structure.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/graph-data-structure.yml)

Companion code for [Graph Data Structure: Adjacency Matrix and Adjacency List, BFS and DFS in C, C++, Java, Python and C#](https://www.mycplus.com/computer-science/data-structures/graph-data-structure/) on MYCPLUS: a simple undirected unweighted graph over vertex ids `0` to `V - 1` with both representations side by side, BFS with distances, an iterative DFS whose preorder equals the recursive preorder, connected components, the matrix against list memory and traversal experiment, the recursive DFS stack depth experiment, and four pitfalls.

| File | What it is |
| --- | --- |
| `src/graph.c` | The article's `Graph` with an adjacency matrix (`V * V` unsigned char cells) and an adjacency list (one ascending row of `int` ids per vertex): `graph_add_edge` ignoring self-loops and duplicates, `graph_has_edge_matrix`, `graph_has_edge_list`, `graph_bfs` with distances, the iterative `graph_dfs`, `graph_components`, the four counts, and the demo `main` |
| `src/representations.c` | 5,000 vertices: a sparse graph (15,000 unique random edges) and the complete graph (12,497,500 edges); allocated bytes for the matrix and the compressed list, build time, BFS time and DFS time for both representations, and a check that the two BFS distance arrays are identical |
| `src/dfs_depth.c` | A path graph: recursive DFS on 10,000 vertices on the default stack, recursive DFS on 100,000 vertices in a forked child limited to a 1 MB stack, and iterative DFS on the 100,000-vertex path with the largest explicit stack it holds. POSIX only (fork, setrlimit, waitpid), so CMake builds it only when not on Windows |
| `pitfalls/` | Four programs with the mistakes the article warns about: BFS that marks visited on dequeue, `add_edge` that writes only `matrix[u][v]`, iterative DFS with no visited check, and distances initialised to 0 instead of -1 |
| `tests/` | Unit, model, differential, component and large-path tests, and the expected byte-for-byte output of the demo |

## Graph conventions

- A simple undirected unweighted graph over the `int` ids `0` to `V - 1`. `graph_add_edge` adds the edge once and ignores a self-loop, a duplicate edge and an endpoint outside the range, returning `false` for each.
- `graph_bfs` marks a vertex when it is enqueued, enqueues neighbours in ascending id order and writes the parent distance plus one, so every vertex is enqueued once and distances come out breadth first. Unreached vertices keep distance `-1`.
- `graph_dfs` uses an explicit stack, pushes neighbours in reverse ascending order and checks visited when a vertex is popped. That combination makes its preorder equal to the recursive preorder with ascending neighbours, which the tests check against a recursive reference on 1,000 random graphs.
- The adjacency list rows stay ascending after every `graph_add_edge`, so the traversal order does not depend on the order the edges arrived in.
- The matrix is one byte per ordered pair, so `V * V` bytes; the list is `2 * E` `int` neighbours, and the experiment reports the compressed form (`(V + 1) * sizeof(size_t)` offsets plus `2 * E * sizeof(int)` neighbours) for the allocation it actually made.
- The matrix forces a practical vertex cap: 10,000 vertices is 100 MB and 100,000 vertices is 10 GB. The 1,000,000-vertex test and `src/dfs_depth.c` therefore build the adjacency list directly and never allocate a matrix, which is the representation trade-off the article measures.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The two experiments are built but not diffed by the build. They use fixed seeds, so their output is deterministic except the millisecond columns of `representations`; run them by hand to see the tables:

```sh
./build/representations
./build/dfs_depth
```

`dfs_depth` forks a child, lowers its stack limit to 1 MB and expects `SIGSEGV` to end the recursive DFS there; it exits non-zero if the child survives, so a regression shows up in CI's experiment step. The AddressSanitizer job runs the tests, the demo and the pitfalls, not the experiments.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- The matrix and the list answer 100,000 random `graph_add_edge` and `graph_has_edge` operations the same way, including self-loops and duplicate edges, and the edge count, matrix ones and list entries stay equal to the model throughout. Out-of-range ids are ignored by separate tests.
- BFS distances and the visit order match a reference BFS over a boolean model from every source of 200 random graphs, with mark-on-enqueue and ascending neighbours.
- The iterative DFS order matches a recursive reference DFS on 1,000 random small graphs.
- The component count matches a union-find model on 300 random graphs and on the empty graph, one vertex, isolated vertices and disconnected graphs.
- Iterative DFS completes on a 1,000,000-vertex path built as an adjacency list, and the preorder is exactly the ids 0 to 999,999.
- `pitfall_bfs_mark_on_dequeue`, `pitfall_matrix_unsymmetric`, `pitfall_dfs_no_visited` and `pitfall_distance_zero_sentinel` print the wrong results the article describes: 7 queue entries for 4 vertices, a BFS from the higher endpoint that reaches 1 of 3 vertices with components 2 instead of 1, a repeated DFS order on a triangle, and an unreachable vertex that reports distance 0.
- The tests, the demo and the pitfalls run clean under AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer.
- The experiments are built and run by CI but their numbers are not checked: timings and allocation figures are machine specific.

The tests include the `src/` file with `main` renamed, so they test the same code the article shows rather than a copy.
