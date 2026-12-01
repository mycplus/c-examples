# Dynamic Array in C

[![dynamic-array-in-c](https://github.com/mycplus/c-examples/actions/workflows/dynamic-array-in-c.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/dynamic-array-in-c.yml)

Companion code for [Dynamic Array in C: Building a Growable Vector with realloc](https://www.mycplus.com/computer-science/data-structures/dynamic-array-in-c/) on MYCPLUS: a growable array of `int` values with a `size`/`capacity` pair, doubling growth with a guarded `realloc`, bounds-checked access, `reserve` and `shrink_to_fit`, the growth-policy and churn experiments, and five pitfalls around buffers that move or fail to allocate.

| File | What it is |
| --- | --- |
| `src/darray.c` | The article's `IntArray`: `array_init`, `array_free`, `array_push`, `array_pop`, the bounds-checked `array_get` and `array_set`, `array_reserve`, `array_shrink_to_fit`, `array_clear`, `array_size` and `array_capacity`, the doubling growth with a temporary `realloc` pointer and an integer-overflow guard, and the demo `main` |
| `src/growth.c` | 1,000,000 int appends under growth factors 2, 1.5 and 1.25, plus a reserve-exact baseline: reallocations, bytes copied, final capacity, wasted slots, peak wasted slots and wall time per policy |
| `src/churn.c` | 1,000,000 appends then 900,000 pops: size, capacity and resident bytes after the appends, after the pops and after `shrink_to_fit`, with a checksum over the remaining values |
| `pitfalls/` | Five programs with the mistakes the article warns about: an alias kept across a `realloc`, a `clear` that frees without resetting, a push that writes `data[size]` without growing, a `realloc` result assigned straight back to the only pointer, and a destroy followed by a clear that frees the same buffer twice |
| `tests/` | Unit, differential, growth, reserve, failure-path and demo-contract tests, and the expected byte-for-byte output of the demo |

## Dynamic array conventions

- The array owns one heap buffer of `capacity` ints and keeps the number of values in use in `size`. `capacity` is never below `size`. A `capacity` of 0 means no buffer: `data` is NULL and the first push starts at 8 slots.
- `array_push` grows first when `size == capacity`. The capacity doubles, starting from 8 when it was 0, and the multiply carries an integer-overflow guard. The new block is requested through a temporary `realloc` pointer, so a failed allocation returns `false` and leaves the array untouched: old pointer, old size, old values.
- `array_get` and `array_set` are bounds checked against `size`, not `capacity`, and return `false` for an index at or past `size`. `array_pop` returns `false` on the empty array. Out-parameters are written only when the function returns `true`.
- `array_reserve` only grows. A request the current capacity already covers, including one smaller than `size`, changes nothing, because reserve is not the operation that gives slots back. A larger request reallocates to exactly the request.
- `array_shrink_to_fit` reallocates to exactly `size`; an empty array frees the buffer and resets the capacity to 0. `array_clear` sets `size` to 0 and keeps the buffer and the capacity for reuse. `array_free` releases the buffer and leaves a zeroed structure.
- The size and the capacity are maintained by every operation; no function scans the buffer to compute them.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The two experiments are built but not diffed by the build. They run deterministic workloads, so their output is deterministic except the `time_ms` column of `growth`; run them by hand to see the tables:

```sh
./build/growth
./build/churn
```

`growth` reports, per policy, the number of `realloc` calls the growth caused, the bytes those reallocations copied (the old capacity times `sizeof(int)` at each growth, not the bytes the program still holds), the final capacity, the wasted slots left at the end, the peak wasted slots seen immediately after a growth, and the wall time of the append loop. The reserve baseline allocates the exact final capacity before the first append, so it reallocates and copies nothing during the run; its peak wasted column is 0 because the run contains no growth.

`churn` shows what popping leaves behind: the pops lower the size but not the capacity, so the resident bytes stay at the full 1,048,576-slot buffer until `shrink_to_fit` reallocates it to exactly the 100,000 values still alive. The checksum covers those values and is deterministic.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`. The `double_free` pitfall is a deliberate double free, which GCC's optimizer diagnoses as `-Wuse-after-free` once it inlines the two frees, so that one diagnostic is switched off for that program only; AddressSanitizer is the check that matters and CI runs it.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- A differential test runs 100,000 random operations against a plain int-vector model: push, pop, set, get and reserve, including the empty array and reserve requests at and below the size. The size matches the model after every operation, the capacity is never below the size, the data pointer is NULL exactly when the capacity is 0, and after every 1,000 operations the whole contents are compared with the model.
- Growth tests check that the capacity sequence is exactly doubling from the initial capacity, that a fresh array doubles from 8, and that pushing 100 values keeps the contents and the invariants at every step.
- Reserve tests check that a request at or below the capacity changes nothing, that a larger request grows and preserves the values, that an impossible request returns `false` with the array intact, and that a request whose byte count overflows is rejected by the guard.
- `shrink_to_fit` tests check capacity equals size exactly, the empty-array free and reset, and that `clear` keeps the capacity and the buffer for reuse.
- Failure tests check that `init` with an impossible capacity leaves a zeroed structure, that `realloc` failure leaves the array intact, and that `free` is safe twice and leaves a reusable structure. The test file tells AddressSanitizer to return NULL for those impossible requests instead of aborting on them, and keeps the allocation from being optimized away.
- `pitfall_lost_realloc` prints the failure line the article quotes: the failed `realloc` returned NULL and the original buffer is leaked. In CI the sanitizer job runs the other four pitfalls under AddressSanitizer and this one under LeakSanitizer.
- The tests and the demo run clean under AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer. The four AddressSanitizer pitfalls stop with the report the article describes, and `lost_realloc` under LeakSanitizer reports the 640-byte direct leak.
- The experiments are built and run by CI but their numbers are not checked: the checksums are deterministic, the timings are machine specific.

The tests include the `src/` file with `main` renamed, so they test the same code the article shows rather than a copy.
