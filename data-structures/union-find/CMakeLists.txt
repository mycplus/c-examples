cmake_minimum_required(VERSION 3.16)
project(union_find C)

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

# The article's disjoint-set forest and the demo it prints.
add_executable(union_find src/union_find.c)

# The four-policy depth experiment. Its output is deterministic, so the build
# runs it and checks the chain row the article quotes.
add_executable(depth_experiment src/depth_experiment.c)

# recursive_find overflows the stack on purpose: the build only compiles it and
# the sanitizer job of the workflow runs it and checks the AddressSanitizer
# report.
add_executable(pitfall_recursive_find pitfalls/recursive_find.c)

# no_compression fails deterministically without a sanitizer, so the build runs
# it and checks the hop count the article quotes.
add_executable(pitfall_no_compression pitfalls/no_compression.c)

add_executable(test_union_find tests/test_union_find.c)

enable_testing()
add_test(NAME union_find_unit COMMAND test_union_find)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_union_find
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:union_find>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

add_test(NAME depth_experiment COMMAND depth_experiment)
set_tests_properties(depth_experiment PROPERTIES
                     PASS_REGULAR_EXPRESSION "49995000       9999")

add_test(NAME pitfall_no_compression COMMAND pitfall_no_compression)
set_tests_properties(pitfall_no_compression PROPERTIES
                     PASS_REGULAR_EXPRESSION "9999 hops to root 9999")
