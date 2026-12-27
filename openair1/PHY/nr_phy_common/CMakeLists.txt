# SPDX-License-Identifier: LicenseRef-CSSL-1.0

set(NR_PHY_COMMON_SRC src/nr_phy_common.c
                      src/nr_channel_compensation.c
                      src/nr_compute_llr.c
                      src/nr_layer_demapping.c)

# 2-layer L-best SIMD kernels and the 3/4-layer deflation in front of them: one source each, compiled once per vector
# width into its own object (NRLB_W = 128/256/512); nr_compute_llr.c dispatches to the native width.
foreach(w 128 256 512)
  add_library(nr_lbest_simd_w${w} OBJECT src/nr_lbest_simd.c src/nr_mimo_deflation.c)
  target_compile_definitions(nr_lbest_simd_w${w} PRIVATE NRLB_W=${w})
  target_link_libraries(nr_lbest_simd_w${w} PRIVATE UTIL PHY_COMMON)
  target_include_directories(nr_lbest_simd_w${w} PRIVATE inc/)
  set_target_properties(nr_lbest_simd_w${w} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  list(APPEND NR_PHY_COMMON_SRC $<TARGET_OBJECTS:nr_lbest_simd_w${w}>)
endforeach()

# FP16 2-layer receivers (nr_lbest_f16.c): ARMv8.2 FP16 vector arithmetic, AVX512-FP16 or RISC-V V + Zvfh, selected at run time on CPUs
# that have it (nr_lbest_f16_enabled); NR_LBEST_F16 marks the builds that contain them
include(CheckCCompilerFlag)
set(NR_LBEST_F16_FLAGS "")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
  set(NR_LBEST_F16_FLAGS -march=armv8.2-a+fp16)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
  check_c_compiler_flag(-mavx512fp16 HAVE_MAVX512FP16)
  if(HAVE_MAVX512FP16)
    set(NR_LBEST_F16_FLAGS -mavx512fp16 -mavx512f -mavx512bw -mavx512vl -mavx512dq -mavx512cd -mfma -mavx2)
  endif()
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "riscv" AND OAI_RISCV_MARCH MATCHES "^rv64[a-z]*v")
  # VLEN >= 256 (checked at run time): GCC keeps the 16-lane FP16 vectors in single registers instead of splitting
  # and scalarizing compares and shuffles. Finite math without signed zeros lets it emit vfmax / vfmin for the lane-loop
  # max / min (the grid sentinel is finite on this layer)
  check_c_compiler_flag(-march=${OAI_RISCV_MARCH}_zvl256b_zfh_zvfh HAVE_MARCH_ZVFH)
  if(HAVE_MARCH_ZVFH)
    set(NR_LBEST_F16_FLAGS -march=${OAI_RISCV_MARCH}_zvl256b_zfh_zvfh -ffinite-math-only -fno-signed-zeros)
  endif()
