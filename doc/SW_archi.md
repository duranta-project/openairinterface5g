<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# gNB software architecture

This document gives a high-level overview of the OAI gNB: its components, the
threads that run them, and how data flows between them. More details are in:

- [SW-archi-graph.md](./SW-archi-graph.md): L1 threading, fronthaul splits 8
  and 7.2
- [MAC/scheduler-architecture.md](./MAC/scheduler-architecture.md): MAC
  scheduler
- [F1AP/F1-design.md](./F1AP/F1-design.md), [E1AP/E1-design.md](./E1AP/E1-design.md):
  CU/DU and CU-CP/CU-UP splits
- [NR_NFAPI_archi.md](./NR_NFAPI_archi.md): L1/L2 split with nFAPI

## Components

```mermaid
flowchart LR
    AMF((AMF))
    UPF((UPF))
    RU((RU / radio))

    subgraph CU ["CU"]
        subgraph CUCP ["CU-CP"]
            NGAP --- RRC
            PDCPC["PDCP (SRB)"]
        end
        subgraph CUUP ["CU-UP"]
            GTPN3["GTP-U (N3)"] --- SDAP --- PDCPU["PDCP (DRB)"]
        end
    end
    subgraph DU ["DU"]
        RLC --- MAC --- L1["L1 (PHY)"] --- FH["fronthaul (split 8 / 7.2)"]
    end

    AMF -- N2 --- NGAP
    UPF -- N3 --- GTPN3
    RRC -- "E1 (bearer contexts)" --- CUUP
    RRC -- "F1-C (UE contexts, RRC messages)" --- MAC
    PDCPC -- "F1-C" --- RLC
    PDCPU -- "F1-U (GTP-U)" --- RLC
    FH --- RU
```

The gNB is built around the 3GPP interfaces between its parts, also when it
runs as one process:

- **Monolithic** (`nr-softmodem`): all components in one process. RRC still
  talks to the MAC with F1AP messages and to the user plane with E1AP messages,
  passed as function calls or ITTI messages instead of over SCTP.
- **CU/DU split** (F1): `nr-softmodem` runs as CU or DU depending on its
  configuration. The DU holds RLC, MAC and L1; the CU holds RRC, PDCP, SDAP and
  the core network interfaces. F1-C carries control messages over SCTP, F1-U
  user data over GTP-U.
- **CU-CP/CU-UP split** (E1): `nr-cuup` runs the user plane (SDAP, PDCP for
  DRBs, GTP-U), controlled by the CU-CP over E1.
- **L1/L2 split** (nFAPI): L1 runs as PNF, MAC and above as VNF.

## Threads and timing

The gNB has two kinds of threads:

- **real-time threads**, paced by the radio, slot by slot: the fronthaul
  thread and the L1 TX/RX threads. They call into the MAC scheduler, and the
  MAC into RLC.
- **event-driven threads**: ITTI tasks for the control plane (RRC, NGAP,
  F1AP, E1AP, XnAP/X2AP, SCTP), PDCP and GTP-U threads for the user plane, and
  a time manager ticking the RLC and PDCP clocks every ms.

```mermaid
flowchart LR
    FH["fronthaul thread
    (ru_thread / split7_thread)"]
    TX["L1_tx_thread: tx_func"]
    RX["L1_rx_thread: rx_func"]
    MAC["MAC scheduler"]

    FH -- "TX job (L1_tx_out)" --> TX
    TX -- "RX job (resp_L1)" --> RX
    RX -- "rxdataF slot free (L1_rx_out)" --> FH
    TX -- "Slot.indication" --> MAC
    MAC -- "DL/UL requests" --> TX
    RX -- "UL indications" --> MAC
    TX -- "DL slot" --> FH
```

Per slot:

1. The **fronthaul thread** waits for the received slot: time-domain samples
   from the radio in split 8, frequency-domain IQ from xran in split 7.2. It
   brings UL and mixed slots to the frequency domain (`rxdataF`) and pushes a
   TX job for the slot `sl_ahead` slots later.
2. The **L1 TX thread** runs the MAC scheduler for that TX slot, triggers the
   RX processing of the received slot, generates the DL slot and hands it to
   the fronthaul.
3. The **L1 RX thread** processes the received UL slot and gives the results
   to the MAC. It then releases the `rxdataF` slot to the fronthaul thread, so
   that at most `RU_RX_SLOT_DEPTH` UL slots are in flight.

