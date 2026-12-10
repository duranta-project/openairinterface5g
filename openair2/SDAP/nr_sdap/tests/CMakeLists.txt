# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# SDAP sources with PDCP and GTP-U stubbed in sdap_test_shim.c
add_executable(test_nr_sdap
               test_nr_sdap.cpp
               sdap_test_shim.c
               ../nr_sdap.c
               ../nr_sdap_entity.c
               ../nr_sdap_qos_rule.c)
target_link_libraries(test_nr_sdap PRIVATE l2_harness nr_l2_pool GTest::gtest utils ds alg ITTI minimal_lib
                      asn1_nr_rrc_hdrs asn1_lte_rrc_hdrs)
l2_add_test(test_nr_sdap test_nr_sdap)
