/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef __NR_MODULATION_H__
#define __NR_MODULATION_H__

#include <stdint.h>
#include "PHY/defs_nr_common.h"
#include "common/utils/time_meas.h"

#define DMRS_MOD_ORDER 2
/*Precoding matices: W[pmi][antenna_port][layer]*/
extern const char nr_W_1l_2p[6][2][1];
extern const char nr_W_2l_2p[3][2][2];
extern const char nr_W_1l_4p[28][4][1];
extern const char nr_W_2l_4p[22][4][2];
extern const char nr_W_3l_4p[7][4][3];
extern const char nr_W_4l_4p[5][4][4];
/*! \brief Perform NR modulation. TS 38.211 V15.4.0 subclause 5.1
  @param[in] in, Pointer to input bits
  @param[in] length, size of input bits
  @param[in] modulation_type, modulation order
  @param[out] out, complex valued modulated symbols
*/

void nr_modulation(const uint32_t *in,
                   uint32_t length,
                   uint16_t mod_order,
                   int16_t *out);

bool nr_modulation_layer_mapping(const uint32_t *in,
                                 uint32_t length,
                                 uint16_t mod_order,
                                 uint8_t n_layers,
                                 int layerSz,
                                 c16_t tx_layers[][layerSz]);

/*! \brief Perform NR layer mapping. TS 38.211 V15.4.0 subclause 7.3.1.3
  @param[in] mod_symbs, double Pointer to modulated symbols for each codeword
  @param[in] n_layers, number of layers
  @param[in] n_symbs, number of modulated symbols
  @param[out] tx_layers, modulated symbols for each layer
*/

void nr_layer_mapping(int nbCodes,
                      int encoded_len,
                      c16_t mod_symbs[nbCodes][encoded_len],
                      uint8_t n_layers,
                      int layerSz,
                      uint32_t n_symbs,
                      c16_t tx_layers[][layerSz]);

/*! \brief Perform NR layer mapping. TS 38.211 V15.4.0 subclause 7.3.1.3
  @param[in] ulsch_ue, double Pointer to NR_UE_ULSCH_t struct
  @param[in] n_layers, number of layers
  @param[in] n_symbs, number of modulated symbols
  @param[out] tx_layers, modulated symbols for each layer
*/
void nr_ue_layer_mapping(const c16_t *mod_symbs, const int n_layers, const int n_symbs, c16_t tx_layers[][n_symbs]);

/// Demodulates one symbol on every RX antenna: DFT, FFT shift, phase compensation.
/// @param rxdata per antenna, the first sample of the DFT window
/// @param rxdataF per antenna, ofdm_symbol_size bins, FFT shifted
/// @param dft_stats may be NULL
void nr_symbol_fep(const NR_DL_FRAME_PARMS *frame_parms,
                   const int slot,
                   const unsigned char symbol,
                   const int link_type,
                   c16_t *rxdata[frame_parms->nb_antennas_rx],
                   c16_t *rxdataF[frame_parms->nb_antennas_rx],
                   time_stats_t *dft_stats);

/*! \brief CP removal and FFT of one UL symbol, the output in the fftshifted layout of the N_RB_UL carrier:
    the band at [0, N_RB_UL * 12), the guard bins after it (the DFT stores its output in that order).
\param fp Frame parameters
\param rxdata Pointer to input data in time domain for one frame
\param rxdataF Pointer to output data in frequency domain for one symbol (ofdm_symbol_size entries)
\param symbol symbol within slot (0..12/14)
\param slot Slot number
\param sample_offset offset within rxdata (points to beginning of symbol)
*/
void nr_symbol_fep_ul_shifted(const NR_DL_FRAME_PARMS *fp,
                              const c16_t *rxdata,
                              c16_t *rxdataF,
                              unsigned char symbol,
                              unsigned char slot,
                              int sample_offset);

/*!
\brief This function implements the dft transform precoding in PUSCH
\param z Pointer to output in frequnecy domain
\param d Pointer to input in time domain
\param Msc_PUSCH number of allocated data subcarriers
*/

void nr_dft(c16_t *z, c16_t *d, uint32_t Msc_PUSCH);

