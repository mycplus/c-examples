cmake_minimum_required(VERSION 3.16)
project(priority_queue_c C)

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

# The article's min binary heap with stable handles, and the demo it prints.
add_executable(heap src/heap.c)

# Experiments: built, run by hand, not output-tested (the article quotes them).
add_executable(bench        src/bench.c)
add_executable(build_heap   src/build_heap.c)
add_executable(decrease_key src/decrease_key.c)

# Programs that print the mistakes the article warns about.
add_executable(pitfall_sift_down_left_only pitfalls/sift_down_left_only.c)
add_executable(pitfall_zero_based_parent   pitfalls/zero_based_parent.c)
add_executable(pitfall_build_heap_off_by_one pitfalls/build_heap_off_by_one.c)
add_executable(pitfall_stale_index         pitfalls/stale_index.c)

add_executable(test_heap tests/test_heap.c)

enable_testing()
add_test(NAME heap_unit COMMAND test_heap)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_heap
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:heap>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# Each pitfall prints the wrong result the article describes; the test passes
# only when that exact failure line appears.
add_test(NAME pitfall_sift_down_left_only COMMAND pitfall_sift_down_left_only)
set_tests_properties(pitfall_sift_down_left_only PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "pop order: 1 5 7 8 2 9, expected 1 2 5 7 8 9")
add_test(NAME pitfall_zero_based_parent COMMAND pitfall_zero_based_parent)
set_tests_properties(pitfall_zero_based_parent PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "pop 4: the root holds 5 while the minimum is 4")
add_test(NAME pitfall_build_heap_off_by_one COMMAND pitfall_build_heap_off_by_one)
set_tests_properties(pitfall_build_heap_off_by_one PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "heapify 9, 1, 2 -> peek 9, expected 1")
add_test(NAME pitfall_stale_index COMMAND pitfall_stale_index)
set_tests_properties(pitfall_stale_index PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "pop order: 5 20 30, expected 5 10 20")
