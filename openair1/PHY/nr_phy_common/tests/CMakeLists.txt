# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(test_nr_layer_demapping test_layer_demapping.cpp)
target_link_libraries(test_nr_layer_demapping PRIVATE nr_phy_common GTest::gtest minimal_lib)
add_dependencies(tests test_nr_layer_demapping)
add_test(NAME test_nr_layer_demapping COMMAND ./test_nr_layer_demapping)

add_executable(test_llr test_llr.cpp)
target_link_libraries(test_llr PRIVATE PHY_NR SIMU GTest::gtest)
add_dependencies(tests test_llr)
add_test(NAME test_llr
  COMMAND ./test_llr)

add_executable(test_llr_no_avx_256 test_llr.cpp)
target_link_libraries(test_llr_no_avx_256 PRIVATE PHY_NR_NO_AVX_256 SIMU GTest::gtest)
add_dependencies(tests test_llr_no_avx_256)
add_test(NAME test_llr_no_avx_256
  COMMAND ./test_llr_no_avx_256)

add_executable(test_nr_est_delay test_nr_est_delay.c ../../TOOLS/dfts_load.c)
target_link_libraries(test_nr_est_delay PRIVATE PHY_NR SIMU minimal_lib shlib_loader)
add_dependencies(tests test_nr_est_delay)
add_dependencies(test_nr_est_delay dfts)
add_test(NAME test_nr_est_delay COMMAND ./test_nr_est_delay)
set_tests_properties(test_nr_est_delay PROPERTIES ENVIRONMENT "LD_LIBRARY_PATH=${CMAKE_BINARY_DIR}")

# 2-layer L-best MIMO LLR kernels: width equivalence (w128==w256==w512) + float-model fidelity
add_executable(test_llr_2layer test_llr_2layer.cpp)
target_link_libraries(test_llr_2layer PRIVATE PHY_NR nr_phy_common GTest::gtest minimal_lib)
add_dependencies(tests test_llr_2layer)
add_test(NAME test_llr_2layer
  COMMAND ./test_llr_2layer)

# 3/4-layer deflation in front of the 2-layer kernels
add_executable(test_mimo_deflation test_mimo_deflation.cpp)
target_link_libraries(test_mimo_deflation PRIVATE PHY_NR nr_phy_common GTest::gtest minimal_lib)
add_dependencies(tests test_mimo_deflation)
add_test(NAME test_mimo_deflation COMMAND ./test_mimo_deflation)

add_executable(bench_rx2l bench_rx2l.cpp)
target_link_libraries(bench_rx2l PRIVATE PHY_NR nr_phy_common minimal_lib)
add_dependencies(tests bench_rx2l)
foreach(rx mmse lbest ml)
  add_test(NAME benchmark_rx2l_${rx} COMMAND ./bench_rx2l ${rx})
endforeach()

add_executable(test_csi_pmi test_csi_pmi.cpp)
target_link_libraries(test_csi_pmi PRIVATE nr_csi_pmi GTest::gtest GTest::gtest_main)
add_dependencies(tests test_csi_pmi)
add_test(NAME test_csi_pmi COMMAND ./test_csi_pmi)

# OpenCL inner-RX module against the CPU receivers: 2 layers against the FP16 receiver without contraction (bit-exact on
# GPUs running the exact FP16 operations, same decisions on those running mad), single layer bit-exact against the
# production nr_inner_rx; skipped without an OpenCL GPU
if (ENABLE_PHY_OPENCL AND NR_LBEST_F16_FLAGS)
  add_library(nr_lbest_f16_exact OBJECT ../src/nr_lbest_f16.c)
  target_compile_options(nr_lbest_f16_exact PRIVATE ${NR_LBEST_F16_FLAGS} -ffp-contract=off)
  target_link_libraries(nr_lbest_f16_exact PRIVATE UTIL PHY_COMMON)
  target_include_directories(nr_lbest_f16_exact PRIVATE ../inc/)
  add_executable(test_irx_cl test_irx_cl.c $<TARGET_OBJECTS:inner_rx_cl_obj> $<TARGET_OBJECTS:nr_lbest_f16_exact>)
  target_include_directories(test_irx_cl PRIVATE ../inc/)
  target_link_libraries(test_irx_cl PRIVATE OpenCL::OpenCL PHY_NR nr_phy_common minimal_lib m pthread)
  add_dependencies(tests test_irx_cl)
  add_test(NAME test_irx_cl COMMAND ./test_irx_cl)
  set_tests_properties(test_irx_cl PROPERTIES SKIP_RETURN_CODE 77 LABELS "opencl")
endif()

# AIE inner-RX module against the production CPU receivers (1 layer and 2-layer QPSK bit-exact, 2-layer 16QAM by sign
# agreement); skipped without a usable NPU
if (ENABLE_PHY_AIE)
  add_executable(test_irx_aie test_irx_aie.c $<TARGET_OBJECTS:inner_rx_aie_obj>)
  target_include_directories(test_irx_aie PRIVATE ../inc/)
  target_link_libraries(test_irx_aie PRIVATE ${XRT_COREUTIL_LIB} PHY_NR nr_phy_common minimal_lib m pthread dl stdc++)
  add_dependencies(test_irx_aie inner_rx_aie_npu)
  add_dependencies(tests test_irx_aie)
  add_test(NAME test_irx_aie COMMAND ./test_irx_aie)
  set_tests_properties(test_irx_aie PROPERTIES SKIP_RETURN_CODE 77 LABELS "aie" ENVIRONMENT NR_IRX_AIE_DIR=${CMAKE_BINARY_DIR}/nr_irx_aie)
endif()

# GPU detectors: bit-exact against the CPU fp32 kernels (skipped without a device), and slot-level timing
if (ENABLE_PHY_GPU)
  # the CPU fp32 kernels without FMA contraction (symbols *_w128_exact): the GPU kernels must match them bit for bit
  add_library(nr_lbest_simd_exact OBJECT ../src/nr_lbest_simd.c)
  target_compile_definitions(nr_lbest_simd_exact PRIVATE NRLB_W=128 NRLB_TAG=_exact)
  target_compile_options(nr_lbest_simd_exact PRIVATE -ffp-contract=off)
  target_link_libraries(nr_lbest_simd_exact PRIVATE UTIL PHY_COMMON)
  target_include_directories(nr_lbest_simd_exact PRIVATE ../inc/)
  add_executable(test_detector_gpu test_detector_gpu.cpp test_inner_rx_gpu.cpp $<TARGET_OBJECTS:nr_lbest_simd_exact>)
  target_link_libraries(test_detector_gpu PRIVATE nr_phy_gpu PHY_NR nr_phy_common GTest::gtest minimal_lib)
  add_dependencies(tests test_detector_gpu)
  add_test(NAME test_detector_gpu COMMAND ./test_detector_gpu)

  add_executable(bench_detector_gpu bench_detector_gpu.cpp)
  target_link_libraries(bench_detector_gpu PRIVATE nr_phy_gpu minimal_lib)

  add_executable(bench_inner_rx_gpu bench_inner_rx_gpu.cpp)
  target_link_libraries(bench_inner_rx_gpu PRIVATE nr_phy_gpu PHY_NR nr_phy_common minimal_lib)
endif()
