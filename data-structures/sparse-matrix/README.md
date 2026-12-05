# Sparse Matrix in C

[![sparse-matrix](https://github.com/mycplus/c-examples/actions/workflows/sparse-matrix.yml/badge.svg)](https://github.com/mycplus/c-examples/actions/workflows/sparse-matrix.yml)

Companion code for [Sparse Matrix in C: COO, CSR and CSC Memory and Multiply Time](https://www.mycplus.com/computer-science/data-structures/sparse-matrix/) on MYCPLUS: a sparse matrix of `double` values in coordinate (COO), compressed sparse row (CSR) and compressed sparse column (CSC) form, a triplet builder that sums duplicate coordinates, the COO to CSR and COO to CSC conversions, four matrix-vector products checked against a dense array, the measured bytes and product time at 1, 10 and 50 percent density, and five pitfalls.

| File | What it is |
| --- | --- |
| `src/sparse_matrix.c` | The article's `Triple`, `Coo`, `Csr` and `Csc`: `coo_build` (sorts the triplets by row and column and sums a repeated coordinate into one entry), `coo_free`, `coo_to_csr`, `csr_free`, `coo_to_csc`, `csc_free`, `coo_to_dense`, `spmv_dense`, `spmv_coo`, `spmv_csr`, `spmv_csc`, the four byte helpers and `max_abs_diff`, and the demo `main` |
| `src/memory_experiment.c` | n = 1024 at 1, 10 and 50 percent density: 10,486, 104,858 and 524,288 unique coordinates from the seeded xorshift64 generator and an n * n bit map, then the dense, COO, CSR and CSC bytes and the csr_vs_dense ratio, with every count checked against the array formula |
| `src/spmv_experiment.c` | The same three matrices and the deterministic `x[i] = (i % 7 - 3) * 0.5`: 100 products per format, the total milliseconds of the dense, COO, CSR and CSC loops, csr_speedup, and the maximum absolute difference against the dense product |
| `pitfalls/` | Five programs with the mistakes the article warns about: a `row_ptr` allocated with n entries instead of n + 1 (the AddressSanitizer heap-buffer-overflow), a row loop that starts one entry late (wrong y), a builder that keeps duplicate coordinates (wrong y), a CSC product that writes `y[col]` instead of `y[row_idx[at]]` (wrong y), and a dense baseline that indexes `a[col * n + row]` (wrong y) |
| `tests/` | The builder and its sort order, duplicate summing, the conversions with empty rows and columns, the four products against the dense one, the byte helpers including the experiment's exact numbers, invalid input, a 200-step differential run against an array model, the demo contract, and the expected byte-for-byte output of the demo |

## Sparse matrix conventions

- The matrix is square with n rows and n columns, integer indexes and `double` values. Only nonzeros are stored, and the same logical matrix can be held in four forms: COO as `row`, `col` and `val` arrays sorted by (row, col), CSR as `val`, `col_idx` and `row_ptr` with n + 1 row boundaries, CSC as `val`, `row_idx` and `col_ptr` with n + 1 column boundaries, and dense as `a[row * n + col]`.
- `coo_build` takes a triplet list and produces the COO form: it copies the triplets, rejects a row or column outside 0 to n - 1, sorts by row and then column, and adds the values of a repeated coordinate into one entry, so a coordinate appears at most once. A sum that reaches 0 keeps its entry rather than dropping it. The order must be at least 1.
- `coo_to_csr` and `coo_to_csc` do not sort. They count the entries per row or column, prefix-sum the count into `row_ptr` or `col_ptr`, then place every COO entry at the next free slot of its row or column. The COO order makes the columns of a CSR row, and the rows of a CSC column, ascending.
- Each `spmv` function computes y = A x and zeroes y first, so the caller passes only the output array. The dense loop sums a row in column order; the COO loop adds every entry to `y[row]`; the CSR loop sums each row slice into a scalar; the CSC loop adds each stored value to `y[row_idx[at]]`. `max_abs_diff` compares two result vectors.
- The byte helpers are the sum of the arrays a form needs: 16 bytes per COO entry and 12 bytes per CSR or CSC entry plus 4 bytes per row or column boundary, with 4-byte `int` and 8-byte `double`, and 8 bytes per dense cell. `tests/test_sparse_matrix.c` asserts those two widths and every helper against its formula; the memory experiment asserts the byte counts it prints.
- The deterministic generator is xorshift64 seeded with `88172645463325252` for every density. A coordinate is drawn as `next() % (n * n)` and kept only when its bit in an n * n bit map is clear, so the sampled coordinates are unique and the target count is exact: `round(permille / 1000 * n * n)` in integer arithmetic. Every entry then takes a value from `(next() % 2001 - 1000) / 100.0`. The generator block in `src/memory_experiment.c` and `src/spmv_experiment.c` is identical, so both experiments build the same matrix.
- The demo prints exactly the thirteen lines in `tests/expected/ordered.txt`: the COO, CSR and CSC arrays of the 4x4 matrix with (0,0)=1.5, (0,3)=5.5, (1,1)=2.5, (2,2)=3.5 and (3,3)=4.5, the product with x all ones, and the largest difference from the dense product. The output is ASCII with LF line endings.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests include `src/sparse_matrix.c` with `main` renamed, so they test the same file the article shows rather than a copy. Run the two experiments by hand to see the tables:

```sh
./build/memory_experiment
./build/spmv_experiment
```

## The memory experiment

For each density the experiment samples the unique coordinates, gives them values, builds the COO form and converts it to CSR and CSC. The byte columns come from the four helpers; the program fails if one disagrees with the array arithmetic. The dense baseline is the n * n double array the sparse forms are compared against.

| density | nnz | dense_bytes | coo_bytes | csr_bytes | csc_bytes | csr_vs_dense |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1% | 10486 | 8388608 | 167776 | 129932 | 129932 | 0.015 |
| 10% | 104858 | 8388608 | 1677728 | 1262396 | 1262396 | 0.150 |
| 50% | 524288 | 8388608 | 8388608 | 6295556 | 6295556 | 0.750 |

The dense array is 8 * 1024 * 1024 = 8,388,608 bytes at every density, while the sparse forms grow with nnz. At 1 percent, COO stores 16 * 10,486 = 167,776 bytes, 50.0 times less than dense, and CSR stores 12 * 10,486 + 4 * 1,025 = 129,932 bytes, 64.6 times less. At 10 percent the same arithmetic gives 1,677,728 COO bytes (5.0 times less) and 1,262,396 CSR bytes (6.6 times less). At 50 percent COO reaches 8,388,608 bytes, exactly the dense size because 16 bytes per entry times n * n / 2 entries equals 8 bytes per cell times n * n cells, and CSR is 6,295,556 bytes, 0.750 of the dense array and 1.33 times smaller. CSR becomes larger than dense above 12 * nnz + 4 * (n + 1) = 8 * n * n, that is above 698,709 entries or 66.6 percent density, which no row of the table reaches. The ratio column is csr_bytes / dense_bytes with three decimals: 0.015, 0.150 and 0.750.

## The matrix-vector experiment

For each density the experiment computes y = A x once in each form and checks it against the dense result, then times 100 products per form. The vector is `x[i] = (i % 7 - 3) * 0.5`. The milliseconds are wall clock time of the whole loop, and csr_speedup is dense_ms / csr_ms with two decimals. The maximum absolute difference of the sparse results from the dense one is below 1e-9 in every row and prints as 0.000000.

| density | nnz | dense_ms | coo_ms | csr_ms | csc_ms | csr_speedup |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1% | 10486 | 108.188 | 1.789 | 1.023 | 0.930 | 105.79 |
| 10% | 104858 | 105.216 | 22.348 | 9.304 | 7.648 | 11.31 |
| 50% | 524288 | 107.263 | 123.282 | 53.822 | 32.740 | 1.99 |

The dense loop moves 100 * 1,048,576 = 104,857,600 cells per density, so its time stays near 105 to 108 milliseconds from row to row. The CSR loop moves 100 * nnz entries: 1,048,600 at 1 percent, 10,485,800 at 10 percent and 52,428,800 at 50 percent. That is 100, 10 and 2 times fewer entries than the dense loop, and the measured speedups are 105.79, 11.31 and 1.99.

Two details shape the numbers. First, the dense loop and the CSR row loop both accumulate into one scalar per row, so their adds sit in a dependency chain of one add every 4 cycles; at about 4 GHz that is roughly 105 milliseconds for 104.9 million dense adds and 52 milliseconds for 52.4 million CSR adds at 50 percent, which is the measured order. The CSC loop adds to a different row of y each time, so consecutive adds are independent and the processor overlaps them; that is why CSC is faster than CSR at 10 and 50 percent even though both visit the same nnz entries. This is instruction-level parallelism, not a smaller operation count. Second, COO keeps two ints and one double per entry, 16 bytes against the dense 8 bytes per cell, so at 50 percent it reads as many bytes as dense does and is slower (123.282 against 107.263 milliseconds). All four times belong to one capture on the test machine; they vary between runs and the build does not assert them.

## What the build checks

- Compiles with GCC and Clang under C11 and C17 with `-Wall -Wextra -pedantic -Werror`, and with MSVC under `/W4 /WX`.
- The demo prints exactly the file in `tests/expected/ordered.txt`, every build and every platform: the 4x4 matrix's COO, CSR and CSC arrays, y = A x with x all ones and the largest difference from the dense product.
- The builder sorts by row and column and sums repeated coordinates; a sum that reaches zero keeps its entry; an order below 1, a negative count, a NULL list with a positive count and a row or column outside the matrix are rejected without leaking or modifying the caller's structure.
- The conversions produce the exact CSR and CSC arrays of the demo matrix, including rows and columns that only have entries at their ends; an empty matrix converts to zeroed row and column pointers and every product is all zeros.
- The four products agree with the dense product on the demo matrix, the 1x1 case and an 8x8 matrix built from 1,000 triplets added five at a time, so the model and the builder see many repeated coordinates; the comparison runs after every step and uses a 1e-9 tolerance.
- The byte helpers return 80 bytes for each sparse form of the 5-entry 4x4 matrix and 128 bytes for its dense array, and they reproduce the memory table's values: 129,932 CSR bytes at 10,486 entries, 1,262,396 at 104,858, 6,295,556 at 524,288 and 8,388,608 dense bytes at n = 1024.
- The memory experiment prints the deterministic table and the build checks the header and all three rows; the SpMV experiment prints the exact nnz rows and the 0.000000 difference lines, and the times are not asserted.
- `pitfall_csr_loop_off_by_one` prints the wrong y 5.50 0.00 0.00 0.00 against 7.00 2.50 3.50 4.50, `pitfall_coo_duplicates_not_summed` prints 6.50 2.50 3.50 4.50 against the same expected y, `pitfall_csc_column_as_row` prints 1.50 2.50 3.50 10.00 and `pitfall_dense_column_major_index` prints 1.50 2.50 3.50 10.00 against the row-major result; the build checks each of those lines.
- `pitfall_csr_row_ptr_short` is compiled by every build; the sanitizer job of the workflow runs it and checks the AddressSanitizer `heap-buffer-overflow` report, whose summary names `build_csr` and one entry past the four-entry `row_ptr`.
- The tests, the demo, both experiments and the four deterministic pitfalls run clean under AddressSanitizer and UndefinedBehaviorSanitizer, including LeakSanitizer, on GCC and Clang.

The build does not check the timing columns. They come from one capture on one machine and vary between runs; the byte columns, the nnz columns and the difference lines are deterministic and are asserted. There are no third-party dependencies.
