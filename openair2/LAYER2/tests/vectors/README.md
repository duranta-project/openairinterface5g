<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# L2 golden PDUs

Hex PDUs built field by field from the PDU formats of the specifications,
for codec tests and as fuzzing seeds.

| File | Content |
|------|---------|
| `mac_dl.hex` | DL-SCH MAC PDUs, TS 38.321 6.1.2/6.1.3: SDUs with 8/16-bit L, Timing Advance Command, UE Contention Resolution Identity, DRX and Long DRX Command, padding |
| `mac_dl_elcid.hex` | DL-SCH MAC SDU subheaders with a two-octet eLCID (LCID 33) |
| `mac_ul.hex` | UL-SCH MAC PDUs: Short, Long, Short Truncated and Long Truncated BSR, Single Entry PHR, C-RNTI, 48-bit CCCH, SDUs |
| `rlc_um.hex` | UMD PDUs, TS 38.322 6.2.2.3: SI=00, and first/middle/last segment chains with 6 and 12-bit SN |
| `rlc_am.hex` | AMD PDUs, TS 38.322 6.2.2.4: 12 and 18-bit SN, P bit, segment chains with SO |
| `rlc_status.hex` | STATUS PDUs, TS 38.322 6.2.2.5: ACK_SN, NACK_SN, SOstart/SOend (E2), NACK range (E3) |
| `pdcp.hex` | PDCP data PDUs, TS 38.323 6.2.2: DRB 12/18-bit SN, SRB with MAC-I; status report control PDUs (6.2.3.1) |
| `sdap.hex` | SDAP PDUs, TS 37.324 6.2.2: DL header (RDI, RQI, QFI), UL data and end-marker headers |

Each PDU is one hex line (as read by `l2::load_golden()`), preceded by:

```
# <description>
# fields: key=value ...     header field values and the payload ("data")
# part: key=value ...       one line per MAC subPDU, or per STATUS NACK_SN
```

Integers are decimal, byte strings hex. In RLC files, `chain=N` groups the
segments of one SDU, in transmission order.

- `gen_vectors.py` (Python 3, standard library only) writes the files;
  `gen_vectors.py --check` fails if a file differs from what it would write
  (ctest `l2_vectors_up_to_date`). Edit the generator, not the files.
- `check_vectors.py` dissects every PDU with Wireshark (`tshark`, through the
  `mac_nr_udp`, `rlc_nr_udp` and `pdcp_nr_udp` UDP framings; SDAP inside a
  PDCP DRB PDU) and compares the dissected fields with the comments. It is
  run by hand, not by CI. With Wireshark 4.6 all PDUs match; Wireshark takes
  a two-octet eLCID subheader as fixed size, without L, so the
  `mac_dl_elcid.hex` PDUs are compared up to the eLCID field only.

`test_l2_pdu_golden` (`../golden`, label `l2`) decodes every PDU with OAI's
MAC, RLC, PDCP and SDAP code and checks the fields, and encodes them again
where OAI has an encoder. `ue_mac_dl` (`../ue_mac_dl`) is the UE MAC it
feeds DL-SCH transport blocks to, with the upper layers stubbed.
