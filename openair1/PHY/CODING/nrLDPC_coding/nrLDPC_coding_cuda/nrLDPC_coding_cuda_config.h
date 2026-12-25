/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
 * \brief Configuration of the CUDA LDPC coding library (config module section nrLDPC_coding_cuda)
 */

#ifndef NRLDPC_CODING_CUDA_CONFIG_H_
#define NRLDPC_CODING_CUDA_CONFIG_H_

#define LDPC_CUDA_CONFIG_SECTION "nrLDPC_coding_cuda"
#define LDPC_CUDA_MAX_CTX 8
#define LDPC_CUDA_BLOCK_SCALE_MAX 3

// How a host thread waits for the GPU (gpuStreamSynchronize() and alike)
typedef enum {
  LDPC_CUDA_WAIT_SPIN,
  LDPC_CUDA_WAIT_YIELD,
  LDPC_CUDA_WAIT_BLOCK
} ldpc_cuda_wait_mode_t;

// Where the code block CRCs are checked during decoding
typedef enum {
  LDPC_CUDA_CRC_CHECK_HOST,
  LDPC_CUDA_CRC_CHECK_GPU
} ldpc_cuda_crc_check_t;

// Code block counts above which node-based kernels are selected
typedef struct {
  int cn_r13;
  int bn_r13;
  int cn_r23;
  int bn_r23;
  int cn_r89;
  int bn_r89;
} nodeEdge_switch_t;

typedef struct {
  // Library execution parameters
  ldpc_cuda_wait_mode_t wait_mode;
  int num_contexts; // decoder contexts: transport blocks decoded concurrently
  int crc_check_interval; // decoder iterations between two code block CRC checks (early termination)
  ldpc_cuda_crc_check_t crc_check;

  // Decoder kernel tuning parameters
  int block_scale;
  nodeEdge_switch_t node_edge_switch; // -1: automatic selection
} ldpc_cuda_config_t;

#ifdef __cplusplus
extern "C" {
#endif

/// Names of the ldpc_cuda_wait_mode_t values in the configuration
extern const char *const ldpc_cuda_wait_mode_names[];

/// Effective Node/Edge switching thresholds, set during decoder initialization
extern nodeEdge_switch_t nodeEdge_switch;

/// @brief Configuration of the library, read from the config module on the first call. Not thread-safe: called during
/// the library initialization only.
const ldpc_cuda_config_t *ldpc_cuda_get_config(void);

/// Resolve Node/Edge switching thresholds from the GPU profile
/// and user-provided overrides.
nodeEdge_switch_t ldpc_cuda_resolve_node_edge_switch(int sm_count);

#ifdef __cplusplus
}
#endif

#endif /* NRLDPC_CODING_CUDA_CONFIG_H_ */
