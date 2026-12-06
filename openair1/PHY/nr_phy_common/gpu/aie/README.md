# Inner RX on the AMD XDNA NPU (AIE2P)

`libinner_rx_aie.so` runs the inner receiver of the gNB's PUSCH and the UE's PDSCH on the NPU of AMD Ryzen AI processors:
- matched filter with the PTRS phase correction;
- LLRs;
- layer demapping;
- descrambling into the codeword buffer.

It plugs into the PHY through the generic inner-RX offload interface (`openair1/PHY/nr_phy_common/inc/nr_inner_rx_offload.h`), the same one the CUDA/HIP (`_gpu`) and OpenCL (`_cl`) modules use. It is selected at run time with `--loader.inner_rx.shlibversion _aie`.

**gNB and UE.** Both call the offload interface with a slot's batch of symbols:
- **gNB PUSCH** (`NR_TRANSPORT/nr_ulsch_demodulation.c`, `pusch_irx_offload`): the symbols of a single-UE PUSCH without UCI; the PHY's `rxdataF` is gathered into the module's staging (in place reads are an option, §6.4).
- **UE PDSCH** (`NR_UE_TRANSPORT/nr_dlsch_demodulation.c`, `nr_pdsch_irx_offload`): all data symbols of a PDSCH on a contiguous allocation (type 1), DMRS, PTRS and CSI-RS REs excluded through the RE maps. The UE's `rxdataF` is a per-slot stack array, so the PHY gathers each symbol into the module's staging. The CPU path runs instead while the UE scope is open, for non-contiguous allocations, and for what the module declines.

Both use the CPU receivers' output shift and settings, so the module computes what `nr_inner_rx` would.

**Goal:** offload the CPU, not beat it. The target is the Ryzen AI P185 Embedded: same NPU, slower CPU cores.
- **Slot budgets:** for a gNB, 2.5 ms per slot is acceptable; a UE needs the inner RX done in about 500–625 µs.
- **Validation:** BLER is the criterion that matters.

**Status (2026-12-03):** working and validated, on branch `inner-rx-offload` of duranta-project/openairinterface5g.

## Contents

