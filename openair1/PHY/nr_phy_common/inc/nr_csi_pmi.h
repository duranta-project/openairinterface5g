/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_CSI_PMI_H
#define NR_CSI_PMI_H

#include <stdbool.h>
#include <stdint.h>
#include "common/platform_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Type I single-panel PMI indices (TS 38.214 Section 5.2.2.2.1)
typedef struct {
  uint8_t i_1_1; ///< first DFT beam index, 0 .. N1*O1-1
  uint8_t i_1_2; ///< second DFT beam index, 0 .. N2*O2-1
  uint8_t i_1_3; ///< beam pair (k1, k2) selection, rank 2 only
  uint8_t i_2; ///< co-phasing index, 0..3 for rank 1, 0..1 for rank 2
} nr_csi_pmi_t;

/// Number of CSI-RS ports supported by nr_csi_pmi_type1_single_panel()
#define NR_CSI_PMI_MAX_PORTS 12
/// Largest rank supported by nr_csi_pmi_type1_single_panel()
#define NR_CSI_PMI_MAX_RANK 2
/// 64-bit words of the codebook subset restriction: up to N1 O1 N2 O2 = 256 bits ((N1, N2) = (4, 4) and (8, 2))
#define NR_CSI_SUBSET_WORDS 4

/**
 * @brief Rank to report under typeI-SinglePanel-ri-Restriction (TS 38.214 Section 5.2.2.2.1).
 *
 * @param rank estimated rank
 * @param ri_restriction bit r set: rank r + 1 allowed
 * @return the largest allowed rank not above @p rank, else the smallest allowed rank, else 1 (as the RI
 *         field of a report with no allowed rank encodes rank 1)
 */
int nr_csi_restrict_rank(int rank, uint8_t ri_restriction);

/**
 * @brief Wideband CQI of TS 38.214 Table 5.2.2.1-2 for an SINR.
 *
 * The SINR thresholds are OAI's AWGN link-level values at BLER 0.1, not from the standard.
 *
 * @param sinr_db SINR in dB
 * @return CQI index, 0 (out of range) below -6 dB
 */
int nr_csi_cqi_from_sinr(int sinr_db);

/**
 * @brief Select the Type I single-panel PMI of one rank, codebookMode 1.
 *
 * With (N1, N2) = (1, 1) the codebook is the 2-port one of TS 38.214 Table 5.2.2.2.1-1, otherwise the one of
 * Tables 5.2.2.2.1-5 (rank 1) and 5.2.2.2.1-6 (rank 2) with (N1, N2) of Table 5.2.2.2.1-2 for 4, 8 and 12 ports,
 * O1 = 4 and O2 = 4 (1 if N2 = 1). Rank 1 maximizes the received power of the precoded channel, rank 2
 * maximizes log det(I + W^H R W / noise).
 *
 * Codebook subset restriction (TS 38.214 Section 5.2.2.2.1), bit k of @p codebook_subset is a_k: with 2 ports a_k
 * allows precoder i_2 = k (rank 1) or k - 4 (rank 2); with more ports it allows the beam v_lm, k = N2*O2*l + m, and a
 * precoder is allowed if all its beams are.
 *
 * @param n1 N1 (horizontal antenna ports per polarization)
 * @param n2 N2 (vertical antenna ports per polarization)
 * @param rank number of layers, 1 or 2
 * @param R channel covariance: sum over the measured REs and RX antennas of h^H h, where h is the 1 x P
 *          row of the CSI-RS channel estimate and P = 2*n1*n2; P x P, row-major, only the upper triangle
 *          is read
 * @param num_re number of REs summed in R
 * @param noise noise plus interference power per RE and RX antenna, in the scale of |h|^2
 * @param codebook_subset codebook subset restriction a_k, bit k % 64 of word k / 64
 * @param pmi selected PMI
 * @param sinr_db SINR of the codeword after precoding, in dB: with rank 2, the SINR of the same capacity as the two
 *                layers after an MMSE receiver
 * @return false if the configuration is not supported or every precoder of @p rank is restricted
 */
