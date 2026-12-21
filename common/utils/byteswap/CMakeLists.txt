# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# Separate from utils, which pulls in LOG, CONFIG and T: plugins link this
# and resolve those from their host.
add_library(byteswap16 STATIC byteswap16.c)
target_include_directories(byteswap16 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
if (CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|arm)")
  target_sources(byteswap16 PRIVATE byteswap16_neon.c)
elseif (AVX512)
  target_sources(byteswap16 PRIVATE byteswap16_avx512.c)
elseif (AVX2)
  target_sources(byteswap16 PRIVATE byteswap16_avx2.c)
else()
  target_sources(byteswap16 PRIVATE byteswap16_generic.c)
endif()
target_link_libraries(utils PUBLIC byteswap16)

if (ENABLE_TESTS)
  add_subdirectory(tests)
endif()
