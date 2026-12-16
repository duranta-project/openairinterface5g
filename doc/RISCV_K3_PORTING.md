# RISC-V (Spacemit K3 pico-ITX) port — notes for users of this branch

Branch `riscv-k3-port`. Target: NR softmodem on a **Spacemit K3 pico-ITX** board
(8x X100 cores + 8x A100 cores) with an OXGRF PCIe SDR as the UE.

Everything described here is compiled in only for `__riscv`; on x86/ARM the stock
upstream behaviour is unchanged (verified by building `nr-softmodem` on both
architectures).

## 1. Build

```sh
cd cmake_targets
./build_oai --ninja --gNB            # add --nrUE / -w USRP as needed
```

The RISC-V vector (RVV) kernels and the A100/TCM paths are selected at compile
time (`#if defined(__riscv)` / `__riscv_vector`), nothing to configure.

`build_oai` builds everything, including the libraries `nr-softmodem` loads at run
time (`liboai_usrpdevif.so` for the radio, `libldpc.so` / `libdfts.so` for the
kernels; they are `dlopen`ed, so they are *not* link dependencies of the binary).
If you only change a file that goes into one of them, `make nr-softmodem` will not
relink it — rebuild the plug-in explicitly, then restart the gNB:

```sh
cd cmake_targets/ran_build/build
make nr-softmodem oai_usrpdevif ldpc ldpc_orig dfts coding -j8
```

## 2. Recommended start-up

```sh
cd cmake_targets/ran_build/build
OAI_USRP_WT_CORE=7 ./nr-softmodem -O ../../../targets/PROJECTS/GENERIC-NR-5GC/CONF/gnb.sa.band78.fr1.106PRB.usrpb210.conf \
               -E --usrp-tx-thread-config 1
```

All tuning, **including the core placement**, comes from the `k3_tuning` section of
the configuration file (section 4); every key there can still be overridden from
the environment / command line (see the table in section 4).

`--usrp-tx-thread-config 1` enables the dedicated USRP transmit thread.  Two
core-placement settings are environment variables rather than configuration keys,
because they are needed before the configuration file is parsed:

| variable | meaning | value used on K3 |
|---|---|---|
| `OAI_USB_IRQ_CPU` | core the xhci (USB) interrupts are pinned to (`-1` = do not pin), see section 3 | `7` |
| `OAI_USRP_WT_CORE` | core of the USRP transmit (write) thread (`-1` = do not pin); built-in default `7` | `7` |

`OAI_USRP_WT_CORE` is read when the USRP is opened, which happens *before* the
configuration file is parsed, so it cannot live in `k3_tuning`; keep it on the
command line.

The A100 cores of the decode pool are selected with `k3_tuning.fec_a100_core0`
(see section 4); the pool then takes **every other** core from there
(`8` -> cpu8,10,12,14), because each pair of A100 cores shares one TCM bank pair
and only the near bank is fast.  `OAI_LDPC_DEC_CORES` can be used instead to give
an explicit list of decode cores.

Banked TCM needs no switch of its own: the decoder takes its working set from the
near TCM bank pair of whichever A100 core runs it, and falls back to a 128-byte
aligned heap buffer when it runs on an X100 core (cpu < 8) or when that bank pair
is already taken.  So the TCM is used exactly when the decode pool is enabled.  With
`fec_a100 = 4` the running gNB shows one `/dev/tcm` mapping:

```sh
grep tcm /proc/$(pgrep -f 'nr-softmodem -O' | head -1)/maps
```

## 3. Host setup after every boot

Two host-side settings are needed; neither is part of `nr-softmodem`, so run the
helper once after boot as root:

```sh
sudo ./tools/k3_platform_setup.sh
```

* **Real-time throttling must be off** (`/proc/sys/kernel/sched_rt_runtime_us = -1`).
  With the default 95% budget the L1 threads are throttled once per second.
* **USRP USB interrupts** are pinned to `OAI_USB_IRQ_CPU` (default `7`,
  `-1` = do not pin).  The RU thread pool lives on core 2, so the two must not
  share a core.

Threads that have to run on the A100 cores (cpu8..15) must register themselves by
writing their PID to `/proc/set_ai_thread` *before* they start working.

## 4. Configuration: where every K3 parameter is written

Everything this branch needs lives in the gNB configuration file, in two places,
plus two environment variables that have to be set before the file is parsed:

| what | where it is written |
|---|---|
| scheduler caps, A100 decode pool, L1 thread pools | `k3_tuning` — a section added by this branch, inside the gNB entry (4.1) |
| RU (fronthaul FEP) thread pool | `ru_config`, the standard `RUs` section; this branch replaces `tp_cores` / `num_tp_cores` with `tp_cores_tx` / `tp_cores_rx` (4.2) |
| core of the USRP write thread, USB interrupt pinning | environment `OAI_USRP_WT_CORE`, `OAI_USB_IRQ_CPU` — see section 2 (they are read before the configuration file) |

