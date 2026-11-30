cmake_minimum_required(VERSION 3.16)
project(binary_search_tree_c C)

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

# The article's tree and the ordered demo it prints.
add_executable(bst src/bst.c)

# Experiments: built, run by hand, not output-tested (the article quotes them).
add_executable(shape_experiment   src/shape_experiment.c)
add_executable(delete_experiment  src/delete_experiment.c)
add_executable(ordered_experiment src/ordered_experiment.c)

# Programs that print the mistakes the article warns about.
add_executable(pitfall_successor_no_ancestor pitfalls/successor_no_ancestor.c)
add_executable(pitfall_floor_ceiling_swapped pitfalls/floor_ceiling_swapped.c)
add_executable(pitfall_delete_two_children_leak pitfalls/delete_two_children_leak.c)
add_executable(pitfall_duplicate_keys pitfalls/duplicate_keys.c)

add_executable(test_bst tests/test_bst.c)

enable_testing()
add_test(NAME bst_unit COMMAND test_bst)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_bst
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:bst>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# Each pitfall prints the wrong result the article describes; the test passes
# only when that exact failure line appears. The two-child delete pitfall is
# also run under LeakSanitizer by the workflow, which greps its leak summary.
add_test(NAME pitfall_successor_no_ancestor
         COMMAND pitfall_successor_no_ancestor)
set_tests_properties(pitfall_successor_no_ancestor PROPERTIES
                     PASS_REGULAR_EXPRESSION "successor 60 -> none, expected 70")
add_test(NAME pitfall_floor_ceiling_swapped
         COMMAND pitfall_floor_ceiling_swapped)
set_tests_properties(pitfall_floor_ceiling_swapped PROPERTIES
                     PASS_REGULAR_EXPRESSION "floor 45 -> 50, expected 40")
add_test(NAME pitfall_delete_two_children_leak
         COMMAND pitfall_delete_two_children_leak)
set_tests_properties(pitfall_delete_two_children_leak PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "in-order after delete 50: 20 30 40 60 70 80")
add_test(NAME pitfall_duplicate_keys COMMAND pitfall_duplicate_keys)
set_tests_properties(pitfall_duplicate_keys PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "insert 40 twice -> size 2, expected 1")
