<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# gNB L1 threading

This document gives a high-level overview of the gNB L1 threads, and of how
the fronthaul splits 8 and 7.2 feed them. See [SW_archi.md](./SW_archi.md) for
the overall gNB architecture.

## Overview

Three real-time threads process the slots:

- the **fronthaul thread**, paced by the radio: `ru_thread()` for split 8,
  `split7_thread()` for split 7.2. It receives each slot and triggers its
  processing.
- the **L1 TX thread** (`L1_tx_thread()`, running `tx_func()`): runs the MAC
  scheduler and generates the DL slot.
- the **L1 RX thread** (`L1_rx_thread()`, running `rx_func()`): processes the
  received UL slot.

```mermaid
flowchart TB
    FH["fronthaul thread
    receive slot n"]
    TX["L1 TX thread
    schedule and generate slot n + sl_ahead"]
    RX["L1 RX thread
    process UL slot n"]
    MAC["MAC scheduler"]
    RU((radio / O-RU))

    RU -- "UL slot n" --> FH
    FH -- "TX job (L1_tx_out)" --> TX
    TX <-- "Slot.indication / DL and UL requests" --> MAC
    TX -- "RX job (resp_L1)" --> RX
    RX -- "UL indications" --> MAC
    RX -- "rxdataF slot free (L1_rx_out)" --> FH
    TX -- "DL slot n + sl_ahead" --> RU
```

TX runs `sl_ahead` slots ahead of RX, to give the scheduler and the DL
processing time before the slot goes on air. The received slots are kept in a
ring of `RU_RX_SLOT_DEPTH` slots (`rxdataF`): before receiving a new UL slot,
the fronthaul thread waits until the RX thread released the slot it would
overwrite. TX and RX run in parallel; each processes its slots in order. The
compute-heavy parts are spread over thread pools.

## Fronthaul splits

The fronthaul is chosen at start-up from the RU configuration: split 8 or IF5
(`LOCAL_RF`, `REMOTE_IF5`), or split 7.2 (`REMOTE_IF4p5`).

|                     | split 8 / IF5                                  | split 7.2                                             |
|---------------------|------------------------------------------------|-------------------------------------------------------|
| radio               | local RF board, rfsimulator, IF5 RRU           | O-RU over O-RAN 7.2 fronthaul (xran, DPDK)            |
| code                | `executables/nr-ru.c`                          | `fhi_72` library (`radio/fhi_72`), loaded at start-up |
| fronthaul thread    | `ru_thread()`                                  | `split7_thread()`                                     |
| paced by            | time-domain samples of each slot from the radio | xran, when a slot is complete on all xran ports      |
| UL to `rxdataF`     | DFT of the samples                             | decompression of the UL U-plane                       |
| PRACH               | extracted from the time-domain samples          | read from the PRACH U-plane                           |
| DL from `txdataF`   | IDFT and cyclic prefix, written with a TX timestamp | DL U-plane compression, sent by xran at air time |
| analog beams        | RU control (`fh_south_ctrl`, local RF)         | C-plane sections                                      |

### Split 8: `ru_thread()`

```mermaid
flowchart LR
    RF((radio)) -- "time-domain samples" --> ru_thread
    ru_thread -- "UL/mixed slot: DFT, PRACH extraction" --> rxdataF[(rxdataF)]
    ru_thread -- "TX job" --> TX[L1 TX thread]
    TX -- "IDFT + CP, timestamped samples" --> RF
```

`ru_thread()` blocks until the samples of a slot are received; their timestamp
gives the frame and slot. In UL and mixed slots, it converts them to the
frequency domain into `rxdataF` and extracts the PRACH occasions. It then
pushes the TX job. At the end of the TX job, the DL slot is converted to the
time domain and written to the radio with a timestamp in the future.

### Split 7.2: `split7_thread()`

```mermaid
flowchart LR
    ORU((O-RU)) -- "UL U-plane" --> xran
    xran -- "slot complete" --> split7_thread
    split7_thread -- "UL/mixed slot: decompress PUSCH and PRACH" --> rxdataF[(rxdataF)]
    split7_thread -- "TX job" --> TX[L1 TX thread]
    TX -- "C-plane, DL U-plane" --> xran
    xran --> ORU
```

Split 7.2 has its own interface to the gNB (`radio/COMMON/gnb_fhi72_if.h`):
the fronthaul configuration (`split7_config_t`) and the TX callbacks
(`fhi72_transport_t`: precoded data hand-over, C-plane, DL U-plane). At
start-up, the gNB loads the `fhi_72` library, which configures xran (with the
M-plane if used) and starts `split7_thread()`.

`split7_thread()` starts xran and waits for the first SFN wrap, from which
xran exchanges C- and U-plane. It is then paced by xran: a slot is ready when
its UL reception window passed on all xran ports. In UL and mixed slots, it
decompresses the received PUSCH and PRACH IQ (frequency domain, no DFT needed)
per xran port and antenna, then pushes the TX job. If it falls behind, it
skips to the newest slot.

## L1 TX: `tx_func()`

For each TX job, `tx_func()`:

1. sends the Slot.indication: the MAC schedules the slot and returns its
   FAPI requests (DL_TTI, UL_DCI, TX_data, UL_TTI). The UL_TTI jobs are kept
   until the slot is received;
2. triggers the RX job of the received slot (`resp_L1`);
3. in DL and mixed slots, generates the DL slot in the frequency domain
   (`txdataF`, one buffer per baseband port): SSB, PDCCH, CSI-RS, PRS and
   PDSCH, with precoding and digital beamforming;
4. hands the slot to the fronthaul: IDFT and radio write (split 8), or C-plane
   and DL U-plane (split 7.2).

## L1 RX: `rx_func()`

For each RX job of an UL or mixed slot, `rx_func()`:

1. detects PRACH and sends the RACH.indication;
2. processes PUCCH and SRS and sends the UCI and SRS indications;
3. demodulates and decodes PUSCH (UEs grouped for MU-MIMO, symbols and LDPC
   segments in parallel) and sends the CRC and RX_data indications;
4. releases its `rxdataF` slot to the fronthaul thread (`L1_rx_out`).

In DL-only slots, the RX job does nothing.
