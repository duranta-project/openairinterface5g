/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Result of the section extension codecs (xran_pkt_bfw.h and this file). XRAN_EXT_ERR_ARG and XRAN_EXT_ERR_TOO_MANY
// come from the caller; the other decode errors come from the packet.
typedef enum {
  XRAN_EXT_OK = 0,
  XRAN_EXT_ERR_ARG = -1, // NULL pointer or bad count from the caller
  XRAN_EXT_ERR_TRUNCATED = -2, // decode: runs past the end of the packet; encode: output buffer too small
  XRAN_EXT_ERR_EXT_LEN = -3, // extLen is 0 (reserved) or doesn't match the content and the padding
  XRAN_EXT_ERR_COMP_METH = -4, // SE 1 and SE 11 bfwCompMeth is beamspace or reserved
  XRAN_EXT_ERR_NUM_BUND_PRB = -5, // SE 11 numBundPrb is 0 (reserved)
  XRAN_EXT_ERR_TOO_MANY = -6, // decode: more elements than the caller has room for
  XRAN_EXT_ERR_EXT_TYPE = -7, // extType is not the one of the decoder
  XRAN_EXT_ERR_RANGE = -8, // encode: a field value is out of its range, reserved, or unused and not 0
  XRAN_EXT_ERR_RESERVED = -9, // a field that sets the layout has a reserved or forbidden value (SE 24 entryType, SE 27 beamType)
  XRAN_EXT_ERR_MIN = XRAN_EXT_ERR_RESERVED, // the lowest value: change it when a lower value is added
} xran_ext_err_t;

// Description of an xran_ext_err_t value
const char *xran_ext_strerror(xran_ext_err_t err);

// Writes the length in bytes of the section extension of type ext_type at ext, with avail bytes left in the packet,
// to len_out. extLen is 16 bits for extType 11, 19 and 20 and 8 bits otherwise (CUS v16.01 7.6.2.3). Returns
// XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED if the extension header doesn't fit or the extension runs past avail, or
// XRAN_EXT_ERR_EXT_LEN if extLen is 0.
xran_ext_err_t xran_section_ext_len(uint8_t ext_type, const uint8_t *ext, size_t avail, size_t *len_out);

// Length of content_len bytes of extension content with the zero padding to the 4-byte boundary
size_t xran_section_ext_pad4(size_t content_len);

// Starts the decode of the extension at ext, with len bytes left in the packet: at least hdr_len bytes, extType
// ext_type, and an extLen that is not 0 and fits in len. Writes the extension length to ext_len_out; the caller then
// checks it against the content. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED, XRAN_EXT_ERR_EXT_TYPE or
// XRAN_EXT_ERR_EXT_LEN.
xran_ext_err_t xran_section_ext_open(const uint8_t *ext, size_t len, uint8_t ext_type, size_t hdr_len, size_t *ext_len_out);

// Starts the encode of an extension with an 8-bit extLen and content_len bytes of content into buf (avail bytes):
// checks ef, the extLen range and avail, then zeroes the extension with its padding and writes the ef/extType and
// extLen bytes. Writes the extension length to len_out; the caller then writes the content. Returns XRAN_EXT_OK,
// XRAN_EXT_ERR_RANGE or XRAN_EXT_ERR_TRUNCATED. Nothing is written on error.
xran_ext_err_t xran_section_ext_begin(uint8_t *buf,
                                      size_t avail,
                                      uint8_t ext_type,
                                      uint8_t ef,
                                      size_t content_len,
                                      size_t *len_out);

// Section extension codecs, CUS v16.01. Each buffer starts at the ef/extType byte of the extension. The decoders
// return the wire values only: implicit values (SE 24 entryType 0/1 inheritance, ueIdReset of entryType 0/1, dType and
// cdmWithoutData of entryType 3) are for the caller to apply.

/**********************************************************************
 * SE 10: Group configuration of multiple ports (CUS v16.01 7.7.10)
 **********************************************************************/

// beamGroupType (7.7.10.2). Section Type 5 does not allow 00b and 01b; the codec supports all four.
#define XRAN_SE10_BGT_00B 0 // common beam, Table 7.7.10.1-1
#define XRAN_SE10_BGT_01B 1 // beam matrix indication, Table 7.7.10.1-1
#define XRAN_SE10_BGT_10B 2 // beam vector listing, Table 7.7.10.1-2
#define XRAN_SE10_BGT_11B 3 // listing with portListIndex, Table 7.7.10.1-3
#define XRAN_SE10_MAX_PORTS 64

typedef struct {
  uint8_t ef;
  uint8_t beamGroupType; // 2 bits, XRAN_SE10_BGT_*
  int numPortc; // 1 to 64; 64 is 0 on the wire
  uint8_t firstPortListIndex; // 11b only: the 1st portListIndex, for the section header ueId (or beamId); 1 to 255
} xran_se10_hdr_t;

