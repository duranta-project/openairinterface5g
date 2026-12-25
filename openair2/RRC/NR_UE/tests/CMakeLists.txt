# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(test_nr_ue_csi_config test_nr_ue_csi_config.c ../verify_RRC.c)
target_link_libraries(test_nr_ue_csi_config PRIVATE asn1_nr_rrc_hdrs minimal_lib)
add_dependencies(tests test_nr_ue_csi_config)
add_test(NAME test_nr_ue_csi_config COMMAND test_nr_ue_csi_config)
