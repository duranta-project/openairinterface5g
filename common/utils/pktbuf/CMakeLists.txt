# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_boolean_option(PKTBUF_COPY_COUNT OFF "Count payload copies made through pktbuf helpers" OFF)

add_library(pktbuf STATIC pktbuf.c)
target_include_directories(pktbuf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(PKTBUF_COPY_COUNT)
  target_compile_definitions(pktbuf PRIVATE PKTBUF_COPY_COUNT)
endif()

if(ENABLE_TESTS)
  add_subdirectory(tests)
endif()
