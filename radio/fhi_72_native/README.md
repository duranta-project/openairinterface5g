<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Native O-DU Fronthaul Driver

`du_fhlib_native` connects the gNB to an O-RU over the 7.2x split with the [OAI O-DU fronthaul
library](../../fronthaul/du/README.md), without the xran library. Select it in the gNB
configuration and add a `fhi_72_native` section; an example is
[`gnb.band77.mu1.106rb.fhi_native.1x1.conf`](../../targets/PROJECTS/GENERIC-NR-5GC/CONF/gnb.band77.mu1.106rb.fhi_native.1x1.conf).

```
device = { name = "du_fhlib_native"; };
```

It supports one O-RU, up to 4 antennas and short PRACH formats, and no digital beamforming. The
host setup is that of the [xran driver](../../doc/ORAN_FHI7.2_Tutorial.md).

## Options

The last column is the option of the xran driver (section `fhi_72`) with the same purpose.

| Option | Default | Meaning | xran driver |
|---|---|---|---|
| `dpdk_devices` | mandatory | One device, or one for the U-Plane and one for the C-Plane | `dpdk_devices` |
| `ru_addr` | mandatory | O-RU MAC address, or one for the U-Plane and one for the C-Plane | `ru_addr` |
| `worker_core` | mandatory | Core of the DPDK worker | `io_core`; there are no `worker_cores` |
| `mtu` | 9600 | MTU | `mtu`, default 1500 |
| `extra_eal_args` | none | Extra DPDK EAL arguments | `dpdk_iova_mode`, `file_prefix` |
| `comp_type` | `none` | `none`, `bfp`, `blkscale` or `ulaw` | none: BFP if `iq_width` is below 16 |
| `iq_width` | 16 | IQ bit width, also of PRACH. Mandatory with compression | `iq_width`, `iq_width_prach` |
| `comp_hdr_type` | `dynamic` | `static` if the U-Plane has no `udCompHdr`. Mandatory with compression | `comp_hdr_type`, default `static` |
| `cplane_mode` | `slot` | `slot`: one C-Plane message for the symbols of a slot with the same beam, timed from the start of the slot. `symbol`: one per symbol, timed from the symbol | like `slot` |
| `T1a_cp_dl`, `T1a_cp_ul`, `T1a_up` | mandatory | (min, max) in µs, how long before OTA packets are sent | same names |
| `Ta4` | mandatory | (min, max) in µs after OTA. UL packets outside are dropped, also those before the minimum | `Ta4`, whose minimum is not used |
| `prach_eaxc_offset` | mandatory | eAxC of PRACH antenna 0, not below the number of RX antennas | `eAxC_offset` |
| `prach_kbar` | from TS 38.211 | Offset of the PRACH sequence in its PRBs, in int16 | `kbar` |

- The worker polls at SCHED_FIFO priority: `worker_core` must be isolated and used by nothing else, and
  `kernel.sched_rt_runtime_us` set to -1.
- Packets are sent at a symbol start. A T1a window that no symbol start falls in is refused.
- With the OAI O-RU, whose `T2a_cp` applies to every symbol a DL C-Plane message covers, `cplane_mode =
  "slot"` needs a `T2a_cp` maximum of at least the `T1a_cp_dl` maximum plus 13 symbols.
