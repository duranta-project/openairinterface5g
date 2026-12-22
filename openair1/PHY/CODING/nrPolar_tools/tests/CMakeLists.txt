# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(test_nr_polar_uci test_nr_polar_uci.cpp)
target_link_libraries(test_nr_polar_uci PRIVATE GTest::gtest GTest::gtest_main polar crc_byte minimal_lib)
add_dependencies(tests test_nr_polar_uci)
add_test(NAME test_nr_polar_uci COMMAND ./test_nr_polar_uci)