// One port listed in SE 10 (10b and 11b). Port k of the list is port k + 2 of the group; the section header carries
// port 1.
typedef struct {
  uint16_t id; // 15 bits, ueId (or beamId); ueId 0x7FFF = port not scheduled (7.7.10.1)
  uint8_t portListIndex; // 11b only, 1 to 255
} xran_se10_port_t;

// Number of ports listed in the extension: 0 for 00b and 01b, numPortc for 10b, numPortc - 1 for 11b
int xran_se10_num_ports(const xran_se10_hdr_t *hdr);

// Writes SE 10 with the xran_se10_num_ports() ports of ports to buf (avail bytes), with the filler to the 4-byte
// boundary, and its length to len_out. ports can be NULL for 00b and 01b. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED
// or XRAN_EXT_ERR_RANGE. Nothing is written on error.
xran_ext_err_t xran_encode_se10(const xran_se10_hdr_t *hdr,
                                const xran_se10_port_t *ports,
                                uint8_t *buf,
                                size_t avail,
                                size_t *len_out);

// Decodes SE 10 from ext, with len bytes from xran_section_ext_len(). The xran_se10_num_ports() listed ports go to
// ports_out, which has room for max_ports. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TOO_MANY if there are more than
// max_ports ports, or an error if the extension is malformed. hdr_out and ports_out are not changed on error.
xran_ext_err_t xran_decode_se10(const uint8_t *ext,
                                size_t len,
                                int max_ports,
                                xran_se10_hdr_t *hdr_out,
                                xran_se10_port_t *ports_out);

/**********************************************************************
 * SE 24: PUSCH DMRS configuration (CUS v16.01 7.7.24)
 **********************************************************************/

#define XRAN_SE24_ENTRY_INHERIT_PERSIST 0 // inherit, ueIdReset = 0, Table 7.7.24.3-1
#define XRAN_SE24_ENTRY_INHERIT_RESET 1 // inherit, ueIdReset = 1, Table 7.7.24.3-1
#define XRAN_SE24_ENTRY_CP_OFDM 2 // transform precoding disabled, Table 7.7.24.3-2
#define XRAN_SE24_ENTRY_DFT_S_OFDM 3 // transform precoding enabled, Table 7.7.24.3-3

typedef struct {
  uint8_t ef;
  uint8_t aIpnPerSym; // 1 bit
  uint8_t antDmrsSnr; // 1 bit
  uint8_t userGroupSize; // 5 bits, 0 to 12
  uint8_t userGroupId; // 8 bits, 255 is reserved
} xran_se24_hdr_t;

// One entry of the table of DMRS configurations. Fields not carried by the entryType are 0 on decode and ignored on
// encode.
typedef struct {
  uint8_t entryType; // 3 bits, 0 to 3
  uint8_t dmrsPortNumber; // 5 bits, 0 to 11
  // entryType 2 and 3
  uint8_t ueIdReset; // 1 bit
  uint16_t dmrsSymbolMask; // 14 bits
  uint16_t scrambling;
  uint8_t nscid; // 1 bit; 0 for entryType 3 unless lowPaprType is 3
  uint16_t firstPrb; // 9 bits
  uint16_t lastPrb; // 9 bits
  // entryType 2
  uint8_t dType; // 1 bit
  uint8_t cdmWithoutData; // 2 bits, 1 to 3
  uint8_t lambda; // 2 bits, 0 or 1
  // entryType 3
  uint8_t lowPaprType; // 2 bits
  uint8_t hoppingMode; // 2 bits, 0 to 2
} xran_se24_entry_t;

// Writes SE 24 with n_entries entries to buf (avail bytes), with the zero padding to the 4-byte boundary, and its
// length to len_out. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED, XRAN_EXT_ERR_RANGE or XRAN_EXT_ERR_RESERVED.
// Nothing is written on error.
xran_ext_err_t xran_encode_se24(const xran_se24_hdr_t *hdr,
                                const xran_se24_entry_t *entries,
                                int n_entries,
                                uint8_t *buf,
                                size_t avail,
                                size_t *len_out);

// Decodes SE 24 from ext, with len bytes from xran_section_ext_len(). The padding can't be told apart from entries, so
// the caller gives n_entries: one for each ueId other than 0x7FFF in the section header and SE 10 (7.7.24.3).
// Returns XRAN_EXT_OK, or an error if the extension is malformed, has a reserved entryType, starts with entryType 0
// or 1 (7.7.24.3) or its extLen doesn't match n_entries. hdr_out and entries_out are not changed on error.
xran_ext_err_t xran_decode_se24(const uint8_t *ext,
                                size_t len,
                                int n_entries,
                                xran_se24_hdr_t *hdr_out,
                                xran_se24_entry_t *entries_out);

/**********************************************************************
 * SE 25: Symbol reordering for DMRS-BF (CUS v16.01 7.7.25)
 **********************************************************************/

#define XRAN_SE25_NUM_SYMBOLS 14
// Each layer is 7 bytes after the 2-byte header, so an 8-bit extLen holds at most (255 * 4 - 2) / 7 layers
#define XRAN_SE25_MAX_LAYERS 145

