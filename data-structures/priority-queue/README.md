# Priority Queue in C

[![priority-queue](https://github.com/mycplus/c-examples/actions/workflows/priority-queue.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/priority-queue.yml)

Companion code for [Priority Queue and Binary Heap in C, C++, Java, Python and C#: Decrease-Key and the Cost Against a Sorted Array](https://www.mycplus.com/computer-science/data-structures/priority-queue/) on MYCPLUS: a minimum binary heap of `int` priorities with stable handles and an index map, the three experiments the article quotes, and four pitfalls.

| File | What it is |
| --- | --- |
| `src/heap.c` | The article's min binary heap: a 0-based array, `push` returning a stable handle, `peek`, `pop`, `change_priority` through the index map, `heap_build` (bottom-up heapify), `heap_size`, `heap_empty`, plus the demo `main` |
| `src/bench.c` | 100,000 priorities: binary heap against a sorted array, insert and extract phases timed separately, checksums compared |
| `src/build_heap.c` | 1,000,000 priorities: repeated push against bottom-up heapify, build timed, heap property checked and peek recorded |
| `src/decrease_key.c` | 200,000 priorities, 100,000 decreases: indexed `change_priority` against reinserting duplicates that are skipped when stale, timed and checked against each other |
| `pitfalls/` | Four programs with the mistakes the article warns about: sift-down that only looks left, a parent computed as `i / 2` on a 0-based array, heapify that starts at `n / 2`, and an index map that is not updated after swaps |
| `tests/` | Differential, heap-property, index-map, handle, heapify and churn tests, and the expected byte-for-byte output of the demo |

## What Is a Priority Queue

A priority queue is an abstract data type where every element carries a priority and the pop operation always returns the element with the highest priority, not the element that arrived first. This implementation stores the elements in a minimum binary heap: a smaller number is a higher priority. The heap is the complete binary tree kept in a 0-based array, so the children of slot `i` are `2 * i + 1` and `2 * i + 2`, the parent of slot `i` is `(i - 1) / 2`, and the only exposed shape is that array.

## API conventions

- A smaller number is a higher priority. Equal priorities are allowed, but the order between equal priorities is unspecified; the demo and the tests do not depend on it.
- `heap_push` returns a stable `size_t` handle for the new element. The handle stays valid until its element is popped and lets `heap_change_priority` move that element in either direction without searching the heap.
- A popped element's handle is dead. Passing a dead or never-issued handle to `heap_change_priority` returns `false` and leaves the heap unchanged; the tests use this and check that the heap is still intact.
- Absence is reported through a `bool` return value: `heap_peek` and `heap_pop` return `false` on an empty heap, and `heap_pop` writes its out-parameter only when it returns `true`.
- `heap_build` replaces the contents with a heap over copies of the given array, bottom-up in O(n). The old handles go dead and the new elements are numbered after every handle issued so far, so a handle from before the build is rejected instead of reaching a new element. `heap_push` is O(log n) and `heap_change_priority` is O(log n) plus the O(1) index map lookup.
- The index map is the part a plain sorted array or a standard library heap does not give you: it is what makes the "change an existing element" operation possible without a linear search.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The three experiments are built but not diffed by the build. They use fixed seeds, so their output is deterministic except the millisecond columns; run them by hand to see the tables:

```sh
./build/bench
./build/build_heap
./build/decrease_key
```

`bench` runs the sorted-array method at 100,000 keys, where insertion and extraction are both quadratic; that run takes several seconds by design, which is the comparison the article measures. `bench` and `build_heap` print the checksum of the extracted priorities: FNV-1a 64 over the four bytes of every priority, low byte first, so the two structures inside one experiment must agree before the run succeeds.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- A differential test runs 200,000 random push, pop and change_priority calls against a sorted-array model, including duplicates, changes that raise and lower priorities, and empty pops.
- After every 1,000 operations the heap property (`parent <= child`), the index map in both directions and the live handle count are checked, so a handle always resolves to the slot where its element really is.
- Separate tests cover pushes and changes that force every kind of swap, invalid and dead handles, duplicates, growth past the initial capacity, an empty heap, and heapify against repeated push for random arrays up to 2,000 priorities.
- A 100,000-round churn pops the minimum and pushes a new priority while the structure is rechecked every 1,000 rounds, and a full drain returns a non-decreasing sequence.
- `pitfall_sift_down_left_only`, `pitfall_zero_based_parent`, `pitfall_build_heap_off_by_one` and `pitfall_stale_index` print the wrong results the article describes: a pop order broken by a smaller right child, a minimum that is not at the root after a wrong-parent push, a heapify that never repairs the root, and a change_priority that modifies the wrong element while the size still looks right.
- The tests, the demo and the pitfalls run clean under AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer.

The tests include the `src/` file with `main` renamed, so they test the same code the article shows rather than a copy.
