# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(test_nr_csi_im test_nr_csi_im.c)
target_link_libraries(test_nr_csi_im PRIVATE
  -Wl,--start-group PHY_NR_UE PHY_NR_COMMON -Wl,--end-group
  ds minimal_lib m)
add_dependencies(tests test_nr_csi_im)
add_test(NAME test_nr_csi_im COMMAND test_nr_csi_im)

add_executable(test_nr_pucch3_tx test_nr_pucch3_tx.c)
target_link_libraries(test_nr_pucch3_tx PRIVATE
  -Wl,--start-group PHY_NR_UE PHY_NR_COMMON crc_byte -Wl,--end-group
  ds minimal_lib m)
add_dependencies(tests test_nr_pucch3_tx)
add_test(NAME test_nr_pucch3_tx COMMAND test_nr_pucch3_tx ${CMAKE_CURRENT_SOURCE_DIR}/pucch3_tx_vectors.txt)

add_executable(test_nr_pucch4_tx test_nr_pucch4_tx.c)
target_link_libraries(test_nr_pucch4_tx PRIVATE
  -Wl,--start-group PHY_NR_UE PHY_NR_COMMON crc_byte -Wl,--end-group
  ds minimal_lib m)
add_dependencies(tests test_nr_pucch4_tx)
add_test(NAME test_nr_pucch4_tx COMMAND test_nr_pucch4_tx)
