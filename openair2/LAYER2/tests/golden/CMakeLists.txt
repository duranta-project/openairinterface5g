# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_library(l2_golden STATIC golden_vectors.cpp)
target_include_directories(l2_golden PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(l2_golden PRIVATE L2_VECTORS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../vectors")
target_link_libraries(l2_golden PUBLIC l2_harness)

set(L2_PDCP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../nr_pdcp)
add_executable(test_l2_pdu_golden
               test_l2_pdu_golden.cpp
               sdap_headers.c
               ${L2_PDCP_DIR}/nr_pdcp_entity.c
               ${L2_PDCP_DIR}/nr_pdcp_sdu.c
               ${L2_PDCP_DIR}/nr_pdcp_security_nea2.c
               ${L2_PDCP_DIR}/nr_pdcp_integrity_nia2.c)
target_link_libraries(test_l2_pdu_golden PRIVATE l2_golden l2_ue_mac_dl nr_rlc_core nr_pdcp_snow3g SECURITY
                      asn1_nr_rrc_hdrs minimal_lib GTest::gtest)
l2_add_test(test_l2_pdu_golden test_l2_pdu_golden)
