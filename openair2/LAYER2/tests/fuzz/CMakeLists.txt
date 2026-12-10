# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# Each fuzz target is built as <target>_replay, which runs it over its seed
# corpus in ctest with any compiler, and, with clang and ENABLE_L2_FUZZ, as
# the libFuzzer executable <target>.
option(ENABLE_L2_FUZZ "build the L2 libFuzzer targets (clang only)" OFF)
if(ENABLE_L2_FUZZ AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "ENABLE_L2_FUZZ requires clang")
endif()

add_library(l2_fuzz_init OBJECT fuzz_init.cpp)
target_include_directories(l2_fuzz_init PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

set(L2_PDCP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../nr_pdcp)
set(L2_PDCP_SRC
    ${L2_PDCP_DIR}/nr_pdcp_entity.c
    ${L2_PDCP_DIR}/nr_pdcp_sdu.c
    ${L2_PDCP_DIR}/nr_pdcp_security_nea2.c
    ${L2_PDCP_DIR}/nr_pdcp_integrity_nia2.c)

# l2_add_fuzz_target(<target> SOURCES <src>... LIBS <lib>... [DEFINITIONS <def>...])
function(l2_add_fuzz_target name)
  cmake_parse_arguments(F "" "" "SOURCES;LIBS;DEFINITIONS" ${ARGN})
  set(variants ${name}_replay)
  add_executable(${name}_replay replay_main.cpp ${F_SOURCES})
  if(ENABLE_L2_FUZZ)
    add_executable(${name} ${F_SOURCES})
    target_compile_options(${name} PRIVATE -fsanitize=fuzzer)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    list(APPEND variants ${name})
  endif()
  foreach(t ${variants})
    target_link_libraries(${t} PRIVATE l2_fuzz_init ${F_LIBS} minimal_lib)
    target_compile_definitions(${t} PRIVATE ${F_DEFINITIONS})
    add_dependencies(tests ${t})
  endforeach()
  add_test(NAME ${name}_replay COMMAND ${name}_replay ${CMAKE_CURRENT_SOURCE_DIR}/corpus/${name})
  set_tests_properties(${name}_replay PROPERTIES LABELS l2)
  # inputs that crashed the target once
  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/crashes/${name})
    add_test(NAME ${name}_crashes COMMAND ${name}_replay ${CMAKE_CURRENT_SOURCE_DIR}/crashes/${name})
    set_tests_properties(${name}_crashes PROPERTIES LABELS l2)
  endif()
endfunction()

l2_add_fuzz_target(fuzz_l2_mac_dl SOURCES fuzz_l2_mac_dl.cpp LIBS l2_ue_mac_dl)
l2_add_fuzz_target(fuzz_l2_rlc_am SOURCES fuzz_l2_rlc.cpp LIBS nr_rlc_core DEFINITIONS FUZZ_RLC_AM)
l2_add_fuzz_target(fuzz_l2_rlc_um SOURCES fuzz_l2_rlc.cpp LIBS nr_rlc_core)
l2_add_fuzz_target(fuzz_l2_pdcp SOURCES fuzz_l2_pdcp.cpp ${L2_PDCP_SRC} LIBS nr_pdcp_snow3g SECURITY nr_l2_pool)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME l2_fuzz_corpus_up_to_date COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/make_corpus.py --check)
  set_tests_properties(l2_fuzz_corpus_up_to_date PROPERTIES LABELS l2)
endif()
