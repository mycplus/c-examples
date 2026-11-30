# Queue in C

[![queue](https://github.com/mycplus/c-examples/actions/workflows/queue.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/queue.yml)

Companion code for [Queue Implementation in C, C++, Java, Python and C#: Arrays, Linked Lists and Deques](https://www.mycplus.com/computer-science/data-structures/queue-implementation/) on MYCPLUS.

| File | What it is |
| --- | --- |
| `src/array_queue.c` | The article's growable circular array queue of `int` (`ArrayQueue`) and fixed capacity ring queue (`RingQueue`) |
| `src/linked_queue.c` | The article's linked-list queue of `int` |
| `src/memory.c` | Heap bytes for 1,000,000 ints in the array queue and in the linked queue (Linux/glibc only: uses `mallinfo2`) |
| `src/ambiguity.c` | The full/empty experiment: three correct fixed-ring designs, one broken ring, and the timing of the three correct designs |
| `pitfalls/` | Four programs with the mistakes the article warns about: no count, wrong growth copy, missing modulo, `-1` sentinel |
| `tests/` | Unit and differential tests, and the expected output of each demo |

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The growable queue, the linked queue and a capacity-8 ring queue agree with a plain-array model over 200,000 random pushes and pops, including `INT_MIN`, `INT_MAX`, 0 and repeated values.
- Growth after the tail has wrapped keeps FIFO order, the case the `wrapped_growth` pitfall gets wrong.
- `RingQueue` fills all of its slots, returns `false` from `push` at capacity, and keeps working when a full ring is drained and refilled 100,000 times.
- Popping or peeking an empty queue returns `false` and leaves the output variable untouched.
- A linked queue of 1,000,000 nodes is freed without recursion, with no leaks under LeakSanitizer.
- `array_queue` and `linked_queue` print exactly the files in `tests/expected/`.
- `pitfall_no_count`, `pitfall_wrapped_growth` and `pitfall_empty_sentinel` print the wrong results the article describes: a capacity-4 ring reports empty after 4 pushes, a wrapped buffer drains in the wrong order, and a stored `-1` looks like an empty queue.
- In CI, AddressSanitizer reports the out-of-bounds write in `pitfall_missing_modulo`.
- The tests and demos run clean under AddressSanitizer and UndefinedBehaviorSanitizer.

The build does **not** check `memory`'s heap figures or `ambiguity`'s timings: they come from glibc's allocator and from the machine, and they vary by platform.

The tests include the `src/` files with `main` renamed, so they test the same code the article shows rather than a copy.
