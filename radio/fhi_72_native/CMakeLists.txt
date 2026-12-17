# SPDX-License-Identifier: LicenseRef-CSSL-1.0

if(NOT OAI_RU_FRONTHAUL)
  message(FATAL_ERROR "OAI_FHI72_NATIVE requires OAI_RU_FRONTHAUL to be ON (it links against fronthaul/du)")
endif()

pkg_check_modules(dpdk REQUIRED IMPORTED_TARGET libdpdk)

# du_fhi_core has no L2 dependency (TDD classification, hyper frame tracking, UL look-ahead), so
# unit tests link it alone. du_fhi_prach/du_fhi_isolate call PRACH occasion helpers of L2; those,
# logging, configuration and T are resolved at dlopen time against the host gNB executable, as for
# radio/fhi_72's oran_fhlib_5g, so the fronthaul libraries link log_headers, not UTIL.
add_library(du_fhi_core STATIC du_fhi_core.c)
target_include_directories(du_fhi_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(du_fhi_core PUBLIC du_fh du_packet_processor xran_pkt fh_compression PkgConfig::dpdk)

add_library(du_fhlib_native MODULE
            du_fhi_config.c
            du_fhi_prach.c
            du_fhi_isolate.c
)
set_target_properties(du_fhlib_native PROPERTIES COMPILE_FLAGS "-fvisibility=hidden")
target_link_libraries(du_fhlib_native PRIVATE du_fhi_core log_headers)
set_target_properties(du_fhlib_native PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

if (ENABLE_TESTS)
  add_subdirectory(tests)
endif()
