# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# the tests always count copies
add_library(pktbuf_counted OBJECT ../pktbuf.c)
target_include_directories(pktbuf_counted PUBLIC ..)
target_compile_definitions(pktbuf_counted PRIVATE PKTBUF_COPY_COUNT)

add_executable(test_pktbuf test_pktbuf.cpp)
# l2_alloc comes from openair2/LAYER2/tests/l2_harness, configured after this directory
target_link_libraries(test_pktbuf PRIVATE pktbuf_counted ds GTest::gtest pthread l2_alloc)
add_dependencies(tests test_pktbuf)
add_test(NAME test_pktbuf COMMAND test_pktbuf)
set_tests_properties(test_pktbuf PROPERTIES LABELS l2)

add_executable(benchmark_pktbuf benchmark_pktbuf.cpp)
target_link_libraries(benchmark_pktbuf PRIVATE pktbuf ds benchmark::benchmark pthread)
