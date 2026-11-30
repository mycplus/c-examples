# Hash Table in C

[![hash-table](https://github.com/mycplus/c-examples/actions/workflows/hash-table.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/hash-table.yml)

Companion code for [Hash Table in C, C++, Java, Python and C#: Chaining, Open Addressing and Load Factor](https://www.mycplus.com/computer-science/data-structures/hash-table/) on MYCPLUS: a string-key chaining map, an int-key linear-probing map with tombstones, the load factor rule both share, and the probe, hash quality and tombstone experiments the article quotes.

| File | What it is |
| --- | --- |
| `src/chain_map.c` | The article's chaining hash map of string keys to `int`: one singly linked list per bucket, 8 buckets growing by doubling at a 3/4 load |
| `src/open_map.c` | The article's open-addressed hash map of `int` keys to `int`: linear probing with tombstones, 8 slots growing by doubling at a 3/4 load |
| `src/probe_experiment.c` | Average hit and miss probes against the textbook formulas for linear probing and chaining at loads 0.25, 0.50, 0.75 and 0.90 |
| `src/hash_quality.c` | First-byte, sum-of-bytes and FNV-1a hashes over the same 50,000 email-shaped keys: longest chain, average chain, hit and miss comparisons |
| `src/tombstones.c` | Tombstone churn over four delete and reinsert rounds, the probe growth it causes, and the recovery after a rehash |
| `pitfalls/` | Four programs with the mistakes the article warns about: clearing a deleted slot, ignoring tombstones, duplicate keys and a stale rehash |
| `tests/` | Unit and differential tests, and the expected byte-for-byte output of each demo |

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The three experiments are built but not diffed by the build. They use fixed seeds, so their
output is deterministic; run them by hand to see the tables:

```sh
./build/probe_experiment
./build/hash_quality
./build/tombstones
```

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The chaining map agrees with a plain-array, linear-search model over 200,000 random puts, gets and removes with string keys, including duplicate updates, missing keys, removals of absent keys and `INT_MIN` and `INT_MAX` values.
- The open-addressing map agrees with the same kind of model over 200,000 random operations with int keys, including `INT_MIN`, `INT_MAX` and repeated misses.
- Starting at 8 slots, both tables double before a new key would push live entries above `(capacity * 3) / 4`, and updating an existing key never grows either table.
- Removing a key in the open table leaves a tombstone: a later key in the same probe run is still found, a new key reuses the tombstone, and a rehash drops every tombstone.
- 100,000 remove and reinsert cycles in each map keep the size and the values exact, force tombstone reuse in the open table and at least five resizes in both.
- `chain_map` and `open_map` print exactly the files in `tests/expected/`.
- `pitfall_clear_on_delete`, `pitfall_tombstone_full`, `pitfall_duplicate_key` and `pitfall_stale_rehash` print the wrong results the article describes: a cleared slot hides a live key, skipped tombstones make the table report full at three live keys, a duplicated key doubles the size, and a stale rehash loses a key.
- The tests and demos run clean under AddressSanitizer and UndefinedBehaviorSanitizer, and the maps and their keys are freed under LeakSanitizer.

The tests include the `src/` files with `main` renamed, so they test the same code the article shows rather than a copy.
