cmake_minimum_required(VERSION 3.16)
project(bloom_filter C)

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

# The article's Bloom filter and the demo it prints.
add_executable(bloom_filter src/bloom_filter.c)

# The measured false-positive rate against the formula, section 5.
add_executable(fpr_experiment src/fpr_experiment.c)
if(NOT MSVC)
  target_link_libraries(fpr_experiment m)
endif()

# The deterministic false-negative and collapsed-stride pitfalls are built and
# run by the build; the out-of-bounds pitfall is compiled by every build and run
# by the sanitizer job of the workflow, which checks the AddressSanitizer
# report. Running it without a sanitizer is undefined behaviour.
add_executable(pitfall_bit_index_out_of_bounds
               pitfalls/bit_index_out_of_bounds.c)
add_executable(pitfall_wrong_bit_mask pitfalls/wrong_bit_mask.c)
add_executable(pitfall_constant_second_hash pitfalls/constant_second_hash.c)
if(NOT MSVC)
  target_link_libraries(pitfall_constant_second_hash m)
endif()

# Includes src/bloom_filter.c with main() renamed, so it tests the shipped code.
add_executable(test_bloom_filter tests/test_bloom_filter.c)

enable_testing()
add_test(NAME bloom_filter_unit COMMAND test_bloom_filter)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_bloom_filter
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:bloom_filter>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# The FPR table is deterministic. The build checks the header, the 16 bits per
# key row and the k = 8 row that shows the rate rising past the optimum; the
# workflow checks every row.
add_test(NAME fpr_experiment COMMAND fpr_experiment)
set_tests_properties(fpr_experiment PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "false positives: N=100000 inserted, Q=100000 absent queries")
add_test(NAME fpr_table COMMAND fpr_experiment)
set_tests_properties(fpr_table PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "16        11  0.000470  0.000459  1.025")
add_test(NAME fpr_sweep_rise COMMAND fpr_experiment)
set_tests_properties(fpr_sweep_rise PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "8         8   0.026010  0.025492  1.020")

# The deterministic pitfalls print the wrong and the measured answer.
add_test(NAME pitfall_wrong_bit_mask COMMAND pitfall_wrong_bit_mask)
set_tests_properties(pitfall_wrong_bit_mask PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "buggy filter: set bits 2, false negatives 20 of 20 inserted keys")
add_test(NAME pitfall_constant_second_hash COMMAND pitfall_constant_second_hash)
set_tests_properties(pitfall_constant_second_hash PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "constant h2: set bits 422294, measured 0.246250, formula 0.021577, ratio 11.413")
