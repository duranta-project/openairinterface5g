# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# first: defines l2_add_test() and l2_add_alloc_counting() for the L2 tests
if(ENABLE_TESTS)
  add_subdirectory(tests/l2_harness)
  add_subdirectory(tests/vectors)
endif()
add_subdirectory(nr_l2_pool)
add_subdirectory(nr_rlc)
add_subdirectory(nr_pdcp)
add_subdirectory(NR_MAC_COMMON)
add_subdirectory(nr_up)
add_subdirectory(NR_MAC_UE)
add_subdirectory(NR_MAC_gNB)
if(ENABLE_TESTS)
  # helpers and tests that link the L2 libraries
  add_subdirectory(tests/ue_mac_dl)
  add_subdirectory(tests/golden)
  add_subdirectory(tests/fuzz)
endif()
