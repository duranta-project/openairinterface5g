# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# The gNB SSB generators are built in directly: linking PHY_NR would pull in the whole gNB
add_executable(test_nr_neighbor_search
  test_nr_neighbor_search.cpp
  test_nr_neighbor_search_env.c
  ${OPENAIR1_DIR}/PHY/NR_TRANSPORT/nr_pss.c
  ${OPENAIR1_DIR}/PHY/NR_TRANSPORT/nr_sss.c
  ${OPENAIR1_DIR}/PHY/NR_TRANSPORT/nr_pbch.c)
target_link_libraries(test_nr_neighbor_search PRIVATE
  -Wl,--start-group PHY_NR_UE PHY_NR_COMMON nr_phy_common nr_common polar crc_byte ds UTIL CONFIG_LIB -Wl,--end-group
  m GTest::gtest)
add_dependencies(tests test_nr_neighbor_search)
add_test(NAME test_nr_neighbor_search COMMAND test_nr_neighbor_search)
