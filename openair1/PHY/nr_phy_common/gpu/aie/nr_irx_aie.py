# SPDX-License-Identifier: LicenseRef-CSSL-1.0
#
# IRON design of the AIE inner-RX module (nr_irx_aie.cpp): COLS columns of ROWS compute tiles run the single-layer or
# the 2-layer receiver on chunks of T REs. Per column, the shim streams the chunk records (RX [NRX][T] and the control
# record the host writes as a fifth row: header, RE map, scrambling words) and the channel windows [NL][NRX][W] in
# groups of ROWS chunks, a window serving the chunks of a unit (the same REs of the symbols that share a channel
# estimate); the column's memtile splits each group of records over its cores (rows 2..), a memtile of the columns after
# the cores' does the same for the windows, and the column's memtile joins the cores' LLRs [T][8] back into one stream.
# Columns COLS.. also loop the shim DMA back through their memtile: per run, the host copies the RX of the PHY's rxdataF
# (the third argument) into the staging with it. The cores loop forever, so a run is any number of groups: the host
# writes the runtime sequence itself for each batch, as the DMA offsets and sizes follow the PUSCH. The sequence here
# (one group per column, the streams in this order) gives the host the shim channel aiecc assigned to each stream, from
# the instruction stream generated with the xclbin.
#
# usage: nr_irx_aie.py <nb_rx> <layers: 1, 2 or 12 (both)> <columns> <rows>

import sys
import numpy as np
from aie.iron import Kernel, ObjectFifo, Program, Runtime, Worker
from aie.iron.device import NPU2, Tile
from aie.iron.placers import SequentialPlacer
from aie.helpers.taplib import TensorAccessPattern
from aie.iron.controlflow import range_

NRX = int(sys.argv[1])
NL = int(sys.argv[2])  # 12: both receivers (nr_irx_aie_kernel chooses per chunk)
NLW = 2 if NL == 12 else NL  # layers of the channel window
COLS = int(sys.argv[3])
ROWS = int(sys.argv[4])
assert 1 <= COLS <= 4 and 1 <= ROWS <= 4  # the window splits use the memtiles of columns COLS..2 COLS - 1
T = 256 if NRX <= 4 else 128  # REs per chunk
W = T + 32  # channel window per chunk (the REs of the chunk and the PTRS REs between them)
REC = (NRX + 1) * T  # chunk record (int32 words): RX rows, then the control row
LB = 256  # loopback copy element (int32 words)
CH = NLW * NRX * W
OUT = T * 8  # int16 LLRs per chunk

STAGE = 1 << 20  # nominal sizes: the host's sequences address its own buffers
NOUT = 1 << 20

w32 = lambda n: np.ndarray[(n,), np.dtype[np.int32]]
w16 = lambda n: np.ndarray[(n,), np.dtype[np.int16]]
rec_t, ch_t, out_t = w32(REC), w32(CH), w16(OUT)

kern = Kernel("nr_irx_aie_kernel" if NL == 12 else f"nr_irx_aie_{NL}layer", f"nr_irx_aie_kernel_{NRX}l{NL}.o",
              [rec_t, ch_t, out_t])


# a unit: a channel window, then the records that share it (1 + the first record's header field extra; aiecc
# --dynamic-objFifos)
def core(rec, ch, out, k):
    c = ch.acquire(1)
    r = rec.acquire(1)
    extra = r[NRX * T + 13]  # NR_IRX_AIE_HDR_EXTRA
    o = out.acquire(1)
    k(r, c, o)
    rec.release(1)
    out.release(1)
    for _ in range_(extra):
        r = rec.acquire(1)
        o = out.acquire(1)
        k(r, c, o)
        rec.release(1)
        out.release(1)
    ch.release(1)


def split(of, n, size, t, name, mem):
    if n == 1:
        return [of.cons().forward(placement=mem, obj_type=t, name=f"{name}_0")]
    return of.cons().split(offsets=[i * size for i in range(n)], obj_types=[t] * n, names=[f"{name}_{i}" for i in range(n)],
                           placement=mem)


cols = []
workers = []
for c in range(COLS):
    rec = ObjectFifo(w32(ROWS * REC), name=f"rx{c}", depth=2)
    recs = split(rec, ROWS, REC, rec_t, f"rec{c}", Tile(c, 1))
    ch = ObjectFifo(w32(ROWS * CH), name=f"ch{c}", depth=2)
    chs = split(ch, ROWS, CH, ch_t, f"win{c}", Tile(COLS + c, 1))
    out = ObjectFifo(w16(ROWS * OUT), name=f"out{c}", depth=2)
    if ROWS == 1:
        outs = [out]
    else:
        outs = out.prod().join(offsets=[i * OUT for i in range(ROWS)], obj_types=[out_t] * ROWS,
                               names=[f"llr{c}_{i}" for i in range(ROWS)], placement=Tile(c, 1))
    for r in range(ROWS):
        # the kernel frame: ~3 KB (single layer), 0x1380 (2 layers); with the 2-layer buffers the tile's 64 KB leave no
        # more than 0x1a00
        workers.append(Worker(core, [recs[r].cons(), chs[r].cons(), outs[r].prod(), kern], placement=Tile(c, 2 + r),
                              stack_size=0x1000 if NL == 1 else 0x1A00))
    # the RX copy from rxdataF into the staging: shim COLS + c, its memtile and back
    lb = ObjectFifo(w32(LB), name=f"lb{c}", depth=2)
    lbo = lb.cons().forward(placement=Tile(COLS + c, 1), name=f"lbo{c}")
    cols.append((rec, ch, out, Tile(c, 0), lb, lbo, Tile(COLS + c, 0)))

rt = Runtime()
with rt.sequence(w32(STAGE), w16(NOUT), w32(STAGE)) as (stage, outb, rxdata):
    rt.start(*workers)
    tap = lambda n: TensorAccessPattern((STAGE,), 0, [1, 1, 1, n], [0, 0, 0, 1])
    for rec, ch, out, shim, lb, lbo, lshim in cols:
        rt.fill(rec.prod(), stage, tap=tap(ROWS * REC), placement=shim, wait=True)
        rt.fill(ch.prod(), stage, tap=tap(ROWS * CH), placement=shim, wait=True)
    for rec, ch, out, shim, lb, lbo, lshim in cols:
        rt.fill(lb.prod(), rxdata, tap=tap(LB), placement=lshim, wait=True)
    for rec, ch, out, shim, lb, lbo, lshim in cols:
        rt.drain(out.cons(), outb, tap=TensorAccessPattern((NOUT,), 0, [1, 1, 1, ROWS * OUT], [0, 0, 0, 1]), placement=shim,
                 wait=True)
    for rec, ch, out, shim, lb, lbo, lshim in cols:
        rt.drain(lbo.cons(), stage, tap=tap(LB), placement=lshim, wait=True)

print(Program(NPU2(), rt).resolve_program(SequentialPlacer()))
