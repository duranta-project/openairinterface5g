# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# UE MAC (MAC_UE_NR) receiving DL-SCH transport blocks, upper layers stubbed;
# executables also link minimal_lib
add_library(l2_ue_mac_dl OBJECT ue_mac_dl.cpp ../../NR_MAC_UE/tests/nr_ue_test_params.c)
target_include_directories(l2_ue_mac_dl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(l2_ue_mac_dl PUBLIC MAC_UE_NR nr_ue_ra_procedures nr_ue_power_procedures)
