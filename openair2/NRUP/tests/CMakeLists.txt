# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(nrup_lib_test nrup_lib_test.c)
add_dependencies(tests nrup_lib_test)
add_test(NAME nrup_lib_test COMMAND nrup_lib_test)
target_link_libraries(nrup_lib_test PRIVATE nrup_lib ds LOG SIMU CONFIG_LIB m)
target_include_directories(nrup_lib_test PRIVATE
                           ${CMAKE_SOURCE_DIR}
                           ${CMAKE_SOURCE_DIR}/openair2/NRUP
)

add_executable(nrup_test nrup_test.cpp)
target_link_libraries(nrup_test PRIVATE nr_up_cu f1ap GTPV1U GTest::gtest minimal_lib)
target_link_libraries(nrup_test PRIVATE ITTI asn1_lte_rrc_hdrs asn1_nr_rrc_hdrs)
add_dependencies(tests nrup_test)
add_test(NAME nrup_test COMMAND ./nrup_test)

add_executable(nr_up_du_ddds_test nr_up_du_ddds_test.cpp ../nr_up_du_ddds.c)
target_link_libraries(nr_up_du_ddds_test PRIVATE ds GTest::gtest minimal_lib)
add_dependencies(tests nr_up_du_ddds_test)
add_test(NAME nr_up_du_ddds_test COMMAND ./nr_up_du_ddds_test)