1. [What runs where](#1-what-runs-where)
2. [Machine and toolchain](#2-machine-and-toolchain)
3. [Building](#3-building)
4. [Running and checking](#4-running-and-checking)
5. [Benchmarking](#5-benchmarking)
6. [Architecture](#6-architecture)
7. [Current results](#7-current-results)
8. [Known limits and leads](#8-known-limits-and-leads)
9. [Gotchas](#9-gotchas)
10. [References](#10-references)

## 1. What runs where

| Case | On the NPU | Exactness vs the CPU path |
|---|---|---|
| 1 layer, QPSK–256QAM, 1/2/4 Rx | yes | bit-exact |
| 2 layers, QPSK, 2/4 Rx | yes | bit-exact |
| 2 layers, 16QAM, 2/4 Rx | yes | **not** bit-exact; BLER-identical (see §6.5) |
| 2 layers, 64/256QAM | no, stays on the CPU | — |
| 3 Rx, more than 4 Rx, more than 2 layers | no, stays on the CPU | — |

`nr_irx_supported()` decides what goes to the NPU; anything it declines is processed on the CPU as usual. 2-layer 64/256QAM stays on the CPU because the production L-best detector uses an fp32 MMSE seed with divisions, and AIE2P has no fp16 (only bf16/bfp16). Porting it means a fixed-point seed validated by BLER, which hasn't been started.

## 2. Machine and toolchain

hafnium (172.21.16.59): Minisforum MS-S1 MAX, **AMD Ryzen AI Max+ 395** (Strix Halo, 16 Zen 5 cores), Ubuntu 24.04.

| Component | Version on hafnium |
|---|---|
| NPU | RyzenAI-npu5, `aie2p`, 8 columns x 6 rows: shim, memtile, 4 compute rows; 32 compute tiles |
| Kernel driver | amdxdna in Linux 7.0.0 (`amdxdna-dkms 7.0.0-rc1`); `/dev/accel/accel0`, the user must be in group `render` |
| NPU firmware | 1.1.2.65 |
| XRT | 2.25.0 (`libxrt-dev`, `libxrt-npu2`, `libxrt-utils-npu`) |
| mlir-aie (IRON) | `~/mlir-aie` (v1.3.1, wheels `mlir-aie 0.0.1.2026033104`), set up with `utils/quick_setup.sh`, venv `ironenv/` |
| Peano (llvm-aie) | 21.0.0.2026040201, target `aie2p-none-unknown-elf` (no Chess compiler needed) |

Check the device with `xrt-smi examine` (it lists the NPU) and `xrt-smi validate`.

## 3. Building

Prerequisites are XRT and an mlir-aie checkout with its `ironenv` (the IRON Python bindings, `aiecc.py` and Peano). Then:

```bash
mkdir build && cd build
cmake .. -GNinja -DENABLE_PHY_AIE=ON -DAIE_MLIR_AIE_DIR=$HOME/mlir-aie -DENABLE_TESTS=ON
ninja generate_T            # first build only: avoids a T_IDs.h race
ninja nr_ulsim inner_rx_aie test_irx_aie
```

The CMake code is in `openair1/PHY/nr_phy_common/CMakeLists.txt` (`ENABLE_PHY_AIE`). Besides the host module, it builds the NPU binaries into `build/nr_irx_aie/`:

- **Kernel objects:** Peano compiles `nr_irx_aie_kernel.cc` three times, with `-DNRX=4 -DNL=1|2|12`, into `nr_irx_aie_kernel_4l{1,2,12}.o`. `NL=12` is both receivers in one object (the combined design, §6.6), compiled with `-Os` to fit the program memory.
- **Designs:** for each layer count (1, 2, 12) and array size (`1x1 4x1 4x4`), `python3 nr_irx_aie.py 4 <layers> <cols> <rows>` writes `irx4l<L>c<C>r<R>.mlir`. `aiecc.py --dynamic-objFifos` compiles it to `irx4l<L>c<C>r<R>.xclbin` and `irx4l<L>c<C>r<R>_insts.bin`, with logs in `irx4l*.log`.

The full NPU build takes a few minutes. To try another array size, add it to `AIE_ARRAYS` in the CMake file. Other values of `NRX` would need the host side changed too: it is a compile-time constant there.

## 4. Running and checking

### Environment variables

| Variable | Default | Meaning |
|---|---|---|
| `NR_IRX_AIE_DIR` | `nr_irx_aie/` next to the module | directory of the `.xclbin` / `_insts.bin` files |
| `NR_IRX_AIE_COLS`, `NR_IRX_AIE_ROWS` | 4, 4 | which design to load (it must have been built) |
| `NR_IRX_AIE_ARENA_MB` | 0 | size of a host-only buffer serving `alloc_host`, so that the NPU reads the PHY's `rxdataF` in place (§6.4); 0: none, staging copies |
| `NR_IRX_AIE_KEEPALIVE_US` | 500 | an empty NPU run after that much idle time keeps the NPU awake (§6.6); 0 disables it |
| `NR_IRX_AIE_COMBINED` | 1 | use the combined design (both receivers, §6.6) when its xclbin is there; 0 loads a design per layer count |

### Module test

```bash
cd build
ctest -R test_irx_aie                     # or directly, with timings:
NR_IRX_AIE_DIR=$PWD/nr_irx_aie ./openair1/PHY/nr_phy_common/tests/test_irx_aie
```

`tests/test_irx_aie.c` calls the module through the offload interface and compares it with the production CPU receivers.
- **Input:** 5 symbols of 273 PRB per batch:
  - two without RE map;
  - one with a PTRS-like map;
  - one DMRS type-1 symbol (every other RE);
  - a 3-RE one.
- **Cases:** amplitudes from normal to clipped, 1/2/4 Rx, QPSK–256QAM for 1 layer, QPSK/16QAM for 2 layers.
- **Batch:** four PUSCHs of different layers, modulations, Rx and sizes in four contexts, submitted and flushed in one run, against each context's own run.
- **RX paths:** "staging" (RX copied into the module's buffer) and "in place" (RX read from `alloc_host` memory, like the PHY's `rxdataF`).
- **Pass criterion:** every LLR equal to the CPU's, except 2-layer 16QAM, which passes if fewer than 0.1% of the bits the CPU is confident about (|LLR| ≥ 16) change sign.
- **Output:** each line gives the best and median wall time of 20 runs and, in brackets, the host process CPU time (best / median).
- **Exit status:** 77 (skipped) when no usable NPU is found.

### In nr_ulsim

```bash
cd build
export NR_IRX_AIE_DIR=$PWD/nr_irx_aie
# 1 layer, 4 Rx, 273 PRB, 256QAM (MCS table 2, MCS 25)
taskset -c 6,7 ./nr_ulsim -n 300 -s 40 -S 40 -R 273 -r 273 -q 1 -z 4 -P -Y 7 -m 25 --loader.inner_rx.shlibversion _aie
# 2 layers, 16QAM (MCS 5 of table 2), 2 UE antennas
taskset -c 6,7 ./nr_ulsim -n 300 -s 40 -S 40 -R 273 -r 273 -q 1 -z 4 -P -Y 7 -m 5 -y 2 -W 2 -D lbest --loader.inner_rx.shlibversion _aie
```

Drop `--loader.inner_rx.shlibversion _aie` for the CPU baseline. `-P` prints the timing table: "RX PUSCH Symbol Processing time" is the inner RX, which the module replaces. `-Y 7` gives the PHY one thread-pool worker on core 7, with the main thread on core 6.

The module prints one line at start-up, e.g. `[inner_rx_aie] RyzenAI-npu5: single layer and 2-layer QPSK / 16QAM, 4 x 4 cores, 4 Rx design, chunks of 256 REs; RX staged by the host` (`RX from rxdataF in alloc_host memory` with `NR_IRX_AIE_ARENA_MB`). If it can't run a case, the PHY logs it and falls back to the CPU.

### In nr_dlsim (UE)

```bash
cd build
export NR_IRX_AIE_DIR=$PWD/nr_irx_aie
# 1 layer, 4 Rx, 273 PRB, 256QAM (MCS table 2, MCS 25)
taskset -c 6,7 ./nr_dlsim -n 200 -R 273 -b 273 -q 1 -e 25 -x 1 -y 1 -z 4 -s 40 -S 40.1 -P --loader.inner_rx.shlibversion _aie
# 2 layers, 16QAM
taskset -c 6,7 ./nr_dlsim -n 200 -R 273 -b 273 -q 1 -e 9 -x 2 -y 2 -z 4 -s 40 -S 40.1 -P --loader.inner_rx.shlibversion _aie
```

"RX_PDSCH_STATS" is the inner RX of the slot. The UE's CPU stages (`DLSCH_LLR_STATS` and the others under it) show 0 trials when the module takes the slots. With `-n 1`, `nr_dlsim` writes the codeword LLRs to `rxF_llr.m`, so comparing that file with and without the module checks bit-exactness. `nr_dlsim` and `nr_ulsim` run a gNB and a UE in one process: the module is initialized for the larger of their sizes.

### BLER validation

Any change to the kernels needs a seeded SNR sweep with and without the module. With `OAI_RNGSEED` fixed, both runs see the same noise, so the error counts must match point for point (or, for a deliberately non-bit-exact change, at least not get worse):

```bash
OAI_RNGSEED=1234 ./nr_ulsim -n 200 -R 273 -r 273 -q 1 -z 4 -P -Y 7 -m 10 -y 2 -W 2 -D lbest -s 7.4 -S 9.2
OAI_RNGSEED=1234 ./nr_ulsim -n 200 -R 273 -r 273 -q 1 -z 4 -P -Y 7 -m 10 -y 2 -W 2 -D lbest -s 7.4 -S 9.2 \
  --loader.inner_rx.shlibversion _aie
```

SNR steps are 0.2 dB. Pick the range around the waterfall, so most points have neither 0 nor all errors. Also cover a fading channel (e.g. `-g A,l,10`, TDL-A) and 2 Rx (`-z 2`).

## 5. Benchmarking

- **Use slot-level numbers.** Per-stage timers in `nr_ulsim` are noisy from run to run; compare runs of 300+ slots and repeat each. For host CPU load, use `/usr/bin/time -f "%U+%S"` on the whole run. Only the *difference* between CPU and module runs means anything, since the total includes the channel simulation.
- **The module test isolates the module** (5 symbols per run, best and median of 20). It is the right tool for kernel and DMA changes; `nr_ulsim` is for end-to-end numbers.
- **Idle wake-up.** The NPU drops out of its active state within milliseconds of idle, and the next run then starts 300–600 µs late. `nr_ulsim` leaves ~5 ms between slots, so without the keep-alive every slot pays this. Always say whether `NR_IRX_AIE_KEEPALIVE_US` was on.
- **Power mode.** `xrt-smi configure --pmode performance|turbo` (sudo) gave only 3–14%; the measurements here use the default mode.
- **No cycle counter.** Peano for aie2p has no `get_cycles`. Kernel time is estimated by difference: a no-op kernel, or the same run with 1, 4 and 16 cores.
- **Core scaling.** `NR_IRX_AIE_COLS/ROWS` with the `1x1`, `4x1` and `4x4` designs separates compute-bound from data-movement-bound cases.
- **`perf` doesn't work on hafnium** (`perf_event_paranoid` 4).

## 6. Architecture

Files in this directory:

| File | Role |
|---|---|
| `nr_irx_aie_rec.h` | chunk record layout, shared by kernel, design and host |
| `nr_irx_aie_kernel.cc` | tile kernels (AIE API C++, compiled by Peano) |
| `nr_irx_aie.py` | IRON design: tiles, object FIFOs, memtile split/join |
| `nr_irx_aie.cpp` | host module (XRT): buffers, the NPU instruction stream of every run, offload interface |
| `../../tests/test_irx_aie.c` | module test |

### 6.1 Offload interface

The PHY calls the module once per PUSCH and slot with a **batch of symbols**, at most 14 (`nr_irx_run`). For each symbol it supplies:
- **RX:** either pointers into each antenna's `rxdataF`, or the RX already extracted into the module's staging;
- **channel estimates:** `[layers][Rx][REs]`, one copy per DMRS symbol, in staging;
- **RE map** (allocation RE of each data RE: DMRS/PTRS symbols) or none;
- **descrambling bits:** packed, 1 bit per LLR;
- **CPE** (PTRS phase);
- the output slice of the codeword (`llr_cw`).

Parameters per batch: layers, Rx, Qm, detector, output shift, and λ (2-layer seed). `run` is synchronous.

**Batches of a slot:** a module may also export `nr_irx_submit` (keep the batch in its context) and `nr_irx_flush` (run the batches of several contexts, then return). The gNB then submits each eligible PUSCH from `nr_rx_pusch_group_tp` and calls `nr_pusch_irx_flush` once per slot, after all PUSCHs and before decoding (`phy_procedures_gNB_uespec_RX`). A PUSCH whose batch fails is processed again entirely on the CPU. The PHY doesn't defer while the scope is open (it shows the LLRs right away), and modules without these entry points keep the synchronous `run`. `nr_ulsim -P` prints the flush as "RX PUSCH inner-RX offload flush", next to the symbol processing that now only prepares the batch.

### 6.2 Chunks and records

Work is cut into **chunks of T = 256 REs** of one symbol (T = 128 for more than 4 Rx). A chunk travels as two NPU objects:

```
record  (int32 words, (NRX+1) x T):   row 0..3   RX of antenna 0..3, c16 per word, T REs
                                      row 4      control row: header (16 words) | RE map (uint16) | scrambling words
window  (c16, [NL][NRX][W], W = T + 32): channel estimates covering the chunk's REs (plus the PTRS gaps)
output  (int16, T x 8):               the chunk's LLRs, [n][Qm * NL]  (1-layer 64QAM: slots of 8, last pair a filler the host drops)
```

The header (`nr_irx_aie_hdr_t`) carries:
- the number of REs `n` (0 for a filler chunk);
- the first RE `i0`;
- flags: `CONTIG` (window indexed by RE), `STEP2` (DMRS type 1: channel at 2i), `SCR` (descramble);
- `ch_base` for RE-mapped chunks;
- Qm, output shift, number of Rx, CPE;
- the bit offset of the first LLR in its scrambling word;
- `extra` (see 6.3).

The host writes the control row as a fifth row behind the antenna rows in the staging, so one DMA stream carries both.

### 6.3 Array layout (4 x 4 design)

```
 column:     0        1        2        3     |    4        5        6        7
 rows 2-5:  4 cores  4 cores  4 cores  4 cores |   idle     idle     idle     idle
 row 1   :  memtile c: split rx{c} over its     |  memtile 4+c: split ch{c} (windows) over the
 (memtile)  4 cores, join their LLRs -> out{c}  |  cores of column c; forward lb{c} -> lbo{c}
 row 0   :  shim c: rx{c} in, ch{c} in, out{c}  |  shim 4+c: lb{c} in (rxdataF), lbo{c} out
 (shim)                                         |           (staging): the RX loopback copy
```

- **Streams.** Each column has 3: records (`rx{c}`), windows (`ch{c}`), LLRs (`out{c}`). A group of 4 records (one per core) is split in the column's memtile. The windows are split in memtile `4+c`, because a memtile has only a few DMA channels. The four cores' outputs are joined back into one stream.
- **Core loop** (`core()` in `nr_irx_aie.py`, built with `--dynamic-objFifos`):
  1. acquire a window;
  2. acquire a record and run the kernel;
  3. repeat step 2 `extra` more times with the **same window** (the value comes from the first record's header);
  4. release the window.

  So the channel estimate goes to a core once for all the symbols that share it.
- **Partition.** Where the share fits, the host gives **each core the same RE range of every symbol**: n = ⌈L/16⌉ REs, between 96 and T, and at most T/2 on DMRS type-1 symbols. Consecutive symbols without RE map that share a channel estimate form a **unit**, up to 64 symbols: one window task and one record task (with a BD repeat count) per column for the whole unit.
- **Fallback.** Symbols that don't fit the partition are cut into T (or T/2) REs per chunk and dealt round robin over the columns. Each column's slice is padded with **filler chunks** (n = 0, read from a zero area) to whole groups of 4.
- **Unused tiles.** Columns 4–7 do only data movement, so 16 of the 32 compute tiles are used. The whole array is taken, so there is one hardware context at a time (§8).

### 6.4 Host side: buffers and the per-run instruction stream

The cores loop forever, and DMA offsets, sizes and strides change with every batch: lengths, strides, RE maps, which symbols share an estimate. So **the host writes the NPU instruction stream (the "transaction") for every run itself**. The encoding is mlir-aie's (`AIEDmaToNpu.cpp`, `AIETargetNPU.cpp`):
- a BD blockwrite (8 words);
- the DDR address patch (argument index and byte offset);
- a maskwrite of the controller id;
- the queue push (`bd | repeat << 16 | 0x80000000`);
- the TCT sync.

The transaction header and the shim channel assigned to each stream are read from the `_insts.bin` that aiecc produced with the xclbin (`parse_template`). Limits handled in `build_txn`:
- at most 4 tasks queued per channel;
- 16 BDs per shim tile;
- a BD is reused only after a sync on a task that precedes it.

Buffers are XRT buffer objects of type host-only, mapped into the process:

| Buffer | Content |
|---|---|
| staging (`stage`, kernel arg 3) | per context: RX rows + control rows per symbol, channel estimates, RE maps, scrambling bits, zero area |
| output (`out`, arg 4) | per context and column: chunk LLRs, copied into the codeword on return |
| arena (arg 5) | `alloc_host` memory: the PHY allocates `rxdataF` (and could the codeword) there |

The contexts are slices of one staging and one output buffer object, so a run can read and write any of them: a flush plans each submitted batch after the previous ones in every column (`plan_add`), with an LLR task per context and column, and runs the transaction once (`execute`).

**Direct `rxdataF` (only with `NR_IRX_AIE_ARENA_MB`):**
- symbols **without** RE map are copied from `rxdataF` into the staging by the NPU's own DMA, a loopback through shims 4–7 and their memtiles, at the start of the run;
- symbols **with** a map are gathered by the host.

By default there is no arena and the host gathers every symbol. That is faster at every PUSCH size, and it costs no more process CPU (§7, PUSCH size), because the loopback copy adds a DMA phase in front of the run and the arena ranges still have to be flushed.

**Small PUSCHs:** each symbol is spread over `cols = min(C, length / (rows · 96))` columns, at least 96 REs per core, so that a 5-PRB PUSCH doesn't pay for 16 nearly empty chunks. The cores past the symbol's REs receive empty records (`n = 0`), so every core of every column still sees one record per symbol. Unit symbols (several short symbols sharing a task) are spread over the free columns in blocks.

**Cache coherence:** the NPU's DMA is **not** cache-coherent with the CPU. Every range the host wrote is flushed (`bo.sync(TO_DEVICE, size, offset)`) before the run, and the output is synced back after. Without the flush, every LLR is garbage.

### 6.5 Kernels

- **Data layout:** vectors of 32 REs with real and imaginary parts in separate vectors. The int16 semantics reproduce the CPU's SSE/AVX2 code: wrapping 32-bit accumulators, floor shifts, saturating packs, `mulhrs` rounding.
- **1 layer:** MRC over the antennas with the CPE rotation, channel magnitudes, the LLRs of `nr_compute_llr` per modulation, then descrambling. The antenna count is a template parameter (`blocks<NB, NA>`).
- **2 layers:** the compensation of `nr_channel_compensation`, the exact max-log ML of `nr_qpsk_llr_2layer` / `nr_qam16_llr_2layer`, layer demap and descrambling. The antenna count is a run-time value, to fit program memory.
- **2-layer 16QAM:** the CPU's metric saturates intermediate int16 sums. AIE2P has no saturating int16 vector add outside the accumulator path, and that path crashes the Peano register allocator. The kernel instead shifts each 32-RE block's inputs right by `s` (`qam16_shift`, from a bound on the input maxima), computes the metrics with plain adds, then shifts the LLRs back with saturation. The LLR magnitudes differ from the CPU's, but sign decisions agree and BLER is identical. This was checked on AWGN MCS 5/10, TDL-A MCS 5/10 with 4 Rx and TDL-A MCS 10 with 2 Rx.

### 6.6 Designs, contexts, keep-alive

- **The combined design** (`irx4l12c<C>r<R>`, the default when present) runs both receivers: every core holds both kernels, and `nr_irx_aie_kernel` picks one per chunk from the header flag `NR_IRX_AIE_2L`. Its channel windows are sized for 2 layers, so the host sends 1-layer windows at that size too. Nothing reloads when the layer count changes, which several PUSCHs or cells per slot need.
- **A design per layer count** (`irx4l1…`, `irx4l2…`, or `NR_IRX_AIE_COMBINED=0`): switching between them destroys and re-creates the hardware context (`use_design`), about **2.4 ms** per switch (§7).
- **Program memory is the constraint of the combined design: 16 KB per core** (the register map's `Program_Memory`; aiecc's linker script claims 128 KB, but the NPU loader rejects more than 16 KB with "Overflow of program memory"). To fit both receivers:
  - the antenna count and, in the shared front ends, the modulation are run-time loops instead of template variants (the 1-layer kernel went from 14.9 to 6.2 KB);
  - the channel gather, descrambling and the four 2-layer QPSK hypotheses are single out-of-line copies;
  - the 1-layer scratch and the 2-layer 16QAM scratch share one buffer (data memory);
  - the combined kernel is compiled with `-Os` (`-O2` overflows by ~600 bytes).

  The linked core image is 16,286 of 16,384 bytes: **98 bytes of headroom**. Check `llvm-size build/nr_irx_aie/irx4l12c4r4.mlir.prj/main_core_0_2.elf` after any kernel change. None of these changes costs measurable time in the separate designs.
- **Keep-alive:** a background thread submits an empty transaction when the NPU has been idle for `NR_IRX_AIE_KEEPALIVE_US`. It is stopped by an `atexit` handler before XRT's static objects are destroyed (`nr_ulsim` never calls `nr_irx_shutdown`).

## 7. Current results

Measured on hafnium on 2026-12-03: default power mode, keep-alive on unless noted, 4×4 design, 273 PRB, 4 Rx. CPU means the production SIMD receiver (AVX-512, Zen 5) with one pool thread.

### nr_ulsim (300 slots, PUSCH symbol processing per slot)

| Case | CPU | NPU | NPU, keep-alive off | Process CPU, CPU run → NPU run |
|---|---|---|---|---|
| 1 layer 256QAM (MCS 25) | 133 µs | 320 µs | 538 µs | 1.53 → 1.38 s |
| 1 layer 64QAM (MCS 19) | 168 µs | **906 µs** | 1148 µs | 1.32 → 1.25 s |
| 2 layers 16QAM (MCS 5) | 809 µs | 637 µs | 985 µs | 1.59 → 1.40 s |
| 2 layers QPSK (MCS 2) | 384 µs | 360 µs | 737 µs | 1.25 → 1.17 s |

All runs had 0 block errors. The NPU's main value is taking work off the CPU, but per slot it is also faster than one Zen 5 core for 2-layer 16QAM. The 1-layer 64QAM row predates the host-side compaction of its LLRs (§8, item 1): it is now 268 µs in `nr_ulsim` and 321 µs in `nr_dlsim` (2026-12-06).

### nr_dlsim (UE, 200 slots, PDSCH inner RX per slot)

| Case | CPU | NPU |
|---|---|---|
| 1 layer 256QAM (MCS 25) | 79 µs | 286 µs |
| 1 layer 64QAM (MCS 19) | 69 µs | **949 µs** |
| 2 layers 16QAM (MCS 9) | 373 µs | 620 µs |
| 2 layers QPSK (MCS 4) | 177 µs | 336 µs |

The UE demodulates a slot on one thread, so these CPU times are for one Zen 5 core, against the gNB's pool. The UE gathers every symbol into the staging on the CPU (no in-place `rxdataF`), as the gNB's does by default. The codeword LLRs are identical to the CPU path's in 14 `nr_dlsim` configurations: 1/2 layers, QPSK–256QAM, 1/2/4 Rx, PTRS, 3 DMRS symbols, DMRS type 2, offset and 5-PRB allocations. Seeded waterfalls match point for point.

### PUSCH size (nr_ulsim, 4 Rx, 300 slots, 0 block errors, measured 2026-12-05)

Symbol processing per slot, CPU (1 pool thread) against NPU (staging, the default); process CPU time (user + system) of the whole 300-slot run in brackets:

| PRB | 1 layer 256QAM: CPU | NPU | 2 layers 16QAM: CPU | NPU |
|---|---|---|---|---|
| 5 | 16 µs (0.87 + 0.05 s) | 116 µs (0.75 + 0.07 s) | 23 µs (0.80 + 0.05 s) | 145 µs (0.79 + 0.07 s) |
| 25 | 27 µs (0.79 + 0.05 s) | 129 µs (0.81 + 0.06 s) | 72 µs (0.85 + 0.05 s) | 178 µs (0.82 + 0.07 s) |
| 106 | 62 µs (1.01 + 0.04 s) | 217 µs (0.95 + 0.06 s) | 284 µs (1.11 + 0.05 s) | 382 µs (0.97 + 0.07 s) |
| 273 | 155 µs (1.42 + 0.04 s) | 273 µs (1.26 + 0.07 s) | 682 µs (1.49 + 0.05 s) | **589 µs** (1.27 + 0.07 s) |

With direct `rxdataF` (`NR_IRX_AIE_ARENA_MB=256`) the NPU column is 60–80 µs slower: 1 layer 196 / 198 / 271 / 335 µs, 2 layers 221 / 243 / 438 / 682 µs at 5 / 25 / 106 / 273 PRB, with equal or higher process CPU (0.87 + 0.14 s at 5 PRB 1 layer). Before the small-PUSCH split (§6.4), 5 PRB took 229 µs (1 layer) and 106 PRB 657 µs (2 layers), direct.

A run costs ~100–150 µs whatever its size, so one Zen 5 thread beats the NPU on latency except for large 2-layer PUSCHs; the CPU the NPU saves grows with the size. Small PUSCHs are worth offloading only together: see the batch below.

### Batches of a slot (module test, 2026-12-05)

Four PUSCHs, a context each: 1 layer 256QAM 273 PRB 4 Rx, 2 layers 16QAM 106 PRB 4 Rx, 1 layer 64QAM 5 PRB 2 Rx, 2 layers QPSK 25 PRB 2 Rx. LLRs identical to each context's own run.

| | median |
|---|---|
| four runs, one by one | 666 µs |
| one flush | **403 µs** |

With a design per layer count (`NR_IRX_AIE_COMBINED=0`) the flush runs each batch on its own (10.6 ms with the context swaps). In `nr_ulsim` (one PUSCH per slot) the deferred path costs what the direct run did (e.g. 273 PRB, 2 layers: 23 µs preparation + 561 µs flush), with seeded BLER identical to the CPU's.

### Module test (`test_irx_aie`, 5 symbols per run, 4 Rx, amplitude 12000, best of 20)

| Case | Staging: run (host CPU) | In place: run (host CPU) |
|---|---|---|
| 1 layer QPSK | 128 µs (29 µs) | 150 µs (42 µs) |
| 1 layer 16QAM | 128 µs (34 µs) | 146 µs (46 µs) |
| 1 layer 64QAM | 148 µs (44 µs), was 326 µs (38 µs) | 168 µs (53 µs), was 346 µs (51 µs) |
| 1 layer 256QAM | 145 µs (39 µs) | 168 µs (52 µs) |
| 2 layers QPSK | 154 µs (33 µs) | 181 µs (47 µs) |
| 2 layers 16QAM | 253 µs (40 µs) | 276 µs (54 µs) |

### Combined design (module test, 4 Rx, in place)

| Case | Design per layer count | Combined design |
|---|---|---|
| 1 layer QPSK / 16QAM | 137 / 143 µs | 150 / 155 µs |
| 1 layer 64QAM / 256QAM | 346 / 162 µs | 349 / 163 µs |
| 2 layers QPSK / 16QAM | 168 / 264 µs | 174 / 281 µs |
| **Alternating 1 layer 256QAM / 2 layers 16QAM** (median per run) | **2568 / 2691 µs** | **146 / 262 µs** |

The combined design costs 2–10% (the `-Os` build, the 1-layer windows sent at the 2-layer size); with alternating layer counts it avoids a 2.4 ms context switch per run. In `nr_ulsim` (300 slots): 1 layer 256QAM 337 µs, 2 layers 16QAM 720 µs.

### Core scaling (module test, 4 Rx, in place)

| Design | 1 layer 256QAM | 2 layers 16QAM |
|---|---|---|
| 1 core (1x1) | 473 µs | 1998 µs |
| 4 cores (4x1) | 228 µs | 613 µs |
| 16 cores (4x4) | 155 µs | 265 µs |

1-layer is limited by data movement beyond 4 cores, while 2-layer 16QAM is still compute-bound.

### History, for orientation

| Step | 1 layer 256QAM | 2 layers 16QAM |
|---|---|---|
| Scalar kernel, 1 core | 10–25× slower than the vector kernel | — |
| 4 cores, vector kernel | ~550–700 µs | ~2000–2500 µs |
| 16 cores (4×4) | ~670 µs | ~1000 µs |
| Non-saturating 16QAM metric | — | ~900–990 µs |
| Direct `rxdataF` (host CPU per slot ~105–120 → ~85–90 µs) | ~640–710 µs | ~880–990 µs |
| Fixed RE range per core, unit windows | no change alone | no change alone |
| Keep-alive | **~320 µs** | **~635 µs** |

The fixed-range step only paid off once the idle wake-up, which had been hiding everything else, was removed. One slot moves about 4 MB through the shim DMAs, at an effective ~4.5–5 GB/s.

## 8. Known limits and leads

These are the open points, roughly by expected payoff. None has been tried unless stated.

1. **1-layer 64QAM: the host drops the filler pair.** The kernel writes each RE's 6 LLRs in a slot of 4 pairs. The output DMA used to drop the filler with 4-word elements 3 words apart, which made 64QAM 2.5–3.5× slower than 256QAM (`nr_ulsim` 273 PRB: 860 µs). The output DMA is now linear and the host compacts while copying into the codeword: 268 µs (256QAM: 242 µs), `nr_dlsim` 949 → 321 µs, LLRs unchanged. The copy costs ~10 µs more host CPU per run (module test 33 → 44 µs); packed 3-pair slots written by the kernel would remove it, if the 98 bytes of program memory headroom allow (§6.6).
2. **Data movement dominates the single-layer case.** The core-scaling table above shows it. Ideas:
   - send the channel estimates at int8/bfp16 precision, if BLER allows;
   - avoid the staging copy for RE-mapped symbols (DMRS/PTRS) with a shim BD per run of contiguous REs;
   - write LLRs directly into the codeword (would save ~15 µs of host copy; needs care at element boundaries).
3. **Only 16 of 32 compute tiles are used.** Columns 4–7 only split windows and do the loopback copy. Moving those jobs into columns 0–3, which have spare DMA channels for some streams, would free 16 cores for 2-layer 16QAM.
4. **Several cells per run.** The PUSCHs of one gNB slot share a run (§6.1, §7). Several cells (several gNB instances in one process, or processes) would need a flush across them: a slot barrier, or a module-side collector that waits a bounded time for the other cells' batches. The multi-PUSCH case is only covered by the module test: `nr_ulsim` has one UE, and grouped (MU-MIMO) PUSCHs stay on the CPU.
5. **2-layer 64/256QAM: a fixed-point L-best first, memory second.** The NPU declines these today (`nr_irx_supported`), so they run on the CPU; the `_gpu` module runs them in fp32.
   - **The obstacle is the arithmetic.** The CPU's 64/256QAM L-best computes its seed and metrics in fp32 (`src/nr_lbest_simd.c`, design note `src/nr_mimo_lbest_detector.md`). AIE2P has no native fp32 vectors (emulated only) and no fp16; bf16 is too coarse for 256QAM metrics. The NPU needs a fixed-point L-best, accepted on BLER rather than bit-exactness, as the 2-layer 16QAM kernel was (§6.5). What we know from the CPU: a plain int16 metric loses 0.2–0.6 dB at 256QAM MCS 20–26 and 1.4 dB at MCS 27; centring the metric on the seed is what made FP16 work (`src/nr_lbest_f16_core.h`).
   - **Tile memory is not the limit.** Program memory is tight only in the combined design (98 bytes left, §6.6). A separate 2-layer 64/256QAM design has its own 16 KB per core, at the price of a ~2.4 ms context swap when a run mixes it with the other PUSCHs. The work could also be split across cores, seed and Gram on one, the candidate search on the next, chained through the memtile: 16 cores are idle (item 3). Data memory (64 KB per core) holds the windows at T = 256.
   - **Suggested steps:**
     1. On the CPU, write a fixed-point (int16/int32) seed-centred L-best for 64/256QAM next to the fp32 one, and compare BLER with `nr_ulsim` (2 layers, AWGN and TDL, seeded with `OAI_RNGSEED`) and the unit tests in `tests/test_llr_2layer.cpp`.
     2. Port it as a separate NPU design (`irx4l2…` with the new kernel), then decide between merging it into the combined design and splitting it across cores.
   - **Other cases stay on the CPU** with every offload module, not only the NPU: symbols carrying UCI, transform precoding, grouped (MU-MIMO) PUSCHs, 3–4 layers, non-contiguous PDSCH allocations. The NPU also declines 3 and more than 4 Rx.
6. **UE side:**
   - non-contiguous (type 0) allocations: RE maps across the RB blocks;
   - 2-layer 64/256QAM (item 5) and 3–4 layers matter more in downlink;
   - the CSI-RS exclusion in the RE maps is only covered by the softmodems: `nr_dlsim` has no CSI-RS option.
7. **Keep-alive costs power.** Measuring the NPU's power with and without it, on the P185 or via `xrt-smi`, would tell whether an alternative is needed: for example keep-alive only while slots are scheduled.

## 9. Gotchas

- **Peano register allocator:** it crashes ("ran out of registers", "Register not in mBMm") on saturating adds through accumulators, and on the 2-layer QPSK detector when the saturating add/subtract are out-of-line functions. Workarounds: select-based saturation, or splitting the kernel into `noinline` phases with few live vectors across calls.
- **Program memory is 16 KB per core**, whatever the linker script says (§6.6). Template variants cost ~1 KB each; prefer run-time loops. The failure shows only when aiecc generates the CDO ("Overflow of program memory").
- **Data memory is 64 KB per core,** shared by the FIFO buffers (double-buffered), the stack and statics. The kernel stack frame is ~3 KB for 1 layer and 0x1380 for 2 layers. The design sets 0x1000 / 0x1A00; with the default 0x800 the stack overflows into the input buffers and **the NPU hangs** (XRT reports "unexpected command state").
- **Hangs:** a run that doesn't complete within 2 s disables the module for the rest of the process (`[inner_rx_aie] run did not complete`). After a hang, check `xrt-smi examine`; reloading the driver may be needed.
- **DMA:** strided shim reads and writes with small (4-byte) elements are much slower than whole windows: a 64QAM output BD with 4-word elements 3 words apart made the whole run ~3.5× slower (§8, item 1). `aie::interleave_custom_static` is very slow (no hardware shuffle); keep data planar.
- **Coherence:** always `sync` what the host wrote before a run (§6.4).
- **AIE2P has no IEEE fp16 vectors.** It has bf16, bfp16 (MX9) and emulated fp32. The fp16 intrinsics in AMD's "AIE-ML v2" documents (AM027, UG1639) are for `aie2ps`, a different chip.

## 10. References

- mlir-aie / IRON: https://github.com/Xilinx/mlir-aie (programming guide in `programming_guide/`, examples in `programming_examples/`); the transaction encoding is in `lib/Dialect/AIEX/Transforms/AIEDmaToNpu.cpp` and `lib/Targets/AIETargetNPU.cpp`.
- AIE API (C++ kernel library): headers in `$MLIR_AIE_INSTALL_DIR/include/aie_api`; the aie2p specifics are in `aie_api/detail/aie2p`.
- Peano intrinsics: `include/aie2p` in the llvm-aie install.
- There is no public AIE2P architecture manual. The closest is AM020 (AIE-ML architecture), which covers memtiles, DMA BDs and locks.
- XRT native API: https://xilinx.github.io/XRT/master/html/xrt_native_apis.html
- The CPU receivers this module reproduces: `nr_channel_compensation.c` and `nr_compute_llr.c` (`nr_qpsk_llr_2layer`, `nr_qam16_llr_2layer`) in `../../src/`; the OpenCL port it started from: `../opencl/nr_irx_int.cl`.