void nr_beam_precoding(c16_t **txdataF,
                       c16_t **txdataF_BF,
                       NR_DL_FRAME_PARMS *frame_parms,
                       int32_t ***beam_weights,
                       int symbol,
                       int aa,
                       int nb_antenna_ports,
                       int offset);

/// Modulates one symbol of a slot: phase pre-compensation (none if symbol_rotation is NULL),
/// IDFT of the FFT shifted bins and the symbol's CP.
/// @param txdataF the symbol's ofdm_symbol_size bins, FFT shifted, zero from nb_rb * 12 on; the band is
///        overwritten by the phase pre-compensation
/// @param txdata get_samples_symbol_duration(fp, slot, symbol, 1) samples
void nr_ofdm_mod_symbol(const NR_DL_FRAME_PARMS *fp,
                        const c16_t *symbol_rotation,
                        int nb_rb,
                        int slot,
                        int symbol,
                        c16_t *txdataF,
                        c16_t *txdata);

/// PRACH preamble in time: IDFT of dftlen bins (native layout), CP of the last ncp
/// samples, then the IDFT output repeated.
/// @param scratch dftlen samples, 32-byte aligned
/// @param txdata ncp + repetitions * dftlen samples
void nr_prach_ofdm_mod(const c16_t *prachF, int dftlen, int ncp, int repetitions, c16_t *scratch, c16_t *txdata);

void apply_nr_rotation_TX(const NR_DL_FRAME_PARMS *fp,
                          c16_t *txdataF,
                          const c16_t *symbol_rotation,
                          int slot,
                          int nb_rb,
                          int first_symbol,
                          int nsymb);

void nr_ofdm_demod_and_rx_rotation(c16_t **rxdata,
                                   c16_t **rxdataF,
                                   const NR_DL_FRAME_PARMS *fp,
                                   int nb_antennas,
                                   int slot,
                                   int slot_offsetF,
                                   enum nr_Link linktype,
                                   bool was_symbol_used[NR_SYMBOLS_PER_SLOT]);
void perform_symbol_rotation(const int nsymb, const int numerology_index, double f0, c16_t *symbol_rotation);

void init_symbol_rotation(NR_DL_FRAME_PARMS *fp);

void init_timeshift_rotation(const int ofdm_symbol_size,
                             const int nbins,
                             const int nb_prefix_samples,
                             const uint ofdm_offset_divisor,
                             c16_t *timeshift_symbol_rotation);
/// a timeshift rotation table built once per parameter set for the whole process, read-only
const c16_t *nr_shared_timeshift_rotation(const int ofdm_symbol_size,
                                          const int nbins,
                                          const int nb_prefix_samples,
                                          const uint ofdm_offset_divisor);

void apply_nr_rotation_symbol_fftshifted_RX(const int symbols_per_slot,
                                            const int slots_per_subframe,
                                            const c16_t *shift_rot,
                                            c16_t *rxdataF,
                                            const c16_t *rot,
                                            const int nb_rb,
                                            const int slot,
                                            const int symbol);

/*! \brief Perform NR precoding. TS 38.211 V15.4.0 subclause 6.3.1.5
  @param[in] datatx_F_precoding, Pointer to n_layers*re data array
  @param[in] prec_matrix, Pointer to precoding matrix
  @param[in] n_layers, number of DLSCH layers
*/
c16_t nr_layer_precoder(int sz, c16_t datatx_F_precoding[][sz], const char *prec_matrix, uint8_t n_layers, int32_t re_offset);

c16_t nr_layer_precoder_cm(int n_layers,
                           int symSz,
                           c16_t datatx_F_precoding[n_layers][symSz],
                           int ap,
                           c16_t weights[NR_MAX_NB_LAYERS][NR_MAX_CSI_PORTS],
                           int offset);

/*! \brief Precoding with SIMDe, txdataF_precoded[] = prec_matrix[] * txdataF_res_mapped[]
  @param[in]  txdataF_res_mapped Tx data after resource mapping, before precoding.
  @param[in]  prec_matrix        Weights of precoding matrix.
  @param[in]  re_cnt             Number of RE (sub carrier) to write to txdataF_precoded, should be multiple of 4.
  @param[out] txdataF_precoded   Precoded antenna data
*/
void nr_layer_precoder_simd(const int n_layers,
                            const int symSz,
                            const c16_t txdataF_res_mapped[n_layers][symSz],
                            const int ant,
                            c16_t weights[NR_MAX_NB_LAYERS][NR_MAX_CSI_PORTS],
                            const int sc_offset,
                            const int re_cnt,
                            c16_t *txdataF_precoded);