endif()
if(NR_LBEST_F16_FLAGS)
  add_library(nr_lbest_f16 OBJECT src/nr_lbest_f16.c)
  target_compile_options(nr_lbest_f16 PRIVATE ${NR_LBEST_F16_FLAGS})
  target_link_libraries(nr_lbest_f16 PRIVATE UTIL PHY_COMMON)
  target_include_directories(nr_lbest_f16 PRIVATE inc/)
  set_target_properties(nr_lbest_f16 PROPERTIES POSITION_INDEPENDENT_CODE ON)
  list(APPEND NR_PHY_COMMON_SRC $<TARGET_OBJECTS:nr_lbest_f16>)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "riscv") # fp32 deflation, for the same cores
    target_sources(nr_lbest_f16 PRIVATE src/nr_mimo_deflation_rvv.c)
    check_c_compiler_flag("-march=${OAI_RISCV_MARCH}_zvl256b -mrvv-vector-bits=zvl" HAVE_RVV_VECTOR_BITS)
    if(HAVE_RVV_VECTOR_BITS)
      # without the vector length GCC passes vectors to the intrinsics through memory; scheduling before register
      # allocation adds half as many spills again
      set_source_files_properties(src/nr_mimo_deflation_rvv.c PROPERTIES
                                  COMPILE_OPTIONS "-mrvv-vector-bits=zvl;-fno-schedule-insns")
    endif()
  endif()
  # RISC-V: a 64-lane build for VLEN >= 1024 cores (the K3 A100), which the 16-lane entry points forward to at run time
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "riscv")
    check_c_compiler_flag(-march=${OAI_RISCV_MARCH}_zvl1024b_zfh_zvfh HAVE_MARCH_ZVL1024)
    if(HAVE_MARCH_ZVL1024)
      add_library(nr_lbest_f16_v1024 OBJECT src/nr_lbest_f16.c src/nr_mimo_deflation_rvv.c)
      target_compile_options(nr_lbest_f16_v1024 PRIVATE -march=${OAI_RISCV_MARCH}_zvl1024b_zfh_zvfh -ffinite-math-only -fno-signed-zeros)
      target_compile_definitions(nr_lbest_f16_v1024 PRIVATE NRH_N_GENERIC=64 NRH_SUFFIX=_v1024)
      target_link_libraries(nr_lbest_f16_v1024 PRIVATE UTIL PHY_COMMON)
      target_include_directories(nr_lbest_f16_v1024 PRIVATE inc/)
      set_target_properties(nr_lbest_f16_v1024 PROPERTIES POSITION_INDEPENDENT_CODE ON)
      target_compile_definitions(nr_lbest_f16 PRIVATE NRH_FWD)
      list(APPEND NR_PHY_COMMON_SRC $<TARGET_OBJECTS:nr_lbest_f16_v1024>)
    endif()
  endif()
endif()

add_library(nr_phy_common ${NR_PHY_COMMON_SRC})
target_link_libraries(nr_phy_common PRIVATE UTIL PHY_COMMON m)
target_include_directories(nr_phy_common PUBLIC inc/)
if(NR_LBEST_F16_FLAGS)
  target_compile_definitions(nr_phy_common PUBLIC NR_LBEST_F16)
endif()

# same as nr_phy_common but limited to 128-bit SIMD, to test the non-AVX2 paths on x86
add_library(nr_phy_common_no_avx_256 ${NR_PHY_COMMON_SRC})
target_link_libraries(nr_phy_common_no_avx_256 PRIVATE UTIL PHY_COMMON m)
target_include_directories(nr_phy_common_no_avx_256 PUBLIC inc/)
if(NR_LBEST_F16_FLAGS)
  target_compile_definitions(nr_phy_common_no_avx_256 PUBLIC NR_LBEST_F16)
endif()
target_compile_definitions(nr_phy_common_no_avx_256 PRIVATE USE_128BIT)

add_library(nr_csi_pmi src/nr_csi_pmi.c)
target_include_directories(nr_csi_pmi PUBLIC inc/)
target_link_libraries(nr_csi_pmi PRIVATE m)

