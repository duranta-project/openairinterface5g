# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_library(l2_harness STATIC l2_hex.cpp l2_rng.cpp l2_link.cpp)
target_include_directories(l2_harness PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(l2_harness PUBLIC cxx_std_17)
target_link_libraries(l2_harness PUBLIC GTest::gtest)

# heap allocation counter; the wrap options reach every executable linking it
add_library(l2_alloc OBJECT l2_alloc.c)
target_include_directories(l2_alloc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_options(l2_alloc INTERFACE -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free)

function(l2_add_alloc_counting target)
  target_link_libraries(${target} PRIVATE l2_alloc)
endfunction()

function(l2_add_test name target)
  add_test(NAME ${name} COMMAND ${target})
  set_tests_properties(${name} PROPERTIES LABELS l2)
  add_dependencies(tests ${target})
endfunction()

add_executable(test_l2_harness test_l2_harness.cpp)
target_link_libraries(test_l2_harness PRIVATE l2_harness GTest::gtest_main)
target_compile_definitions(test_l2_harness PRIVATE L2_HARNESS_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
l2_add_alloc_counting(test_l2_harness)
l2_add_test(test_l2_harness test_l2_harness)
