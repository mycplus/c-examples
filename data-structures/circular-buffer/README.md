# Circular Buffer in C

[![circular-buffer](https://github.com/mycplus/c-examples/actions/workflows/circular-buffer.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/circular-buffer.yml)

Companion code for [Circular Buffer (Ring Buffer) in C and C++: Masking, Full/Empty and a Lock-Free SPSC Queue](https://www.mycplus.com/computer-science/data-structures/circular-buffer/) on MYCPLUS: a fixed-capacity ring of `int` values that wraps with `index & (capacity - 1)`, a count that tells full from empty, a lock-free single-producer/single-consumer ring over C11 atomics, the mask against modulo and lock-free against mutex experiments, and five pitfalls around the full/empty ambiguity, a non-power-of-two mask, a missing wrap, a zero capacity and non-atomic counters.

| File | What it is |
| --- | --- |
| `src/ring.c` | The article's `Ring`: `ring_init`, `ring_free`, `ring_push`, `ring_pop`, `ring_front`, `ring_back`, `ring_size`, `ring_capacity`, `ring_empty`, `ring_full` and `ring_clear`, mask indexing with `index & (capacity - 1)`, the count-based full/empty rule, init validation that rejects zero and non-power-of-two capacities, and the demo `main` |
| `src/spsc_ring.c` | The lock-free single-producer/single-consumer `SpscRing`: free-running `atomic_size_t` head and tail counters that wrap at `SIZE_MAX` and are masked only on array access, release stores and acquire loads for the handoff, cache-line separation of the two counters, and non-blocking `spsc_push` and `spsc_pop` |
| `src/bench_wrap.c` | 100,000,000 push/pop pairs on a 1024-slot ring, once with mask indexing and once with modulo indexing, identical workload and checksum, timed |
| `src/spsc_bench.c` | 20,000,000 items from one pthread producer to one pthread consumer, the lock-free SPSC ring against a pthread-mutex ring, same checksum and order, timed |
| `pitfalls/` | Five programs with the mistakes the article warns about: no count, capacity 6 indexed with `& 5`, an index that advances without masking, capacity 0 underflowing the mask, and plain non-atomic SPSC counters that ThreadSanitizer reports |
| `tests/` | Validation, edge, wraparound, differential and demo-contract tests for the ring, the pthread producer/consumer test for the SPSC ring, and the expected byte-for-byte output of the demo |

## Ring buffer conventions

- The capacity is stored both as the slot count and as the mask `capacity - 1`; the index wraps with `index & mask`. That shortcut is a modulo only for a power of two, so `ring_init` rejects a capacity that is 0 or not a power of two. `head` is the next slot to write, `tail` is the next slot to read, and `size` counts the stored values.
- `ring_push` returns `false` when `size == capacity` and changes nothing. `ring_pop` returns `false` when `size == 0` and writes nothing then; `ring_front` and `ring_back` return `false` on the empty ring. Out-parameters are written only when the function returns `true`.
- `ring_clear` sets `size` to 0 and both indexes to 0, and keeps the buffer and the capacity for reuse. `ring_free` releases the buffer and leaves a zeroed structure. There is no allocation after `ring_init`.
- The SPSC ring is for exactly one producer thread and one consumer thread. Its `head` and `tail` are free-running atomic counters: the producer increments `head`, the consumer increments `tail`, neither wraps the counter itself, and `head - tail` gives the stored count with defined unsigned wraparound. The index used on the array is `head & mask` or `tail & mask`, so the wrap is still one AND.
- The producer writes the slot and then publishes `head` with a release store; the consumer acquire-loads `head` before it reads the slot. The consumer releases `tail` after it reads, and the producer acquires `tail` before it reuses the slot. `spsc_push` and `spsc_pop` never block: they return `false` when full or empty and leave the policy to the caller. The two counters sit on separate cache lines so the producer and the consumer do not write the same line.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests include the `src/` files, with the demo `main` renamed in `ring.c`, so they test the same code the article shows rather than a copy. The SPSC ring, its benchmark and the threaded test use pthreads, so on Windows the build keeps the ring, the demo, the differential test and the two deterministic pitfalls and skips the pthread targets.

## ThreadSanitizer

The threaded test and the non-atomic pitfall have their own ThreadSanitizer targets. On Linux, build with the option and run the two extra tests:

```sh
cmake -S . -B build -DENABLE_TSAN=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`spsc_tsan_clean` must print `test_spsc: all tests passed` without a `WARNING: ThreadSanitizer` line, and `pitfall_spsc_nonatomic_tsan` must print `WARNING: ThreadSanitizer: data race`. The two targets are pinned to `-O0`: with the plain counters of the pitfall, an optimizing build can hoist the loads out of the spin loops and hang before the report, and the workflow compiles both programs with the default `-O0` anyway.

## Experiments

The two experiments are built by every build but not diffed by it. They run deterministic workloads, so their output is deterministic except the time columns; run them by hand to see the tables:

```sh
./build/bench_wrap
./build/spsc_bench
```

`bench_wrap` runs 100,000,000 push/pop pairs on a 1024-slot ring twice, once wrapping the indexes with `& (capacity - 1)` and once with `% capacity`, and reports the wall time and nanoseconds per pair. The capacity is read through a volatile object so the compiler cannot turn the modulo into a mask and make both rows measure the same instruction. Both runs must produce the same checksum, which the program checks and the table does not print.

`spsc_bench` hands 20,000,000 values from one producer thread to one consumer thread, first through the lock-free SPSC ring and then through a ring whose push and pop hold a pthread mutex, and reports the wall time and million items per second. The timed region covers the thread start and both joins, so it includes the whole handoff. Both runs must produce the same checksum and the same order, which the program checks and the table does not print.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform.
- `ring_init` rejects 0, every non-power-of-two capacity tested, and a power of two whose byte count overflows `size_t`, and leaves a zeroed structure each time.
- The empty and full edges: push into a full ring fails and leaves the count and the front value alone; pop, front and back on an empty ring fail and leave the output variable alone.
- FIFO order survives wraparound: a fill, drain and refill that crosses the end of the buffer keeps the order, and 100,000 fill and drain cycles do the same.
- Every power-of-two capacity from 1 to 1024 fills, reports full, rejects one more push, and drains in order.
- A differential test runs 100,000 random push, pop, front, back and clear operations against a plain int-queue model. The size matches the model after every operation, the mask always follows the capacity, `head` and `tail` stay inside the array, and after every 1,000 operations the logical contents are compared with the model.
- The SPSC test covers the single-threaded edges and then hands 1,000,000 values from a pthread producer to a pthread consumer: every value arrives once, in order, and the checksum is the sum of 1 through 1,000,000.
- Under ThreadSanitizer the same threaded test is clean and the non-atomic pitfall reports the data race, as the workflow asserts.
- `pitfall_full_equals_empty` and `pitfall_mask_non_power_two` print the lines the article quotes, and the build checks them with CTest. In CI, AddressSanitizer reports the out-of-bounds write in `pitfall_no_wrap` and `pitfall_zero_capacity`.
- The tests and the demo run clean under AddressSanitizer and UndefinedBehaviorSanitizer.
- The experiments are built and run by CI but their numbers are not checked: the checksums are deterministic, the timings are machine specific.