### 4.1 `k3_tuning`

Put it inside the gNB entry of the configuration file:

```
gNBs = (
{
    ...
    k3_tuning = (
    {
      ul_max_mcs     = 21;
      ul_short_mcs   = -1;
      ul_short_sym   = 4;
      fec_a100       = 4;
      fec_a100_core0 = 8;
      dl_max_mcs     = 27;
      pucch_max      = 8;
      tpool_tx_cores = "1";
      tpool_rx_cores = "5,0";
    }
    );
} );
```

| key | meaning | default | recommended |
|---|---|---|---|
| `ul_max_mcs` | hard cap on the MCS of new UL transmissions (`-1` = no cap) | `-1` | `21` — the scheduler otherwise walks into the MCS 22 waterfall |
| `ul_short_mcs` | separate MCS cap for short UL grants (`-1` = off) | `-1` | `-1` |
| `ul_short_sym` | a grant of at most this many symbols counts as "short" | `-1` | `4` |
| `fec_a100` | number of A100 cores used to decode UL LDPC (`0` = disabled) | `-1` | `4` (`cpu8,10,12,14`, one core per TCM pair) |
| `dl_max_mcs` | hard cap on the DL MCS (`-1` = no cap) | `-1` | `27` |
| `pucch_max` | max HARQ-ACK bits per PUCCH (`0` = upstream default 2) | `-1` | `8` |
| `fec_a100_core0` | first A100 core of the decode pool (8..15); the pool takes **every other** core from there | `-1` | `8` -> cpu8,10,12,14 |
| `tpool_tx_cores` | cores of the L1 pool that runs the **DL** chain (LDPC encode, DL symbol processing), as a core list string | `""` | `"1"` |
| `tpool_rx_cores` | cores of the L1 pool that runs the **UL** chain (channel estimation, demodulation), as a core list string | `""` | `"5,0"` |

Every key except the two pool core lists can be overridden from the command line /
environment (`OAI_UL_MAX_MCS`, `OAI_UL_SHORT_MCS`, `OAI_UL_SHORT_SYM`,
`OAI_FEC_A100`, `OAI_DL_MAX_MCS`, `OAI_PUCCH_MAX`, `OAI_FEC_A100_CORE0`); the
environment wins over the configuration file, which wins over the default above.
`tpool_tx_cores` / `tpool_rx_cores` are read from the configuration file only; a
missing list falls back to `--thread-pool`.  The section is optional — when it is
absent the log says `No K3 tuning configuration found`.

### 4.2 `ru_config` — the RU thread pool

The RU (fronthaul FEP) pool is one task pool whose tasks are routed per direction:
the workers of the `tp_cores_tx` list run the feptx (DL transmit) tasks and the
workers of the `tp_cores_rx` list run the fep (UL receive) tasks, so a saturated
downlink cannot stall the uplink FEP.  The number of workers of a direction is the
length of its list — upstream's `num_tp_cores` is gone, there is no separate count
key.  In the `RUs` section of the same configuration file:

```
  ru_thread_core = 2;
  tp_cores_tx = (3);           # DL FEP (feptx) worker   -> cpu3
  tp_cores_rx = (4,6);         # UL FEP (fep)    workers -> cpu4, cpu6
```

| key | meaning | recommended |
|---|---|---|
| `tp_cores_tx` | cores of the RU pool that run the **DL** FEP tasks (feptx) | `(3)` |
| `tp_cores_rx` | cores of the RU pool that run the **UL** FEP tasks (fep) | `(4,6)` |
| `ru_thread_core` | core of `ru_thread` (upstream key) | `2` |

### 4.3 The three pools and the cores they own

The branch runs three RT thread pools, and **each of them is split per direction**,
so that the downlink can never take the workers away from the uplink:

| pool | DL tasks | UL tasks | cores (K3) | configured in |
|---|---|---|---|---|
| L1 `Tpool_tx` | LDPC encode, DL symbol processing | — | `1` | `k3_tuning.tpool_tx_cores` |
| L1 `Tpool_rx` | — | channel estimation, demodulation | `5,0` | `k3_tuning.tpool_rx_cores` |
| RU pool | FEP transmit (feptx) | FEP receive (fep) | `3` / `4,6` | `ru_config.tp_cores_tx` / `tp_cores_rx` |

On top of those, `ru_thread` runs on `2`, `L1_rx_thread` on `0`, `L1_tx_thread` on
`1`, the USRP write thread on `5` (`OAI_USRP_WT_CORE`) and the xhci interrupts on
`7` (`OAI_USB_IRQ_CPU`); the A100 decode pool takes `8,10,12,14`
(`k3_tuning.fec_a100_core0`).  The two L1 pools exist on every RISC-V build and the
split has no switch.

