<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Fronthaul common libraries

This directory contains the logic shared across the fronthaul stack components.

## Components

- **`fh_eal`**: Initializes the DPDK EAL on the library's worker core and one more, and gives the other cores
  back to the application.
- **`fh_io`**: Sets up the DPDK ports, the flow rules that steer the peer's eCPRI frames to the RX queue, the mbuf
  pools, and `fh_recv`, `fh_send` and `fh_timer`. It adds the Ethernet header to outgoing packets (`fh_io_send`) and
  strips it from incoming ones (`fh_io_ecpri_message_type`).
- **`fh_recv`**: Provides `fh_recv_cb` -a callback at packet reception.
- **`fh_symbol`**: Arithmetic on absolute symbols: frame, slot and symbol numbers, header timing differences,
  microseconds to symbols.
- **`fh_histogram`**: Histograms of packet timing relative to the receive windows, for the statistics.
- **`fh_send`**: Provides `fh_send_immediate` - a way to send fronthaul packets immediately - and `fh_send_ordered`,
  which keeps the packets the NIC refuses in a backlog and sends new ones after it; `fh_send_flush` retries the backlog.
- **`fh_timer`**: Provides `fh_timer_cb` - a callback at each symbol.

## Threading

Callbacks `fh_recv_cb` and `fh_timer_cb` are executed from the same thread. This makes the design of the packet processor simpler by
serializing timer and packet RX events. The functions registered to these callbacks should be very fast to prevent blocking the CPU
for too long.

`fh_send_immediate` does not require a dedicated CPU and instead uses locking to allow immediate sending from many cores at the same time. It does not support delayed sending of packets. All delays need to be handled by the application.

When `fh_io` is set up with `retry_refused`, it sends with `fh_send_ordered` and the receive poll loop calls `fh_send_flush`
on every iteration, so refused packets go out, in order, as soon as the NIC takes them.
