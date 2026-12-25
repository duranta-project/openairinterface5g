/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*!
* \brief SRS resource configuration of the gNB
* \note Used by the MAC to configure the SRS-Resource of all UEs and beyond.
*       For example the SRS symbols are requested in the O-RAN 7.2 FrontHaul Interface
*/

#ifndef __NR_SRS_CONFIG_H__
#define __NR_SRS_CONFIG_H__

typedef struct {
  /// SRS-Resource startPosition (TS 38.331 §6.3.2), l_offset of TS 38.211 §6.4.1.4.1
  int start_position;
  /// SRS-Resource nrofSymbols as number of symbols
  int num_symbols;
} nr_srs_resource_mapping_t;

/**
 * @brief Fetch the time-domain mapping of the SRS-Resource the gNB configures for all UEs
 *
 * SRS occupies num_symbols consecutive symbols from l0 = N_symb_slot - 1 - start_position (TS 38.211 §6.4.1.4.1)
 *
 * @return SRS resource mapping
 */
nr_srs_resource_mapping_t get_nr_srs_resource_mapping(void);

#endif
