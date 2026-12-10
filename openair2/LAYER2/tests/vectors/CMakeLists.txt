# SPDX-License-Identifier: LicenseRef-CSSL-1.0

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME l2_vectors_up_to_date
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gen_vectors.py --check)
  set_tests_properties(l2_vectors_up_to_date PROPERTIES LABELS l2)
endif()
