cmake_minimum_required(VERSION 3.16)
project(circular_buffer C)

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

# The lock-free SPSC ring, its benchmark and the non-atomic pitfall need C11
# atomics and pthreads. Turning this on adds targets that compile them with
# ThreadSanitizer and two tests: the clean threaded test must pass without a
# warning, and the non-atomic pitfall must report the data race.
option(ENABLE_TSAN "Add ThreadSanitizer targets for the SPSC ring and its non-atomic pitfall" OFF)

# The article's ring buffer and the demo it prints.
add_executable(ring src/ring.c)

# Experiments: built and run by hand; the article quotes their output.
add_executable(bench_wrap src/bench_wrap.c)

# Two pitfalls fail deterministically without a sanitizer, so the build runs
# them and checks the line the article quotes. no_wrap and zero_capacity write
# out of bounds on purpose and are run by the sanitizer job of the workflow.
add_executable(pitfall_full_equals_empty pitfalls/full_equals_empty.c)
add_executable(pitfall_mask_non_power_two pitfalls/mask_non_power_two.c)
add_executable(pitfall_no_wrap pitfalls/no_wrap.c)
add_executable(pitfall_zero_capacity pitfalls/zero_capacity.c)

add_executable(test_ring tests/test_ring.c)

enable_testing()
add_test(NAME ring_unit COMMAND test_ring)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_ring
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:ring>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

add_test(NAME pitfall_full_equals_empty COMMAND pitfall_full_equals_empty)
set_tests_properties(pitfall_full_equals_empty PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "capacity 4, after 4 pushes: empty true, pop -> false")

add_test(NAME pitfall_mask_non_power_two COMMAND pitfall_mask_non_power_two)
set_tests_properties(pitfall_mask_non_power_two PROPERTIES
                     PASS_REGULAR_EXPRESSION
                     "pop all -> 30 40 30 40 50 60")

# pthreads and C11 atomics: the SPSC ring, its benchmark and the threaded test
# are Unix only, so the MSVC job builds the ring, the demo, the unit test, the
# deterministic pitfalls and both experiments that do not need pthreads.
if(UNIX)
  find_package(Threads REQUIRED)

  add_executable(spsc_bench src/spsc_bench.c)
  target_link_libraries(spsc_bench PRIVATE Threads::Threads)

  add_executable(test_spsc tests/test_spsc.c)
  target_link_libraries(test_spsc PRIVATE Threads::Threads)

  add_executable(pitfall_spsc_nonatomic pitfalls/spsc_nonatomic.c)
  target_link_libraries(pitfall_spsc_nonatomic PRIVATE Threads::Threads)

  add_test(NAME spsc_unit COMMAND test_spsc)

  if(ENABLE_TSAN)
    # The TSan targets are pinned to -O0: with the plain, non-atomic counters
    # in spsc_nonatomic.c an optimizing build lets the compiler hoist the loads
    # of head and tail out of the spin loops, and the deliberate-race program
    # can then spin forever instead of reaching the ThreadSanitizer report.
    # The workflow compiles the same two programs with the default -O0.
    add_executable(test_spsc_tsan tests/test_spsc.c)
    target_compile_options(test_spsc_tsan PRIVATE -fsanitize=thread -g -O0)
    target_link_options(test_spsc_tsan PRIVATE -fsanitize=thread)
    target_link_libraries(test_spsc_tsan PRIVATE Threads::Threads)
    add_test(NAME spsc_tsan_clean COMMAND test_spsc_tsan)
    set_tests_properties(spsc_tsan_clean PROPERTIES
                         PASS_REGULAR_EXPRESSION
                         "test_spsc: all tests passed"
                         FAIL_REGULAR_EXPRESSION "WARNING: ThreadSanitizer")

    add_executable(pitfall_spsc_nonatomic_tsan pitfalls/spsc_nonatomic.c)
    target_compile_options(pitfall_spsc_nonatomic_tsan PRIVATE
                           -fsanitize=thread -g -O0)
    target_link_options(pitfall_spsc_nonatomic_tsan PRIVATE -fsanitize=thread)
    target_link_libraries(pitfall_spsc_nonatomic_tsan PRIVATE
                          Threads::Threads)
    add_test(NAME pitfall_spsc_nonatomic_tsan
             COMMAND pitfall_spsc_nonatomic_tsan)
    set_tests_properties(pitfall_spsc_nonatomic_tsan PROPERTIES
                         PASS_REGULAR_EXPRESSION
                         "WARNING: ThreadSanitizer: data race")
  endif()
endif()
