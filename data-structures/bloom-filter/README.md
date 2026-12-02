# Bloom Filter in C

[![bloom-filter](https://github.com/mycplus/c-examples/actions/workflows/bloom-filter.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/bloom-filter.yml)

Companion code for [Bloom Filter in C and C++: Measured False Positives and the Bits-Per-Key Trade](https://www.mycplus.com/computer-science/data-structures/bloom-filter/) on MYCPLUS: a probabilistic Bloom filter over `int` keys with an explicit bit count and hash count, the bits stored in a byte array lowest bit first, the splitmix64 double hashing of the shared contract, the measured false-positive rate against the formula across bits per key and hash counts, and three pitfalls.

| File | What it is |
| --- | --- |
| `src/bloom_filter.c` | The article's `BloomFilter`: `bf_init`, `bf_free`, `bf_insert`, `bf_contains`, `bf_clear`, `bf_bits`, `bf_hashes`, `bf_size` and `bf_set_bits`, the byte array with bit `i` in byte `i / 8` and mask `1u << (i % 8)`, the splitmix64 double hashing, the set-bit count kept by the insert path, and the demo `main` |
| `src/fpr_experiment.c` | N = 100,000 inserts of keys 0 to 99,999 and Q = 100,000 absent queries 1,000,000 to 1,099,999 for each row: bits per key 4, 8, 12 and 16 with the formula's best k, then bits per key 8 with k = 1 to 8, printed as the measured rate, the theory rate and the ratio, with a stderr-only check that the sweep rises past its minimum at k = 6 |
| `pitfalls/` | Three programs with the mistakes the article warns about: a last index that drops the modulo and touches the byte past the bit array (the AddressSanitizer heap-buffer-overflow), a mask shifted by the whole bit index that loses every bit at index 8 or higher (deterministic false negatives), and a constant second hash that turns the k indexes into adjacent bits (the set-bit count looks healthy while the measured false-positive rate runs 11 times the formula) |
| `tests/` | Initialization and free, empty-filter calls, insert and the probably-present return, query, a second implementation of the mix function and the index formula, the bit layout, clear, the maintained set-bit count against an independent popcount, a 20,000-operation differential run against a boolean model, the demo contract, and the expected byte-for-byte output of the demo |

## Bloom filter conventions

- Keys are unique enough for a filter that does not store them: the set is only the bit array, so `int` keys are widened to `uint64_t` before hashing and nothing else is kept. The filter has `m` addressable bits in `(m + 7) / 8` bytes; bit `i` is bit `i % 8` of byte `i / 8`, counting from the lowest bit, so the array bytes are the same on every platform.
- The two hashes follow the contract. `mix` is the splitmix64 finalizer: `z ^= z >> 30`, multiply by `0xBF58476D1CE4E5B9`, `z ^= z >> 27`, multiply by `0x94D049BB133111EB`, `z ^= z >> 31`. Then `h1 = mix(key ^ 0x9E3779B97F4A7C15)`, `h2 = mix(key ^ 0xBF58476D1CE4E5B9) | 1` and `index(i) = (h1 + i * h2) % m`. The `| 1` makes `h2` odd so the stride cannot be a multiple of an even power of two that divides `m`, and the 64-bit sums wrap.
- `bf_init` takes the bit count and hash count, rejects either size at zero and overflow of the byte count, and calloc zeroes the array. `bf_free` frees the array and leaves a zeroed structure whose calls fail cleanly.
- `bf_insert` checks all k bits before marking any of them, so its return value is the answer a query would have given before the insert: true when the key was probably present. The insert then marks the k bits and increments the insert counter by one. A repeated insert returns true and sets no new bit. `bf_size` counts those insert calls since the last clear, not distinct keys.
- `bf_contains` is the AND of the key's k bits. A true answer means probably present; a false answer means certainly absent. No false negatives occur while the same indexes are queried with the same hashes.
- `bf_clear` zeroes the bit array, the insert counter and the set-bit counter and keeps the bit count and hash count. Deletion is not supported: clearing one key's bits could clear a bit another key shares, and that would create false negatives.
- `bf_set_bits` is the popcount of the bit array, maintained by the insert path so it reads in constant time instead of walking the array.
- The C++ companion uses the same bit layout, the same `mix`, `h1`, `h2` and index formula, and the same experiment inputs, so the demo output and the false-positive table are byte-identical between the two languages.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests include `src/bloom_filter.c` with `main` renamed, so they test the same file the article shows rather than a copy. Run the experiment by hand to see the table:

```sh
./build/fpr_experiment
```

## The false-positive experiment

For each row the experiment builds a fresh filter with `m = bits_per_key * 100000` bits and k hashes, inserts the 100,000 keys 0 to 99,999, then queries the 100,000 absent keys 1,000,000 to 1,099,999 and counts the false positives. The measured column is that count divided by 100,000. The theory column is `(1 - e ^ (-k n / m)) ^ k` with n = 100,000, printed with six decimals; the ratio column is measured divided by theory with three decimals. The first block uses the hash count that minimizes the formula, `k = round(bits_per_key * ln 2)`; the second block fixes bits per key at 8 and sweeps k from 1 to 8, both sides of the optimum.

| bits/key | k | measured | theory | ratio |
| ---: | ---: | ---: | ---: | ---: |
| 4 | 3 | 0.147580 | 0.146892 | 1.005 |
| 8 | 6 | 0.021760 | 0.021577 | 1.008 |
| 12 | 8 | 0.003310 | 0.003142 | 1.053 |
| 16 | 11 | 0.000470 | 0.000459 | 1.025 |
| 8 | 1 | 0.115280 | 0.117503 | 0.981 |
| 8 | 2 | 0.048220 | 0.048929 | 0.986 |
| 8 | 3 | 0.031630 | 0.030579 | 1.034 |
| 8 | 4 | 0.024660 | 0.023969 | 1.029 |
| 8 | 5 | 0.021890 | 0.021679 | 1.010 |
| 8 | 6 | 0.021760 | 0.021577 | 1.008 |
| 8 | 7 | 0.022860 | 0.022930 | 0.997 |
| 8 | 8 | 0.026010 | 0.025492 | 1.020 |

The measured rates follow the formula within about 5 percent at every row. The largest relative gap is the 12 bits per key row, where 331 false positives are 5.3 percent above the 314.2 the formula predicts; that is under one standard deviation of an ideal 314-count, sqrt(314 * (1 - 0.003142)) = 17.7, so it is measurement noise rather than a defect in the hashes. At 16 bits per key the filter produces 47 false positives against 45.9 expected, a rate of about one in 2,100. Each row is deterministic: the same keys, the same hashes and the same bit marks print the same fourteen lines on every platform and both compilers.

The k sweep covers both sides of the optimum. Raising k from 1 to 6 at 8 bits per key drops the measured rate from 0.115280 to 0.021760, a factor of 5.3; the formula's minimum at `8 ln 2 = 5.545` lies between k = 5 and k = 6, and past it the rate climbs again to 0.022860 at k = 7 and 0.026010 at k = 8, which is 1.20 times the k = 6 low. Measured and theory trace the same U: theory is 0.021577 at k = 6, 0.022930 at k = 7 and 0.025492 at k = 8, and the measured minimum sits at k = 6, the hash count nearest the continuous optimum. The experiment checks that shape internally with the integer false-positive counts and exits non-zero if the sweep does not fall to the k = 6 minimum and rise after it; the check writes only to stderr, so the table bytes stay fixed. Going the other way, 16 bits per key at the optimum k produces about one false positive in 2,100 queries, 7.0 times fewer than 12 bits per key and 314 times fewer than 4 bits per key.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform, and the demo prints no false-positive probe, so its output does not depend on hash values.
- Initialization rejects a zero bit count, a zero hash count and a bit count that would overflow the byte count; the free leaves a zeroed structure; a second free is safe; every call on the freed structure fails cleanly; a reinitialized structure works.
- Insert, repeated insert, query, the probably-present return, clear and reuse are covered as units.
- The mix function, `h1`, `h2` and the index formula are checked against a second implementation written from the contract, including the odd `h2` and the wrapped 64-bit sum.
- Every inserted key is checked against the reference index set: the bit is at byte `index / 8` and mask `1u << (index % 8)`, the popcount is the number of distinct indexes, and a fresh filter per key keeps a false positive from disturbing the count.
- The maintained set-bit count equals an independent popcount after every insert of a 50-insert sweep and never exceeds the bit count.
- 20,000 random insert, query and clear calls agree with a boolean model: a key in the model is always reported present, the size counts the inserts since the last clear, and the set-bit count equals the popcount throughout.
- The false-positive experiment prints the deterministic table and checks that the k sweep falls to its minimum at k = 6 and rises again; the build checks the header, the 16 bits per key row and the k = 8 row that shows the rise, and the workflow checks every row against the captured numbers.
- `pitfall_wrong_bit_mask` prints 2 set bits and 20 false negatives out of 20 inserted keys for the buggy mask against 36 set bits and 0 false negatives for the correct one, and the build checks the buggy line.
- `pitfall_constant_second_hash` prints 422294 set bits for the constant second hash, close to the 422516 the contract hash sets, while its measured false-positive rate is 0.246250 against the 0.021577 formula, a ratio of 11.413; the build checks that line.
- `pitfall_bit_index_out_of_bounds` is compiled by every build; the sanitizer job of the workflow runs it and checks the AddressSanitizer `heap-buffer-overflow` report.
- The tests, the demo, the experiment and the two deterministic pitfalls run clean under AddressSanitizer and UndefinedBehaviorSanitizer, including LeakSanitizer, on GCC and Clang.

There are no third-party dependencies.
