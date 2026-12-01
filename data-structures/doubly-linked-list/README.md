# Doubly Linked List in C

[![doubly-linked-list](https://github.com/mycplus/c-examples/actions/workflows/doubly-linked-list.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/doubly-linked-list.yml)

Companion code for [Doubly Linked List in C, C++, Java, Python and C#: Sentinels, Circular Lists and O(1) Removal](https://www.mycplus.com/computer-science/data-structures/doubly-linked-list/) on MYCPLUS: a circular doubly linked list of `int` values with one sentinel node, O(1) removal of a node handle, insert before and after a value, rotation, forward and reverse walks, the branch-count and rotation experiments, and four pitfalls.

| File | What it is |
| --- | --- |
| `src/dlist.c` | The article's list: one sentinel node embedded in the list, `dlist_push_back`, `dlist_push_front`, `dlist_front`, `dlist_back`, `dlist_pop_front`, `dlist_pop_back`, `dlist_find` returning a `DlNode *` handle, `dlist_insert_before`, `dlist_insert_after`, `dlist_remove`, the O(1) `dlist_remove_node`, `dlist_rotate_left`, `dlist_forward` and `dlist_reverse`, `dlist_clear`, and the demo `main` |
| `src/sentinel_branches.c` | Two lists behind the same five operations: the circular sentinel ring and a head/tail list with null checks. The same deterministic 200,000-operation plan runs against both; every conditional inside the list functions is counted, and the two runs must end with the same final values and checksum |
| `src/rotate.c` | 100,000 values and 10,000 rotate-left-by-one operations: the circular sentinel list against a contiguous array with one `memmove` per rotation, timed separately, with a checksum over the final sequence |
| `pitfalls/` | Four programs with the mistakes the article warns about: a remove_node that updates only one neighbour, a forward walk that stops at NULL instead of at the sentinel, a cached tail pointer left dangling by a removal, and a push_front that skips the old first node's prev pointer |
| `tests/` | Unit, differential, node-handle, rotation, churn and large-removal tests, and the expected byte-for-byte output of the demo |

## Doubly linked list conventions

- The list is a ring with one embedded sentinel node. The sentinel is never a stored value: an empty list is `sentinel.next == sentinel.prev == sentinel`, and otherwise `sentinel.next` is the first node while `sentinel.prev` is the last. The ring has no NULL link, so no operation tests a head or a tail pointer.
- Inserting a node before a known node is four pointer writes (`link_before`), removing a node is two (`unlink`), and every public operation is built from those two helpers. That is why the empty list, the one-node list and the million-node list take the same code path.
- The size is maintained by the list on every push, pop and removal; no function walks the list to count. `dlist_forward` writes from `sentinel.next` and follows `next`; `dlist_reverse` writes from `sentinel.prev` and follows `prev`.
- `dlist_find` returns a `DlNode *` handle for the first node holding the value, or NULL. The handle stays valid until its node is removed; `dlist_remove_node` unlinks and frees it in O(1) with no search. `dlist_remove(value)` still has to find the node first, so it is O(n). A NULL handle and the embedded sentinel are rejected.
- `dlist_rotate_left(k)` moves the first `k % size` nodes to the back one node at a time, so it is O(k) pointer moves and no value ever moves. A count of zero or a multiple of the size changes nothing.
- Absence is reported with a `bool` return value: `dlist_front`, `dlist_back`, `dlist_pop_front` and `dlist_pop_back` return `false` on the empty list, and the pop functions write their out-parameter only when they return `true`.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The two experiments are built but not diffed by the build. They use fixed seeds, so their output is deterministic except the timing columns; run them by hand to see the tables:

```sh
./build/sentinel_branches
./build/rotate
```

`sentinel_branches` counts conditional evaluations, not machine-level branch instructions. The counter is incremented by the `COUNTED` macro at every conditional evaluated inside the list functions: the shared node allocator, the push, pop and remove_node functions, the forward walk and the clear function of both variants. The plan generator, the workload's operation loop and the workload's live-handle bookkeeping are outside the list code and are not instrumented. The count covers the 200,000 planned operations plus the final walk and clear that both variants run; the `time_ms` column covers the 200,000 operations only. Branch counts, checksums and both final sequences are deterministic; `time_ms` is a machine timing.

`rotate` reports fractional milliseconds because 10,000 rotate-left operations on the ring finish in well under one millisecond; the array moves 99,999 ints per rotation with `memmove`. The checksums cover the final sequence in both structures and must agree, which also checks that the ring's order survived every rotation.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- A differential test runs 100,000 random operations against a plain int-vector model: pushes and pops at both ends, insert before and after a value, remove by value and by node handle, rotate, and clear, including duplicates and the empty list.
- The size and empty flag match the model after every operation, and after every 1,000 operations the whole sequence is compared in both directions: the forward walk equals the model, the reverse walk equals the forward walk reversed, and the ring invariants hold (`sentinel.next->prev == sentinel`, `sentinel.prev->next == sentinel`, every node's `prev->next == node`).
- Rotation tests check that `rotate_left(k)` equals `k` single rotations for every `k` around a 37-node list, that a rotation by the size changes nothing, and that the ring survives each rotation.
- A separate test builds 10,000 nodes, collects every handle, removes the nodes in a shuffled order through `dlist_remove_node` alone, and checks the size and the ring as it goes.
- Empty-list operations, popping and querying the ends of a one-node list, insert and remove misses, and clear followed by reuse are tested directly.
- `pitfall_sentinel_skip` and `pitfall_push_front_forgets_prev` print the wrong results the article describes: a walk that goes around the ring and prints the sentinel, and a reverse walk that misses the value push_front just added.
- In CI, AddressSanitizer reports `heap-use-after-free` for `pitfall_broken_unlink` (the walk after a one-sided unlink) and for `pitfall_stale_tail` (back() through a cached node that was freed).
- The tests, the demo and the pitfalls run clean under AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer.
- The experiments are built and run by CI but their numbers are not checked: branch counts are deterministic, timings are machine specific.

The tests include the `src/` file with `main` renamed, so they test the same code the article shows rather than a copy.
