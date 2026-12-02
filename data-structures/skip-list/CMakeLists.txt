cmake_minimum_required(VERSION 3.16)
project(skip_list C)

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

# The article's skip list and the demo it prints.
add_executable(skip_list src/skip_list.c)

# The measured level distribution of N = 100,000 inserts.
add_executable(level_experiment src/level_experiment.c)

# The successful-lookup comparisons against an insert-only AVL tree.
add_executable(lookup_experiment src/lookup_experiment.c)

# search_misses_level fails deterministically without a sanitizer, so the build
# runs it and checks the answer the article quotes.
add_executable(pitfall_search_misses_level pitfalls/search_misses_level.c)

# The dangling-pointer and off-by-one pitfalls are compiled by every build and
# run by the sanitizer job of the workflow, which checks the AddressSanitizer
# report. Running them without a sanitizer is undefined behaviour.
add_executable(pitfall_delete_leaves_dangling pitfalls/delete_leaves_dangling.c)
add_executable(pitfall_forward_array_off_by_one
               pitfalls/forward_array_off_by_one.c)

# Includes src/skip_list.c with main() renamed, so it tests the shipped code.
add_executable(test_skip_list tests/test_skip_list.c)

enable_testing()
add_test(NAME skip_list_unit COMMAND test_skip_list)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_skip_list
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:skip_list>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# The level experiment is deterministic; the build checks its first row.
add_test(NAME level_experiment COMMAND level_experiment)
set_tests_properties(level_experiment PROPERTIES
                     PASS_REGULAR_EXPRESSION "1 +100000 +1.000000 +1.000000")

# The lookup experiment is deterministic; the build checks the largest row.
add_test(NAME lookup_experiment COMMAND lookup_experiment)
set_tests_properties(lookup_experiment PROPERTIES
                     PASS_REGULAR_EXPRESSION "100000 +29.906 +15.689 +9 +16")

# The deterministic pitfall prints the wrong and the correct answer.
add_test(NAME pitfall_search_misses_level COMMAND pitfall_search_misses_level)
set_tests_properties(pitfall_search_misses_level PROPERTIES
                     PASS_REGULAR_EXPRESSION "wrong search 30 -> false")