typedef struct {
  uint8_t ef;
  int numLayers; // not a wire field: from extLen. 1 for per-window reordering (7.7.25.2), else 1 for each layer
} xran_se25_hdr_t;

typedef struct {
  uint8_t txWinForOnAirSymbol[XRAN_SE25_NUM_SYMBOLS]; // 4 bits each; 0xF = no information, 0xE reserved (7.7.25.4)
} xran_se25_layer_t;

// Writes SE 25 with hdr->numLayers layers to buf (avail bytes), with the zero padding to the 4-byte boundary, and its
// length to len_out. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED or XRAN_EXT_ERR_RANGE. Nothing is written on
// error.
xran_ext_err_t xran_encode_se25(const xran_se25_hdr_t *hdr,
                                const xran_se25_layer_t *layers,
                                uint8_t *buf,
                                size_t avail,
                                size_t *len_out);

// Decodes SE 25 from ext, with len bytes from xran_section_ext_len(). The number of layers comes from extLen: the
// padding (0 to 3 bytes) is shorter than a layer (7 bytes). The layers go to layers_out, which has room for
// max_layers. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TOO_MANY if there are more than max_layers layers, or an error if
// the extension is malformed. hdr_out and layers_out are not changed on error.
xran_ext_err_t xran_decode_se25(const uint8_t *ext,
                                size_t len,
                                int max_layers,
                                xran_se25_hdr_t *hdr_out,
                                xran_se25_layer_t *layers_out);

/**********************************************************************
 * SE 26: Frequency offset feedback (CUS v16.01 7.7.26)
 **********************************************************************/

#define XRAN_SE26_MAX_FOFB 127 // 7-bit numFoFb: the decoder can return up to 127; the encoder accepts 1 to 126

typedef struct {
  uint8_t ef;
  uint8_t numFoFb; // 7 bits; 1 to 126 are valid, 0 and 127 reserved (7.7.26.2)
} xran_se26_hdr_t;

// Writes SE 26 with the hdr->numFoFb values of freqOffsetFb to buf (avail bytes), with the zero padding to the 4-byte
// boundary, and its length to len_out. freqOffsetFb is in units of 2^(mu - 2) Hz; INT16_MIN = value not provided
// (7.7.26.3). Returns XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED or XRAN_EXT_ERR_RANGE. Nothing is written on error.
xran_ext_err_t xran_encode_se26(const xran_se26_hdr_t *hdr,
                                const int16_t *freqOffsetFb,
                                uint8_t *buf,
                                size_t avail,
                                size_t *len_out);

// Decodes SE 26 from ext, with len bytes from xran_section_ext_len(). The numFoFb values go to freqOffsetFb_out, which
// has room for max_fofb. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TOO_MANY if numFoFb > max_fofb, or an error if the
// extension is malformed. hdr_out and freqOffsetFb_out are not changed on error.
xran_ext_err_t xran_decode_se26(const uint8_t *ext, size_t len, int max_fofb, xran_se26_hdr_t *hdr_out, int16_t *freqOffsetFb_out);

/**********************************************************************
 * SE 27: O-DU controlled dimensionality reduction (CUS v16.01 7.7.27)
 **********************************************************************/

#define XRAN_SE27_BEAM_LIST 0 // list of numElements beamIds, Table 7.7.27.1-1
#define XRAN_SE27_BEAM_RANGE 1 // range of numElements beamIds from one beamId, Table 7.7.27.1-2
#define XRAN_SE27_MAX_ELEMENTS 256

typedef struct {
  uint8_t ef;
  uint8_t beamType; // 2 bits, XRAN_SE27_BEAM_LIST or XRAN_SE27_BEAM_RANGE
  int numElements; // 1 to 256; 256 is 0 on the wire
} xran_se27_hdr_t;

// Number of beamIds in the extension: numElements for a list, 1 for a range
int xran_se27_num_beam_ids(const xran_se27_hdr_t *hdr);

// Writes SE 27 with the xran_se27_num_beam_ids() 15-bit values of beamId to buf (avail bytes), with the zero padding
// to the 4-byte boundary, and its length to len_out. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TRUNCATED,
// XRAN_EXT_ERR_RANGE or XRAN_EXT_ERR_RESERVED. Nothing is written on error.
xran_ext_err_t xran_encode_se27(const xran_se27_hdr_t *hdr, const uint16_t *beamId, uint8_t *buf, size_t avail, size_t *len_out);

// Decodes SE 27 from ext, with len bytes from xran_section_ext_len(). The xran_se27_num_beam_ids() beamIds go to
// beamId_out, which has room for max_beam_ids. Returns XRAN_EXT_OK, XRAN_EXT_ERR_TOO_MANY if there are more than
// max_beam_ids beamIds, or an error if the extension is malformed or has a reserved beamType. hdr_out and beamId_out
// are not changed on error.
xran_ext_err_t xran_decode_se27(const uint8_t *ext, size_t len, int max_beam_ids, xran_se27_hdr_t *hdr_out, uint16_t *beamId_out);

#ifdef __cplusplus
}
#endif
