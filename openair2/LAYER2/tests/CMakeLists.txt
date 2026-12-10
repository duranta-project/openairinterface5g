# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# first: defines l2_add_test() and l2_add_alloc_counting() for the L2 tests
add_subdirectory(l2_harness)

# PDCP over RLC
add_executable(test_l2_stack
               test_l2_stack.cpp
               ../nr_pdcp/nr_pdcp_entity.c
               ../nr_pdcp/nr_pdcp_sdu.c
               ../nr_pdcp/nr_pdcp_security_nea2.c
               ../nr_pdcp/nr_pdcp_integrity_nia2.c)
target_link_libraries(test_l2_stack PRIVATE l2_harness nr_rlc_core nr_pdcp_snow3g GTest::gtest minimal_lib SECURITY nr_l2_pool)
l2_add_test(test_l2_stack test_l2_stack)

# heap allocations and packet copies per SDU on the PDCP over RLC data path
add_executable(test_l2_budget
               budget/test_l2_budget.cpp
               ../nr_pdcp/nr_pdcp_entity.c
               ../nr_pdcp/nr_pdcp_sdu.c
               ../nr_pdcp/nr_pdcp_security_nea2.c
               ../nr_pdcp/nr_pdcp_integrity_nia2.c)
target_link_libraries(test_l2_budget PRIVATE l2_harness nr_rlc_core nr_pdcp_snow3g GTest::gtest minimal_lib SECURITY nr_l2_pool)
l2_add_alloc_counting(test_l2_budget)
l2_add_test(test_l2_budget test_l2_budget)