TX and RX run in parallel; each processes its slots in order. The heavy
processing (DFT/IDFT, PUSCH symbols, LDPC segments, U-plane compression) is
spread over thread pools.

## L1 (PHY)

- **TX**: from the MAC requests, L1 generates the DL slot in the frequency
  domain, one buffer per baseband port: SSB, PDCCH, CSI-RS, PRS and PDSCH,
  with precoding and digital beamforming. The fronthaul then does the IDFT and
  sends time-domain samples to the radio (split 8), or compresses the IQ and
  sends it as O-RAN U-plane packets, with C-plane for beams (split 7.2).
- **RX**: L1 processes PRACH, PUCCH, SRS and PUSCH (channel estimation,
  equalization, demodulation, LDPC decoding) of the jobs that the MAC
  scheduled for that slot.

See [SW-archi-graph.md](./SW-archi-graph.md) for the threads and the
differences between splits 8 and 7.2.

## L1/MAC interface (FAPI)

L1 and MAC exchange FAPI messages, through the `gNB->if_inst` callbacks:

- **DL**: once per slot, L1 sends a Slot.indication; the MAC scheduler
  answers with the DL_TTI, UL_DCI, TX_data and UL_TTI requests of that slot.
  L1 uses the first three to build the DL slot, and keeps the UL_TTI request
  until the slot is received.
- **UL**: L1 sends RACH, UCI, SRS, CRC and RX_data indications as their
  results become available.

When L1 and MAC run in the same process, the callbacks are the MAC handlers
(`nr_mac_handle_*()`); in a PNF, they send the messages over nFAPI to the VNF.

## MAC

The MAC scheduler runs once per slot, under the MAC scheduler lock, from the
Slot.indication. It schedules the common channels (MIB, SIBs, paging, PRACH),
periodic resources (CSI-RS, CSI reports, SRS, SR, measurement gaps), random
access, then UE-specific UL and DL traffic. UE-specific scheduling is a
pipeline of exchangeable policies: candidate selection, rank and precoder,
beam, time-domain allocation, MCS, RB allocation; see
[scheduler architecture](./MAC/scheduler-architecture.md).

The MAC pulls DL data from RLC when building transport blocks, and pushes
received UL data to RLC. UL indications update the HARQ, power control, CSI and
buffer status state used by the next scheduling decisions.

## RLC, PDCP and SDAP

- **RLC** keeps per-UE entities (TM, UM, AM), as a library under a mutex. The
  MAC queries their buffer status, pulls PDUs for DL and delivers received
  PDUs. RLC delivers SDUs to PDCP (or, in a DU, to F1).
- **PDCP** is also a library under a mutex. In TX, it ciphers and protects
  SDUs from SDAP (DRBs) or RRC (SRBs), then passes the PDUs to RLC through a
  queue and a dedicated thread (or to F1-U in a CU). In RX, PDUs from RLC are
  queued to another thread, which deciphers and checks them before delivering
  the SDUs to SDAP or RRC.
- **SDAP** maps QoS flows to DRBs, between PDCP and GTP-U on N3. Without a
  core network, the gNB can exchange user data with a TUN interface instead.

```mermaid
flowchart LR
    UPF((UPF)) <-- "N3 (GTP-U)" --> SDAP <--> PDCP <-- "queue + thread
    (F1-U if split)" --> RLC <--> MAC <--> L1 <--> FH[fronthaul] <--> RU((RU))
```

## Control plane

RRC is an ITTI task, driven by events: NGAP (from the AMF), F1AP (from the
DU), E1AP (from the CU-UP), XnAP/X2AP (from other base stations) and NRPPa
messages, and timers. It holds the UE contexts and drives the procedures
(connection setup, reconfiguration, PDU sessions, handover, release):

- it configures RLC and MAC through F1 UE context messages, and sends RRC
  messages through F1 DL RRC message transfers,
- it sets up PDCP, SDAP and GTP-U bearers through E1 bearer contexts,
- it talks to the core network through NGAP.

NGAP, F1AP, E1AP, XnAP and X2AP are ITTI tasks; SCTP connections are handled
by the SCTP task.

## GTP-U

GTP-U is a library: each instance (N3, and F1-U with a CU/DU split) has a UDP
socket and a receiver thread. Tunnels map a TEID to a (UE, bearer) pair and to
a callback, which the receiver thread calls for each incoming packet: SDAP on
N3, PDCP in the CU-UP and RLC in the DU on F1-U. Outgoing packets are sent
directly from the calling thread.
