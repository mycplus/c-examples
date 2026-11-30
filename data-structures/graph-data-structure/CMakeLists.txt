cmake_minimum_required(VERSION 3.16)
project(graph_data_structure_c C)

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

# The article's graph with both representations, and the demo it prints.
add_executable(graph src/graph.c)

# Experiments: built, run by hand, not output-tested (the article quotes them).
add_executable(representations src/representations.c)
if(NOT WIN32)
  # Fork, setrlimit and waitpid: POSIX only.
  add_executable(dfs_depth src/dfs_depth.c)
endif()

# Programs that print the mistakes the article warns about.
add_executable(pitfall_bfs_mark_on_dequeue  pitfalls/bfs_mark_on_dequeue.c)
add_executable(pitfall_matrix_unsymmetric   pitfalls/matrix_unsymmetric.c)
add_executable(pitfall_dfs_no_visited       pitfalls/dfs_no_visited.c)
add_executable(pitfall_distance_zero_sentinel pitfalls/distance_zero_sentinel.c)

add_executable(test_graph tests/test_graph.c)

enable_testing()
add_test(NAME graph_unit COMMAND test_graph)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_graph
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:graph>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# Each pitfall prints the wrong result the article describes; the test passes
# only when that exact failure line appears.
add_test(NAME pitfall_bfs_mark_on_dequeue COMMAND pitfall_bfs_mark_on_dequeue)
set_tests_properties(pitfall_bfs_mark_on_dequeue PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "BFS from 0 queued 7 entries for 4 vertices, expected 4")
add_test(NAME pitfall_matrix_unsymmetric COMMAND pitfall_matrix_unsymmetric)
set_tests_properties(pitfall_matrix_unsymmetric PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "BFS from 2 reached 1 of 3 vertices, expected 3")
add_test(NAME pitfall_dfs_no_visited COMMAND pitfall_dfs_no_visited)
set_tests_properties(pitfall_dfs_no_visited PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "DFS order: 0 2 1 2 1 2 1 2 1 2, expected 0 1 2")
add_test(NAME pitfall_distance_zero_sentinel COMMAND pitfall_distance_zero_sentinel)
set_tests_properties(pitfall_distance_zero_sentinel PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "vertex 3: distance 0, expected -1")
