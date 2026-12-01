cmake_minimum_required(VERSION 3.16)
project(doubly_linked_list_c C)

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

# The article's circular sentinel list and the demo it prints.
add_executable(dlist src/dlist.c)

# Experiments: built, run by hand, not output-tested (the article quotes them).
add_executable(sentinel_branches src/sentinel_branches.c)
add_executable(rotate src/rotate.c)

# Programs that print the mistakes the article warns about. broken_unlink and
# stale_tail only fail visibly under AddressSanitizer, so the sanitizer job of
# the workflow runs them and greps the report; they are built here but not
# registered as tests.
add_executable(pitfall_broken_unlink           pitfalls/broken_unlink.c)
add_executable(pitfall_sentinel_skip           pitfalls/sentinel_skip.c)
add_executable(pitfall_stale_tail              pitfalls/stale_tail.c)
add_executable(pitfall_push_front_forgets_prev pitfalls/push_front_forgets_prev.c)

add_executable(test_dlist tests/test_dlist.c)

enable_testing()
add_test(NAME dlist_unit COMMAND test_dlist)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_dlist
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:dlist>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# Each deterministic pitfall prints the wrong result the article describes; the
# test passes only when that exact failure line appears.
add_test(NAME pitfall_sentinel_skip COMMAND pitfall_sentinel_skip)
set_tests_properties(pitfall_sentinel_skip PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "walk stopping at NULL after 10 steps: 10 20 30 40 -1 10 20 30 40 -1")
add_test(NAME pitfall_push_front_forgets_prev
         COMMAND pitfall_push_front_forgets_prev)
set_tests_properties(pitfall_push_front_forgets_prev PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "reverse: 30 20 10, expected 30 20 10 5")
