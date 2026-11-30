cmake_minimum_required(VERSION 3.16)
project(hash_table_c C)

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

# The article's two maps; each main() prints its demo.
add_executable(chain_map src/chain_map.c)
add_executable(open_map  src/open_map.c)

# Experiments: built, run by hand, not output-tested (the article quotes them).
add_executable(probe_experiment src/probe_experiment.c)
add_executable(hash_quality     src/hash_quality.c)
add_executable(tombstones       src/tombstones.c)

# Programs that print the mistakes the article warns about.
add_executable(pitfall_clear_on_delete pitfalls/clear_on_delete.c)
add_executable(pitfall_tombstone_full  pitfalls/tombstone_full.c)
add_executable(pitfall_duplicate_key   pitfalls/duplicate_key.c)
add_executable(pitfall_stale_rehash    pitfalls/stale_rehash.c)

add_executable(test_chain_map tests/test_chain_map.c)
add_executable(test_open_map  tests/test_open_map.c)

enable_testing()
add_test(NAME chain_map_unit COMMAND test_chain_map)
add_test(NAME open_map_unit  COMMAND test_open_map)

# The article's printed demo outputs, checked byte for byte.
foreach(prog chain_map open_map)
  if(prog STREQUAL "chain_map")
    set(expected chaining)
  else()
    set(expected open_addressing)
  endif()
  add_test(NAME output_${prog}
           COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:${prog}>
                   -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/${expected}.txt
                   -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)
endforeach()

# Each pitfall prints the wrong result the article describes; the test passes
# only when that exact failure line appears.
add_test(NAME pitfall_clear_on_delete COMMAND pitfall_clear_on_delete)
set_tests_properties(pitfall_clear_on_delete PROPERTIES
                     PASS_REGULAR_EXPRESSION "get 19 -> missing, because slot 4 is now empty")
add_test(NAME pitfall_tombstone_full COMMAND pitfall_tombstone_full)
set_tests_properties(pitfall_tombstone_full PROPERTIES
                     PASS_REGULAR_EXPRESSION "insert 11 -> full true, live 3, tombstones 5")
add_test(NAME pitfall_duplicate_key COMMAND pitfall_duplicate_key)
set_tests_properties(pitfall_duplicate_key PROPERTIES
                     PASS_REGULAR_EXPRESSION "get alice -> 1, expected 2")
add_test(NAME pitfall_stale_rehash COMMAND pitfall_stale_rehash)
set_tests_properties(pitfall_stale_rehash PROPERTIES
                     PASS_REGULAR_EXPRESSION "get 30 -> missing, though it is stored in old bucket 2")