bool nr_csi_pmi_type1_single_panel(int n1,
                                   int n2,
                                   int rank,
                                   const c64_t *R,
                                   int num_re,
                                   uint32_t noise,
                                   const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS],
                                   nr_csi_pmi_t *pmi,
                                   int *sinr_db);

/**
 * @brief Select the rank and the Type I single-panel PMI jointly (TS 38.214 Section 5.2.2.2.1).
 *
 * TS 38.214 leaves the selection to the UE. Searches every rank up to @p max_rank allowed by @p ri_restriction with
 * nr_csi_pmi_type1_single_panel() and selects the one of the largest estimated throughput, rank * efficiency
 * (TS 38.214 Table 5.2.2.1-2) of the CQI of its SINR, the lower rank on a tie. Unlike capacity, it saturates at the
 * highest CQI, as the reported CQI does.
 *
 * @param max_rank largest rank the UE can receive, e.g. its RX antenna count
 * @param ri_restriction bit r set: rank r + 1 allowed
 * @param rank selected rank
 * @return false if no rank allowed by @p ri_restriction has an allowed precoder
 */
bool nr_csi_ri_pmi_type1_single_panel(int n1,
                                      int n2,
                                      int max_rank,
                                      uint8_t ri_restriction,
                                      const c64_t *R,
                                      int num_re,
                                      uint32_t noise,
                                      const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS],
                                      int *rank,
                                      nr_csi_pmi_t *pmi,
                                      int *sinr_db);

/**
 * @brief Whether the restrictions of a supported codebook leave no rank and PMI to report, so that
 *        nr_csi_ri_pmi_type1_single_panel() fails for any channel.
 *
 * @param max_rank largest rank the UE can receive
 * @param ri_restriction bit r set: rank r + 1 allowed
 * @param codebook_subset codebook subset restriction, as for nr_csi_pmi_type1_single_panel()
 * @return true if (@p n1, @p n2) is supported and no rank up to @p max_rank allowed by @p ri_restriction has a
 *         precoder allowed by @p codebook_subset
 */
bool nr_csi_ri_pmi_all_restricted(int n1,
                                  int n2,
                                  int max_rank,
                                  uint8_t ri_restriction,
                                  const uint64_t codebook_subset[NR_CSI_SUBSET_WORDS]);

/**
 * @brief Select the rank of a CSI report without PMI, reportQuantity cri-RI-CQI (TS 38.214 Section 5.2.1.4.2).
 *
 * Layer k of rank r is on CSI-RS port k at equal power, W = [I_r; 0] / sqrt(r): the ports of non-PMI-PortIndication
 * when it is not configured. The rank is selected as in nr_csi_ri_pmi_type1_single_panel(), the SINR of rank 2 is
 * that of nr_csi_pmi_type1_single_panel().
 *
 * @param ports number of CSI-RS ports, 1 to NR_CSI_PMI_MAX_PORTS
 * @param max_rank largest rank the UE can receive, e.g. its RX antenna count
 * @param ri_restriction bit r set: rank r + 1 allowed
 * @param R channel covariance, as for nr_csi_pmi_type1_single_panel()
 * @param num_re number of REs summed in R
 * @param noise noise plus interference power per RE and RX antenna, in the scale of |h|^2
 * @param rank selected rank
 * @param sinr_db SINR of the codeword, in dB
 * @return false if no rank up to @p max_rank and @p ports is allowed by @p ri_restriction
 */
bool nr_csi_ri_port_selection(int ports,
                              int max_rank,
                              uint8_t ri_restriction,
                              const c64_t *R,
                              int num_re,
                              uint32_t noise,
                              int *rank,
                              int *sinr_db);

#ifdef __cplusplus
}
#endif

#endif
