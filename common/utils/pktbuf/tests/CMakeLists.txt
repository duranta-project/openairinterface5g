# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# the tests always count copies
add_library(pktbuf_counted OBJECT ../pktbuf.c)
target_include_directories(pktbuf_counted PUBLIC ..)
target_compile_definitions(pktbuf_counted PRIVATE PKTBUF_COPY_COUNT)

add_executable(test_pktbuf test_pktbuf.cpp alloc_count.c)
target_link_libraries(test_pktbuf PRIVATE pktbuf_counted ds GTest::gtest pthread
                      -Wl,--wrap=malloc,--wrap=calloc,--wrap=free)
add_dependencies(tests test_pktbuf)
add_test(NAME test_pktbuf COMMAND test_pktbuf)

add_executable(benchmark_pktbuf benchmark_pktbuf.cpp)
target_link_libraries(benchmark_pktbuf PRIVATE pktbuf ds benchmark::benchmark pthread)
