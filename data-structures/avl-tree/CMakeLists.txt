cmake_minimum_required(VERSION 3.16)
project(avl_tree C)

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

# The article's AVL tree and the demo it prints.
add_executable(avl_tree src/avl_tree.c)

# The measured height experiment: sorted BST, random BST and AVL heights, the
# 1.44 log2(n + 2) bound and the rotation counts.
add_executable(height_experiment src/height_experiment.c)

# The wrong rotation case: a single rotation applied to an LR case leaves the
# tree unbalanced.
add_executable(pitfall_wrong_rotation_case pitfalls/wrong_rotation_case.c)

# The reversed balance sign: rotating a left-heavy node the opposite way grows
# the tree.
add_executable(pitfall_balance_sign_reversed pitfalls/balance_sign_reversed.c)

# Includes src/avl_tree.c with main() renamed, so it tests the shipped code.
add_executable(test_avl_tree tests/test_avl_tree.c)

if(NOT MSVC)
  target_link_libraries(height_experiment PRIVATE m)
  target_link_libraries(test_avl_tree PRIVATE m)
endif()

enable_testing()
add_test(NAME avl_tree_unit COMMAND test_avl_tree)

# The article's printed demo output, checked byte for byte.
add_test(NAME output_avl_tree
         COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:avl_tree>
                 -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/tests/expected/ordered.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_output.cmake)

# The height experiment runs every build; the program itself also fails when an
# AVL height exceeds the bound. The chain row is checked here.
add_test(NAME height_experiment COMMAND height_experiment)
set_tests_properties(height_experiment PROPERTIES
                     PASS_REGULAR_EXPRESSION "100000   99999")

# Both pitfalls print a deterministic failure line, so the build runs them.
add_test(NAME pitfall_wrong_rotation_case COMMAND pitfall_wrong_rotation_case)
set_tests_properties(pitfall_wrong_rotation_case PROPERTIES
                     PASS_REGULAR_EXPRESSION "largest balance factor magnitude 2")

add_test(NAME pitfall_balance_sign_reversed
         COMMAND pitfall_balance_sign_reversed)
set_tests_properties(pitfall_balance_sign_reversed PROPERTIES
                     PASS_REGULAR_EXPRESSION "largest balance factor magnitude 4")
