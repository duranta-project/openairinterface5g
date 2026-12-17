<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# O-DU Fronthaul Library

The O-DU side of the 7.2x split. It is built on the same `fronthaul/common` primitives
(`fh_io`, `fh_eal`, `fh_recv`, `fh_send`, `fh_timer`, `fh_symbol`) and `xran_pkt` packet code as the O-RU library in
`fronthaul/oru`. It supports one carrier with one numerology, in TDD or FDD.

## Components

```mermaid
graph TD
    app["Application"]
    subgraph api ["Fronthaul API"]
        du_fh["du_fh"]
    end
    subgraph internals ["O-DU fronthaul internals"]
        du_tx["du_tx_scheduler"]
        du_rx["du_packet_processor"]
    end
    subgraph fronthaul_common ["Fronthaul Common (common/)"]
        fh_io["fh_io (ports, flows, framing)"]
        fh_rx["fh_recv (RX)"]
        fh_tx["fh_send (TX)"]
        fh_timer["fh_timer (Clock)"]
    end
    xran_api["xran_pkt_api (common/xran_pkt/)"]
    dpdk[("DPDK / NIC")]

    app --> du_fh
    du_fh --> fh_io
    du_fh --> du_tx
    du_fh --> du_rx
    fh_io --> fh_rx
    fh_io --> fh_tx
    fh_io --> fh_timer
    du_tx --> xran_api
    du_rx --> xran_api
    fh_rx --> dpdk
    fh_tx --> dpdk
```

- `du_tx_scheduler`: queues DL C-Plane, DL U-Plane and UL C-Plane per symbol, and sends each
  packet when its time comes.
- `du_packet_processor`: collects UL U-Plane and PRACH packets into per-symbol jobs.
- `du_fh`: the public API in `du_fh.h`. It ties the timer to the scheduler and the packet
  processor, and routes received packets.

## Threading

A single worker core (`worker_core`) polls the NIC and runs `fh_timer`, at SCHED_FIFO priority
`worker_rt_priority` if it is set; the core must then be used by nothing else. On every symbol tick it
closes the UL receive windows that have expired and transmits the TX packets queued for that
symbol. The application threads that queue TX work build those packets themselves and hand them
to the worker through one intake ring; the worker files them on a calendar wheel of send symbols
and only sends them. The worker also registers the UL receive expectations, from the UL C-Plane it
sends, so the receive side is touched by the worker alone. Application threads read completed UL
jobs through the API.

With two DPDK ports, the U-Plane goes out on the first and the C-Plane on the second, and likewise
for two RU MAC addresses; with one, it serves both planes. Every configured port receives.
The order between the planes holds up to the NIC: a port that refuses packets delays its own plane only.

The timer also produces one event per OTA slot, DL or UL, once that slot's UL receive window has
closed. `du_fh_wait_slot()` blocks on it, which gives the application a slot clock that matches
the vendor library's per-slot callback. When `DU_FH_MAX_SLOT_BACKLOG` or more events are
pending, it skips the oldest until fewer are left. After `du_fh_stop()` it returns -1, so a thread blocked in it
can finish.

## Timing

Times are configured in microseconds. Packets are sent at a symbol start, the first one within the T1a
window; a window without one is refused. Symbols and slots in the API
are absolute, counted from the GPS epoch (`fh_absolute_symbol()`). The clock starts in
`du_fh_start()`, so work can be queued as soon as it returns.

OTA is the packet's symbol, or for the C-Plane the start of its slot unless `cplane_per_symbol` is set.

| Traffic | Sent or accepted | Window |
|---|---|---|
| DL C-Plane | sent `T1a_cp_dl_max` before OTA | `T1a_cp_dl` |
| DL U-Plane | sent `T1a_up_max` before OTA, never before its C-Plane | `T1a_up` |
| UL C-Plane, PRACH C-Plane | sent `T1a_cp_ul_max` before OTA | `T1a_cp_ul` |
| UL U-Plane, PRACH | accepted `Ta4_min` to `Ta4_max` after OTA | `Ta4` |

Work queued after its send time is dropped and counted (`dl_cplane_too_late`,
`ul_grant_too_late`), and so is work queued too far ahead for the wheel (`too_far_ahead`). A
packet that reaches the worker after its send symbol was sent is dropped and counted (`tx_late`).
Packets received outside `Ta4` are dropped and counted as early or late.

## DL

`du_fh_schedule_dl()` queues one or more consecutive DL symbols of a slot for all antennas. They
share a list of sections, each a PRB range with its own beam ID. The library sends one C-Plane
section type 1 message per section and antenna, whose `numSymbol` covers all symbols of the call,
and U-Plane packets split to fit the MTU. Symbols with different sections or beams need a call each. U-Plane is
compressed with `comp_type` (BFP, block scaling or µ-law) unless it is none, and the C-Plane
`udCompHdr` carries the configured compression. The packets are built during the call, so the IQ buffers can be reused as soon as it
returns.

The C-Plane releases the U-Plane. The symbols of a call are queued whole or not at all, and refused
when their C-Plane send symbol has passed. The C-Plane is timed against the start of the slot, or against the first
symbol of the call with `cplane_per_symbol`. An antenna's U-Plane is never sent before its C-Plane: in the
same send symbol it goes after it, and when the C-Plane is dropped on the way (late, or its send
symbol full) the U-Plane is dropped with it (`uplane_without_cplane`).

## UL

`du_fh_schedule_ul()` queues the UL C-Plane (section type 1) for one or more consecutive symbols of a slot
of an antenna, one message per section. The
packet processor expects what the C-Plane sent, not what was asked for: just before the worker
sends a UL C-Plane message, it reads the message and registers its symbols, eAxC, sections, PRBs
and compression. A grant that never leaves expects nothing. Received U-Plane must match an
announced eAxC, section and PRB range; anything else is dropped and counted
(`uplane_not_announced`). UL jobs become ready strictly in symbol order: a job once all its
announced PRBs have arrived, any job once its `Ta4` window closes, and an empty job for a symbol
nothing was announced for once its OTA has passed. Anything still missing is zero.
`du_fh_read_ul_iq_upto()` returns ready jobs in symbol order, only up to a given symbol, and
never blocks.

`du_fh_schedule_prach()` queues the PRACH C-Plane (section type 3) for an occasion on the
antenna's PRACH eAxC (`prach_eaxc_offset` + antenna). When it is sent, the packet processor
registers the occasion as the message describes it. It adds up the repetitions over the
occasion's symbols, and the job is ready when the window of its last symbol closes.
`du_fh_read_prach_iq_upto()` returns the 139 PRACH subcarriers starting at `kbar`, for an
occasion starting at or before a given symbol, and never blocks.

## Tests

`ctest -L fronthaul` runs the unit tests in `tests/`, and the O-DU to O-RU loopback tests in
`fronthaul/tests/`. Those wire this library's TX scheduler and packet processor to the O-RU
packet processor in one process, and check DL, UL and PRACH IQ with and without BFP
compression (`ctest -L du_oru`).
