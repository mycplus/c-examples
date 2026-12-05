cmake_minimum_required(VERSION 3.16)
project(sparse_matrix C)

if(NOT DEFINED CMAKE_C_STANDARD)
  set(CMAKE_C_STANDARD 11)
endif()
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/W4 /WX)
else()
  add_compile_options(-Wall -Wextra -pedantic -Werror)
endif()

# The tests and the experiments include src/sparse_matrix.c by name with main()
# renamed, so they compile the file the article shows rather than a copy.
include_directories(src)

# The article's COO, CSR and CSC formats, the conversions and the four
# matrix-vector products, with the demo main.
add_executable(sparse_matrix src/sparse_matrix.c)

# The bytes of each representation at 1, 10 and 50 percent density, section 5.1.
add_executable(memory_experiment src/memory_experiment.c)

# The matrix-vector product time of the four formats, section 5.2.
add_executable(spmv_experiment src/spmv_experiment.c)

# The deterministic pitfalls print the wrong y the article describes.
add_executable(pitfall_csr_loop_off_by_one pitfalls/csr_loop_off_by_one.c)
add_executable(pitfall_coo_duplicates_not_summed
               pitfalls/coo_duplicates_not_summed.c)
add_executable(pitfall_csc_column_as_row pitfalls/csc_column_as_row.c)
add_executable(pitfall_dense_column_major_index
               pitfalls/dense_column_major_index.c)

# The short row_ptr is compiled by every build and run by the sanitizer job of
# the workflow, which checks the AddressSanitizer report. Running it without a
# sanitizer is undefined behaviour.
add_executable(pitfall_csr_row_ptr_short pitfalls/csr_row_ptr_short.c)

# Includes src/sparse_matrix.c with main() renamed, so it tests the shipped code.
add_executable(test_sparse_matrix tests/test_sparse_matrix.c)

enable_testing()
add_test(NAME sparse_matrix_unit COMMAND test_sparse_matrix)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_sparse_matrix
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:sparse_matrix>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# The memory table is deterministic: its density, nnz and byte columns are
# asserted here and the workflow checks every row.
add_test(NAME memory_header COMMAND memory_experiment)
set_tests_properties(memory_header PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "matrix 1024x1024, entries 1048576, dense bytes 8388608")
add_test(NAME memory_table_1pct COMMAND memory_experiment)
set_tests_properties(memory_table_1pct PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "1%       10486    8388608      167776     129932     129932     0.015")
add_test(NAME memory_table_10pct COMMAND memory_experiment)
set_tests_properties(memory_table_10pct PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "10%      104858   8388608      1677728    1262396    1262396    0.150")
add_test(NAME memory_table_50pct COMMAND memory_experiment)
set_tests_properties(memory_table_50pct PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "50%      524288   8388608      8388608    6295556    6295556    0.750")

# The SpMV table has four deterministic columns (density and nnz) and a
# deterministic difference line; the times are machine timings and are never
# asserted.
add_test(NAME spmv_table_header COMMAND spmv_experiment)
set_tests_properties(spmv_table_header PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "matrix 1024x1024, 100 matrix-vector products per format")
add_test(NAME spmv_nnz_1pct COMMAND spmv_experiment)
set_tests_properties(spmv_nnz_1pct PROPERTIES
                     PASS_REGULAR_EXPRESSION "1%       10486    [0-9]")
add_test(NAME spmv_nnz_10pct COMMAND spmv_experiment)
set_tests_properties(spmv_nnz_10pct PROPERTIES
                     PASS_REGULAR_EXPRESSION "10%      104858   [0-9]")
add_test(NAME spmv_nnz_50pct COMMAND spmv_experiment)
set_tests_properties(spmv_nnz_50pct PROPERTIES
                     PASS_REGULAR_EXPRESSION "50%      524288   [0-9]")
add_test(NAME spmv_diff_1pct COMMAND spmv_experiment)
set_tests_properties(spmv_diff_1pct PROPERTIES
                     PASS_REGULAR_EXPRESSION "max diff vs dense, 1%: 0.000000")
add_test(NAME spmv_diff_50pct COMMAND spmv_experiment)
set_tests_properties(spmv_diff_50pct PROPERTIES
                     PASS_REGULAR_EXPRESSION "max diff vs dense, 50%: 0.000000")

# The four deterministic pitfalls print the wrong and the expected y.
add_test(NAME pitfall_csr_loop_off_by_one COMMAND pitfall_csr_loop_off_by_one)
set_tests_properties(pitfall_csr_loop_off_by_one PROPERTIES
                     PASS_REGULAR_EXPRESSION "wrong y: 5.50 0.00 0.00 0.00")
add_test(NAME pitfall_coo_duplicates_not_summed
         COMMAND pitfall_coo_duplicates_not_summed)
set_tests_properties(pitfall_coo_duplicates_not_summed PROPERTIES
                     PASS_REGULAR_EXPRESSION "wrong y: 6.50 2.50 3.50 4.50")
add_test(NAME pitfall_csc_column_as_row COMMAND pitfall_csc_column_as_row)
set_tests_properties(pitfall_csc_column_as_row PROPERTIES
                     PASS_REGULAR_EXPRESSION "wrong y: 1.50 2.50 3.50 10.00")
add_test(NAME pitfall_dense_column_major_index
         COMMAND pitfall_dense_column_major_index)
set_tests_properties(pitfall_dense_column_major_index PROPERTIES
                     PASS_REGULAR_EXPRESSION "wrong y: 1.50 2.50 3.50 10.00")
