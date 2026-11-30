cmake_minimum_required(VERSION 3.16)
project(queue_c C)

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

add_executable(array_queue  src/array_queue.c)
add_executable(linked_queue src/linked_queue.c)
add_executable(ambiguity    src/ambiguity.c)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")   # mallinfo2() is glibc-specific
  add_executable(memory     src/memory.c)
endif()

add_executable(pitfall_no_count       pitfalls/no_count.c)
add_executable(pitfall_wrapped_growth pitfalls/wrapped_growth.c)
add_executable(pitfall_missing_modulo pitfalls/missing_modulo.c)
add_executable(pitfall_empty_sentinel pitfalls/empty_sentinel.c)

add_executable(test_array_queue  tests/test_array_queue.c)
add_executable(test_linked_queue tests/test_linked_queue.c)

enable_testing()
add_test(NAME array_queue_unit  COMMAND test_array_queue)
add_test(NAME linked_queue_unit COMMAND test_linked_queue)
# The article's printed outputs, checked byte for byte
foreach(prog array_queue linked_queue)
  add_test(NAME output_${prog}
           COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:${prog}>
                   -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/${prog}.txt
                   -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)
endforeach()
# Three pitfalls print the wrong result the article describes
add_test(NAME pitfall_no_count COMMAND pitfall_no_count)
set_tests_properties(pitfall_no_count PROPERTIES
                     PASS_REGULAR_EXPRESSION "capacity 4, after 4 pushes: empty true, pop -> false")
add_test(NAME pitfall_wrapped_growth COMMAND pitfall_wrapped_growth)
set_tests_properties(pitfall_wrapped_growth PROPERTIES
                     PASS_REGULAR_EXPRESSION "drain -> 9 10 11 4 5 6 7 8 12")
add_test(NAME pitfall_empty_sentinel COMMAND pitfall_empty_sentinel)
set_tests_properties(pitfall_empty_sentinel PROPERTIES
                     PASS_REGULAR_EXPRESSION "cannot tell the two apart: true")
# The out-of-bounds write is only visible under AddressSanitizer, so this test
# is registered when the build carries the sanitizer flags.
if(CMAKE_C_FLAGS MATCHES "fsanitize=address")
  add_test(NAME pitfall_missing_modulo COMMAND pitfall_missing_modulo)
  set_tests_properties(pitfall_missing_modulo PROPERTIES WILL_FAIL TRUE)
endif()
