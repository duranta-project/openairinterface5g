# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(test_conversions test_conversions.c)
add_dependencies(tests test_conversions)
target_link_libraries(test_conversions PRIVATE SIMU m)
target_include_directories(test_conversions PRIVATE ${CMAKE_SOURCE_DIR})
add_test(NAME test_conversions COMMAND ./test_conversions)
