# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_library(nr_common nr_common.c ${OPENAIR1_DIR}/PHY/nr_phy_common/src/nr_prach_common.c)
target_include_directories(nr_common PUBLIC .)
target_link_libraries(nr_common PUBLIC UTIL PRIVATE m)
if (ENABLE_TESTS)
  add_subdirectory(tests)
endif()