/* OFDM modulation with normal cyclic prefix of the nsymb symbols of a slot. txdataF is in the fftshifted
   layout of an NR carrier of nbins subcarriers: the band at [0, nbins) of each symbol, entries
   nbins .. ofdm_symbol_size-1 zero (PHY_ofdm_mod_shifted). txdataF is not modified. */
void nr_normal_prefix_mod_shifted(c16_t *txdataF,
                                  c16_t *txdata,
                                  uint8_t nsymb,
                                  const NR_DL_FRAME_PARMS *frame_parms,
                                  uint32_t slot,
                                  bool was_symbol_used[NR_SYMBOLS_PER_SLOT],
                                  int nbins);

// FFT shift: natural FFT order -> the band of nbins subcarriers at [0, nbins), guard bins after it
void fftshift_inplace(c16_t *in, int nbins, int fft_size);

/*! \brief Fast 2-port / 2-layer precoder: writes both antenna outputs in one
   pass, exploiting that every 2x2 codebook weight is +/-1 or +/-j times a
   common scale. See nr_modulation.c for details.
  @param[in]  txdataF_res_mapped Tx data after resource mapping (2 layers).
  @param[in]  weights            2x2 precoding matrix weights [layer][port].
  @param[in]  re_cnt             Number of RE to write, should be multiple of 4.
  @param[out] txdataF_precoded_ant0/ant1  Precoded data for antenna ports 0 and 1.
*/
#if defined(__aarch64__) && !defined(__ARM_FEATURE_QRDMX)
/* The rank-2 specialisation below is dispatched only on ARMv8.0, the one core class where
   it measures faster than the general Nx4 kernel (see nr_dlsch.c). Elsewhere -- ARMv8.1+
   and x86 -- rank 2 goes through the general kernel. */

/*! \brief Fused 2-layer / 4-port cross-polar precoder: writes the port pair (p, p+2) in
   one pass, sharing the two complex multiplies between the polarisations. Halves the MAC
   count versus calling nr_layer_precoder_simd() per port. Accurate to ~1 LSB of the
   codebook weight, not bit-exact - see nr_modulation.c.
  @param[in]  txdataF_res_mapped Tx data after resource mapping (2 layers).
  @param[in]  weights            precoding weights [layer][port].
  @param[in]  p                  low port of the pair; the high port is p+2.
  @param[in]  phi_swap,phi_neg   the unit rotation phi relating the two polarisations.
  @param[in]  re_cnt             Number of RE to write, must be a multiple of 4.
  @param[out] out_lo, out_hi     Precoded data for ports p and p+2.
*/
void nr_layer_precoder_2x4_simd(const int symSz,
                                const c16_t txdataF_res_mapped[2][symSz],
                                c16_t weights[NR_MAX_NB_LAYERS][NR_MAX_CSI_PORTS],
                                const int p,
                                const bool phi_swap,
                                const bool phi_neg,
                                const int sc_offset,
                                const int re_cnt,
                                c16_t *out_lo,
                                c16_t *out_hi);
#endif // __aarch64__ && !__ARM_FEATURE_QRDMX

void nr_layer_precoder_Nx4_simd(const int n_layers,
                                const int symSz,
                                const c16_t txdataF_res_mapped[n_layers][symSz],
                                c16_t weights[NR_MAX_NB_LAYERS][NR_MAX_CSI_PORTS],
                                const int p,
                                const bool phi_swap[NR_MAX_NB_LAYERS],
                                const bool phi_neg[NR_MAX_NB_LAYERS],
                                const int sc_offset,
                                const int re_cnt,
                                c16_t *out_lo,
                                c16_t *out_hi);

void nr_layer_precoder_2x2_simd(const int symSz,
                                const c16_t txdataF_res_mapped[2][symSz],
                                c16_t weights[NR_MAX_NB_LAYERS][NR_MAX_CSI_PORTS],
                                const int sc_offset,
                                const int re_cnt,
                                c16_t *txdataF_precoded_ant0,
                                c16_t *txdataF_precoded_ant1);

#endif
