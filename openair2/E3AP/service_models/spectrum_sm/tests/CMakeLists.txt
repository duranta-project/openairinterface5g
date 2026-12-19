# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(test_spectrum_validity test_spectrum_validity.c)
add_dependencies(tests test_spectrum_validity)
target_link_libraries(test_spectrum_validity PRIVATE spectrum_sm LOG ${T_LIB} CONFIG_LIB pthread)
add_test(NAME test_spectrum_validity COMMAND ./test_spectrum_validity)

# The guard must match the one on the spectrum_sm target.
if(SPECTRUM_SM_HAVE_PROTOBUF)
  target_compile_definitions(test_spectrum_validity PRIVATE E3_SM_HAVE_PROTOBUF)
  target_link_libraries(test_spectrum_validity PRIVATE spectrum_sm_pb)
endif()
