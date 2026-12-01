cmake_minimum_required(VERSION 3.16)
project(dynamic_array_in_c C)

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

# The article's growable int array and the demo it prints.
add_executable(darray src/darray.c)

# Experiments: built, run by hand, not output-tested (the article quotes them).
add_executable(growth src/growth.c)
add_executable(churn src/churn.c)

# Programs that print the mistakes the article warns about. Only lost_realloc
# fails deterministically without a sanitizer, so it is the one pitfall the
# build runs; the other four end in undefined behaviour and are run by the
# sanitizer job of the workflow, which greps the sanitizer report.
add_executable(pitfall_dangling_alias       pitfalls/dangling_alias.c)
add_executable(pitfall_clear_without_reset  pitfalls/clear_without_reset.c)
add_executable(pitfall_push_without_grow    pitfalls/push_without_grow.c)
add_executable(pitfall_lost_realloc         pitfalls/lost_realloc.c)
add_executable(pitfall_double_free          pitfalls/double_free.c)

# double_free deliberately frees the same block twice, and GCC's optimizer
# diagnoses that as -Wuse-after-free once it inlines the two frees. The
# AddressSanitizer run in the workflow is the check the article wants, so that
# one diagnostic is switched off for this pitfall only (GCC names it, Clang
# does not have that warning and needs no flag).
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  set_source_files_properties(pitfalls/double_free.c PROPERTIES
                              COMPILE_OPTIONS "-Wno-use-after-free")
endif()

add_executable(test_darray tests/test_darray.c)

enable_testing()
add_test(NAME darray_unit COMMAND test_darray)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_darray
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:darray>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# realloc fails on the impossible request, so the program prints the failure
# line the article quotes and exits normally. Without LeakSanitizer the leak is
# invisible; the sanitizer job runs the same binary under LeakSanitizer.
add_test(NAME pitfall_lost_realloc COMMAND pitfall_lost_realloc)
set_tests_properties(pitfall_lost_realloc PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "lost_realloc: realloc failed, the original buffer is leaked")
