# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# first: defines l2_add_test() and l2_add_alloc_counting() for the L2 tests
if(ENABLE_TESTS)
  add_subdirectory(tests)
  add_subdirectory(tests/vectors)
endif()

# ThreadSanitizer cannot share a build with AddressSanitizer: the threaded L2
# tests are built in a second tree configured with SANITIZE_THREAD, and run
# from here.
set(L2_TSAN_BUILD_DIR "" CACHE PATH "build tree configured with SANITIZE_THREAD holding the L2 thread tests")
if(ENABLE_TESTS AND L2_TSAN_BUILD_DIR)
  foreach(t common/utils/pktbuf/tests/test_pktbuf openair2/LAYER2/nr_pdcp/tests/test_nr_pdcp_ue_manager openair2/LAYER2/nr_rlc/tests/test_nr_rlc_ue_manager)
    get_filename_component(name ${t} NAME)
    add_test(NAME ${name}_tsan COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tsan.sh ${L2_TSAN_BUILD_DIR}/${t} --gtest_filter=-*overrun*)
    set_tests_properties(${name}_tsan PROPERTIES LABELS "l2;tsan" ENVIRONMENT TSAN_OPTIONS=halt_on_error=1 SKIP_RETURN_CODE 77)
  endforeach()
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
