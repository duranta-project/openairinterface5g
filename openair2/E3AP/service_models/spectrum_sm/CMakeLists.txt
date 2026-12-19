# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# Spectrum Service Model CMakeLists.txt

cmake_minimum_required(VERSION 3.10)

add_subdirectory(MESSAGES)

# Spectrum SM source files
set(SPECTRUM_SM_SOURCES
    spectrum_sm.c
    spectrum_enc.c
    spectrum_dec.c
    spectrum_sensing_ring.c
    spectrum_validity.c
    ran_func_spectrum_stub.c
)

# Create spectrum SM library
add_library(spectrum_sm STATIC ${SPECTRUM_SM_SOURCES})

# Include directories
target_include_directories(spectrum_sm PUBLIC ${CLIBE3_INCLUDE_DIRS})

target_compile_definitions(spectrum_sm PRIVATE ${CLIBE3_COMPILE_DEFS})

target_link_directories(spectrum_sm PRIVATE ${CLIBE3_LIBRARY_DIRS})
target_link_libraries(spectrum_sm spectrum_sm_asn1 json-c pthread LOG)

if(SPECTRUM_SM_HAVE_PROTOBUF)
  target_link_libraries(spectrum_sm spectrum_sm_pb)
  target_include_directories(spectrum_sm PUBLIC ${PROTOBUFC_INCLUDE_DIRS})
  target_compile_definitions(spectrum_sm PRIVATE E3_SM_HAVE_PROTOBUF)
endif()

# Both encodings are compiled in; the active one is selected at runtime from
# the config file (E3Configuration.encoding).

if(ENABLE_TESTS)
  add_subdirectory(tests)
endif()

# Export spectrum SM library
set(SPECTRUM_SM_LIBRARY spectrum_sm PARENT_SCOPE)