# CUDA/HIP 2-layer detectors, bit-exact with the fp32 CPU kernels (backend: LDPC_GPU_BACKEND, top-level CMakeLists.txt).
# Contraction off and IEEE division keep the GPU arithmetic identical to the SIMD one.
add_boolean_option(ENABLE_PHY_GPU OFF "Build the CUDA/HIP NR inner-RX detector kernels" OFF)
if (ENABLE_PHY_GPU)
  add_library(nr_phy_gpu STATIC gpu/nr_detector_gpu.cu gpu/nr_inner_rx_gpu.cu)
  target_include_directories(nr_phy_gpu PUBLIC inc/ ${OPENAIR_DIR}/common)
  set_target_properties(nr_phy_gpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if (LDPC_GPU_BACKEND STREQUAL "HIP")
    enable_language(HIP)
    set_source_files_properties(gpu/nr_detector_gpu.cu gpu/nr_inner_rx_gpu.cu PROPERTIES LANGUAGE HIP)
    set(NR_PHY_GPU_HIP_ARCHS "gfx90a;gfx1151" CACHE STRING "HIP architectures of the NR inner-RX GPU kernels")
    set_target_properties(nr_phy_gpu PROPERTIES HIP_ARCHITECTURES "${NR_PHY_GPU_HIP_ARCHS}")
    target_compile_options(nr_phy_gpu PRIVATE $<$<COMPILE_LANGUAGE:HIP>:-ffp-contract=off>)
    target_link_libraries(nr_phy_gpu PRIVATE hip::device PUBLIC hip::host)
  else()
    enable_language(CUDA)
    find_package(CUDAToolkit REQUIRED)
    # GH200 = 90, GB10 (DGX Spark) = 121
    if (CMAKE_VERSION VERSION_LESS 3.24) # no "native" before
      set(NR_PHY_GPU_CUDA_ARCHS "90" CACHE STRING "CUDA architectures of the NR inner-RX GPU kernels")
    else()
      set(NR_PHY_GPU_CUDA_ARCHS "native" CACHE STRING "CUDA architectures of the NR inner-RX GPU kernels")
    endif()
    set_target_properties(nr_phy_gpu PROPERTIES CUDA_ARCHITECTURES "${NR_PHY_GPU_CUDA_ARCHS}")
    target_compile_options(nr_phy_gpu PRIVATE $<$<COMPILE_LANGUAGE:CUDA>:--fmad=false>)
    target_link_libraries(nr_phy_gpu PUBLIC CUDA::cudart)
  endif()

  # inner-RX offload module (nr_inner_rx_offload.h): --loader.inner_rx.shlibversion _gpu
  add_library(inner_rx_gpu MODULE gpu/nr_irx_gpu.c)
  target_link_libraries(inner_rx_gpu PRIVATE nr_phy_gpu)
  set_target_properties(inner_rx_gpu PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  foreach(t nr-softmodem nr_ulsim)
    if (TARGET ${t})
      add_dependencies(${t} inner_rx_gpu)
    endif()
  endforeach()
endif()

# CPU inner-RX offload module (nr_inner_rx_offload.h, --loader.inner_rx.shlibversion _tcm): the CPU receivers on pinned
# workers that each own a fixed RE range, their working set in core-local memory (K3 A100 TCM, core_mem.h). The
# receivers and core_mem come from the executable.
add_boolean_option(ENABLE_PHY_IRX_TCM OFF "Build the core-local-memory CPU NR inner-RX offload module" OFF)
if (ENABLE_PHY_IRX_TCM)
  add_library(inner_rx_tcm MODULE cpu/nr_irx_tcm.c)
  target_include_directories(inner_rx_tcm PRIVATE inc/ ${OPENAIR_DIR}/common)
  target_link_libraries(inner_rx_tcm PRIVATE pthread)
  set_target_properties(inner_rx_tcm PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  foreach(t nr-softmodem nr_ulsim)
    if (TARGET ${t})
      add_dependencies(${t} inner_rx_tcm)
    endif()
  endforeach()
endif()

# OpenCL inner-RX offload module (nr_inner_rx_offload.h, --loader.inner_rx.shlibversion _cl): the FP16 2-layer
# receiver of nr_lbest_f16.c and the integer ones (single layer, 2-layer QPSK / 16QAM) on integrated GPUs (Mali, Adreno), the program sources
# embedded
add_boolean_option(ENABLE_PHY_OPENCL OFF "Build the OpenCL NR inner-RX offload module" OFF)
if (ENABLE_PHY_OPENCL)
  find_package(OpenCL REQUIRED)
  set(NR_IRX_CL_SRC ${CMAKE_CURRENT_SOURCE_DIR}/gpu/opencl/nr_lbest_f16_layer.cl
                    ${CMAKE_CURRENT_SOURCE_DIR}/src/nr_lbest_f16_core.h
                    ${CMAKE_CURRENT_SOURCE_DIR}/gpu/opencl/nr_lbest_f16_kernels.cl
                    ${CMAKE_CURRENT_SOURCE_DIR}/src/nr_mimo_deflation_core.h
                    ${CMAKE_CURRENT_SOURCE_DIR}/gpu/opencl/nr_deflation.cl)
  string(REPLACE ";" "|" NR_IRX_CL_SRC_ARG "${NR_IRX_CL_SRC}") # a command argument cannot hold a list
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/nr_irx_cl_src.c
                     COMMAND ${CMAKE_COMMAND} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/nr_irx_cl_src.c -DNAME=nr_irx_cl_src
                             -DIN=${NR_IRX_CL_SRC_ARG} -P ${CMAKE_CURRENT_SOURCE_DIR}/gpu/opencl/embed_cl.cmake
                     DEPENDS ${NR_IRX_CL_SRC} gpu/opencl/embed_cl.cmake
                     VERBATIM)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/nr_irx_cl_src_int.c
                     COMMAND ${CMAKE_COMMAND} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/nr_irx_cl_src_int.c -DNAME=nr_irx_cl_src_int
                             -DIN=${CMAKE_CURRENT_SOURCE_DIR}/gpu/opencl/nr_irx_int.cl
                             -P ${CMAKE_CURRENT_SOURCE_DIR}/gpu/opencl/embed_cl.cmake
                     DEPENDS gpu/opencl/nr_irx_int.cl gpu/opencl/embed_cl.cmake
                     VERBATIM)
  # objects of the module and of its test (tests/test_irx_cl.c)
  add_library(inner_rx_cl_obj OBJECT gpu/opencl/nr_irx_cl.c ${CMAKE_CURRENT_BINARY_DIR}/nr_irx_cl_src.c
                                     ${CMAKE_CURRENT_BINARY_DIR}/nr_irx_cl_src_int.c)
  target_include_directories(inner_rx_cl_obj PRIVATE inc/ ${OPENAIR_DIR}/common)
  target_link_libraries(inner_rx_cl_obj PRIVATE OpenCL::OpenCL)
  set_target_properties(inner_rx_cl_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)
  add_library(inner_rx_cl MODULE $<TARGET_OBJECTS:inner_rx_cl_obj>)
  target_link_libraries(inner_rx_cl PRIVATE OpenCL::OpenCL)
  set_target_properties(inner_rx_cl PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  foreach(t nr-softmodem nr_ulsim)
    if (TARGET ${t})
      add_dependencies(${t} inner_rx_cl)
    endif()
  endforeach()
endif()

# AIE inner-RX offload module (nr_inner_rx_offload.h, --loader.inner_rx.shlibversion _aie): the single-layer and the
# 2-layer QPSK / 16QAM receivers on the XDNA NPU of Ryzen AI (gpu/aie/README.md). The NPU binaries (nr_irx_aie/irx<nrx>l<layers>c<cols>r<rows>.xclbin and the
# instruction stream aiecc generates with it) are built with mlir-aie (IRON + Peano) from AIE_MLIR_AIE_DIR, a checkout set up with utils/quick_setup.sh.
add_boolean_option(ENABLE_PHY_AIE OFF "Build the AIE (Ryzen AI NPU) NR inner-RX offload module" OFF)
if (ENABLE_PHY_AIE)
  find_path(XRT_INCLUDE_DIR NAMES xrt/xrt_kernel.h HINTS /usr/include /opt/xilinx/xrt/include)
  find_library(XRT_COREUTIL_LIB xrt_coreutil HINTS /usr/lib/x86_64-linux-gnu /opt/xilinx/xrt/lib)
  if (NOT XRT_INCLUDE_DIR OR NOT XRT_COREUTIL_LIB)
    message(FATAL_ERROR "ENABLE_PHY_AIE requires XRT (libxrt-dev, libxrt-npu2)")
  endif()
  set(AIE_MLIR_AIE_DIR "" CACHE PATH "mlir-aie checkout with ironenv/ (utils/quick_setup.sh)")
  if (NOT EXISTS ${AIE_MLIR_AIE_DIR}/ironenv/bin/activate)
    message(FATAL_ERROR "ENABLE_PHY_AIE requires AIE_MLIR_AIE_DIR=<mlir-aie checkout with ironenv>")
  endif()
  # objects of the module and of its test (tests/test_irx_aie.c)
  add_library(inner_rx_aie_obj OBJECT gpu/aie/nr_irx_aie.cpp)
  target_include_directories(inner_rx_aie_obj PRIVATE inc/ gpu/aie ${OPENAIR_DIR} ${XRT_INCLUDE_DIR})
  set_target_properties(inner_rx_aie_obj PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 20)
  add_library(inner_rx_aie MODULE $<TARGET_OBJECTS:inner_rx_aie_obj>)
  target_link_libraries(inner_rx_aie PRIVATE ${XRT_COREUTIL_LIB})
  set_target_properties(inner_rx_aie PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  set(AIE_SRC ${CMAKE_CURRENT_SOURCE_DIR}/gpu/aie)
  set(AIE_OUT ${CMAKE_BINARY_DIR}/nr_irx_aie)
  set(AIE_NRX 4)
  # one design per number of layers (12: both receivers in one design, chosen per chunk) and per array of cores: columns x
  # rows (NR_IRX_AIE_COLS / ROWS)
  set(AIE_ARRAYS 1x1 4x1 4x4)
  set(AIE_BIN)
  foreach(l 1 2 12)
    foreach(a ${AIE_ARRAYS})
      string(REPLACE "x" "r" ar ${a})
      set(d irx${AIE_NRX}l${l}c${ar})
      list(APPEND AIE_BIN ${AIE_OUT}/${d}.xclbin ${AIE_OUT}/${d}_insts.bin)
    endforeach()
  endforeach()
  string(REPLACE ";" " " AIE_ARRAYS_ARG "${AIE_ARRAYS}")
  add_custom_command(OUTPUT ${AIE_BIN}
                     COMMAND ${CMAKE_COMMAND} -E make_directory ${AIE_OUT}
                     COMMAND bash -c "set -e; source ${AIE_MLIR_AIE_DIR}/ironenv/bin/activate; \
source ${AIE_MLIR_AIE_DIR}/utils/env_setup.sh > /dev/null; cd ${AIE_OUT}; \
for l in 1 2 12; do opt=-O2; [ $l = 12 ] && opt=-Os; \
$PEANO_INSTALL_DIR/bin/clang++ $opt --target=aie2p-none-unknown-elf -std=c++20 -DNRX=${AIE_NRX} -DNL=$l \
-I${AIE_SRC} -I$MLIR_AIE_INSTALL_DIR/include -I$MLIR_AIE_INSTALL_DIR/aie_runtime_lib/AIE2P -Wno-attributes \
-c ${AIE_SRC}/nr_irx_aie_kernel.cc -o nr_irx_aie_kernel_${AIE_NRX}l$l.o; \
for a in ${AIE_ARRAYS_ARG}; do c=$(echo $a | cut -dx -f1); r=$(echo $a | cut -dx -f2); d=irx${AIE_NRX}l$l''c$c''r$r; \
python3 ${AIE_SRC}/nr_irx_aie.py ${AIE_NRX} $l $c $r > $d.mlir; \
aiecc.py --dynamic-objFifos --aie-generate-xclbin --aie-generate-npu-insts --no-xchesscc --no-xbridge \
--xclbin-name=$d.xclbin --npu-insts-name=$d''_insts.bin $d.mlir > $d.log 2>&1; done; done"
                     DEPENDS ${AIE_SRC}/nr_irx_aie.py ${AIE_SRC}/nr_irx_aie_kernel.cc ${AIE_SRC}/nr_irx_aie_rec.h
                     COMMENT "inner_rx_aie: NPU binaries (mlir-aie)"
                     VERBATIM)
  add_custom_target(inner_rx_aie_npu DEPENDS ${AIE_BIN})
  add_dependencies(inner_rx_aie inner_rx_aie_npu)
  foreach(t nr-softmodem nr_ulsim)
    if (TARGET ${t})
      add_dependencies(${t} inner_rx_aie)
    endif()
  endforeach()
endif()

add_library(nr_ue_phy_meas src/nr_ue_phy_meas.c)
target_include_directories(nr_ue_phy_meas PUBLIC inc/)
target_link_libraries(nr_ue_phy_meas PUBLIC utils)

if (ENABLE_TESTS)
  add_subdirectory(tests)
endif()
