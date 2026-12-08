# nr_schedsim

Closed-loop functional test of the gNB MAC scheduler. It runs the real gNB MAC
for thousands of slots through its FAPI entry points, as an L1 or a PNF would,
against abstract UEs that have a channel and a decoding model. It has no PHY,
no IQ samples and no wall clock. One run of a scenario takes well under a
second and is reproducible: the random numbers are seeded per scenario.

## Running

```bash
cd build && ninja nr_schedsim
./tests/nrschedsim/nr_schedsim -l                  # list the scenarios
./tests/nrschedsim/nr_schedsim -s step_drop        # run one
ctest -R nr_schedsim                               # run all, one test each
```

| Option | Meaning |
|---|---|
| `-s <name>` | scenario to run |
| `-l` | list the scenarios |
| `-Z <file>` | write a CSV line per transmission (see below) |
| `-L <file>` | keep the OAI log in `<file>` (default: a temporary file) |
| `-a <slots>` | scheduler advance `sl_ahead`, default 6 |
| `-p <slots>` | L1 UL processing delay, default 1 |
| `-v` | print the error lines of the OAI log |

The output lists each check as `PASS`, `FAIL`, `XFAIL` (a known failure) or
`XPASS` (a known failure that no longer fails). The exit code is non-zero on
`FAIL` and on `XPASS`.

The CSV columns are `slot,rnti,dir,snr,snr_eff,mcs,oracle_mcs,layers,rbs,tbs,
round,ack,la_snr,la_delta,ph,la_ph`: the SNR of the transmission
and after HARQ combining, the MCS used and the oracle's, the decoding result,
and the state of the MAC at the time of decoding: its link adaptation, the
MCS cap from the last CQI report (DL), and the power headroom of the UE next
to the one the MAC holds from the last PHR (UL, normalized to one 15 kHz RB).

## What runs

The cell is 106 PRB at 30 kHz SCS, TDD, in SA mode (`phy_test = 0`): the MAC
schedules SIB1, CSI-RS and periodic CSI reports, and applies its DTX handling
and default preprocessors as in a gNB. The MAC configuration takes the
defaults of `gnb_config.c`, which the test does not run (BLER options, power
control targets, UL inactivity), and enables CSI-RS as the CI configurations
do. The UEs are added as with `nr_mac_add_test_ue()`, on a dedicated BWP over
the whole carrier, with an RLC UM data bearer. They skip random access, so
the test starts link adaptation in both directions from the UL SNR, as the
MAC does from the SNR of Msg3.

Each slot, the test

1. queues the UEs' traffic: DL data in RLC, UL data in the UE models,
2. calls `nr_mac_handle_slot_indication()`,
3. checks the resource invariants of the returned FAPI messages,
4. turns the messages into indications: UCI for each PUCCH, CRC and RX_data
   for each PUSCH. These are delivered `sl_ahead + ul_proc` slots later, in
   the order an L1 sends them (UCI, CRC, RX_data).

The UE model (`phy.c`):

- **Decoding** (`model.c`): BLER is a logistic function of the SNR with 10 %
  at an MCS threshold. The thresholds are the 1e-3 BLER SNRs of the MAC's
  `SINRx10_MCS_mapping`, 1 dB lower, interpolated over spectral efficiency and
  extrapolated for 256QAM. 2 and 4 layers cost 3 and 6 dB. HARQ
  retransmissions chase-combine: round r adds 10·log10(r+1) dB.
- **Oracle**: the highest MCS whose first transmission has a BLER of at most
  10 %. The checks compare the MCS and the throughput with it.
- **HARQ-ACK**: the PDSCHs whose feedback is due in a PUCCH are decoded and
  reported in the bit order of the MAC. Format 0/1 and format 2 are filled as
  the OAI L1 fills them.
- **CSI**: SSB-RSRP reports carry a fixed RSRP. CQI reports carry the wideband
  CQI of 38.214 5.2.2.1 (the highest CQI with BLER at most 10 %) for rank 1.
  Other report types abort the run.
- **PUSCH**: the CRC result is drawn from the same decoding model. The MAC
  PDU carries a single-entry PHR every `phr-PeriodicTimer`, the UE's data as
  padding (it does not reach RLC) and a padding BSR of the data left. A
  retransmission carries the PDU of the first transmission.
- **SR**: UL data arriving in an empty buffer triggers a regular BSR; the UE
  sends a positive SR at each SR occasion until a PUSCH carries the BSR.
- **UL power**: the scenario gives the SNR of a PUSCH without closed-loop
  adjustment, and the power headroom. The UE accumulates the TPC of each UL
  DCI (not a positive one at maximum power) and adds it to the SNR, but not
  beyond the headroom left for the PUSCH's RBs. PUCCH is sent at the scenario
  SNR.

The scenarios can force first transmissions to fail, whatever the SNR, to
model failures that link adaptation cannot fix.

`observe.c` holds every read of MAC-internal state: the DL HARQ processes
waiting for feedback, to pair PDSCHs with HARQ processes and order the
HARQ-ACK bits; the TPC of the UL DCI, which the UE would decode; the CSI and
PHR configuration; and the link adaptation state, for the CSV. Everything
else goes through FAPI.

## Checks

Every scenario checks:

| Check | Meaning |
|---|---|
| `tx_data_matches_pdsch` | each PDSCH has TX_data of its TB size |
| `pdsch_matches_harq` | each PDSCH pairs with one DL HARQ process that started waiting for feedback, with the MCS and layers of the MAC's schedule; no process is reused before its feedback |
| `pucch_harq_bits` | each PUCCH carries as many HARQ-ACK bits as PDSCHs wait for feedback in that slot |
| `pucch_csi_bits` | each PUCCH carries as many CSI bits as the reports due in that slot |
| `no_resource_overlap` | no two PDSCHs or two PUSCHs share RBs in a symbol, no two DCIs share CCEs of a CORESET, no two UEs' PUCCHs collide |
| `harq_process_found` | the MAC never logs "Could not find a HARQ process" |
| `no_mac_errors` | the MAC logs no error |
| `no_unexpected_rrc` | the MAC sends no message to the RRC besides a UE context release request |
| `no_ue_release` | the MAC requests no UE context release |

The scenarios run 14000 slots with one UE:

| Scenario | Traffic and channel | Checks |
|---|---|---|
| `steady_hi` | DL and UL full buffer, DL 25 dB, UL 20 dB | in both directions from slot 7000: the MCS is within 1 of the oracle's for 90 % of the TBs, less than 1 % of TBs lost, throughput at least 90 % of the oracle's; the DL MCS reaches the oracle's from the start within a bound |
| `steady_mid` | as `steady_hi`, DL 12 dB, UL 10 dB | as `steady_hi` |
| `step_drop` | DL full buffer, 25 dB, 15 dB from slot 9000 | DL steady state before the step; the MCS reaches the oracle's within a bound after it, and less than 1 % of TBs are lost |
| `step_rise` | DL full buffer, 15 dB, 25 dB from slot 9000 | as `step_drop` |
| `first_tx_loss` | DL full buffer, 22 dB, every first transmission lost from slot 9000 | DL steady state before; the MCS falls below its value before; HARQ loses less than 1 % of TBs |
| `ul_step_drop` | UL full buffer, 20 dB, 10 dB from slot 9000 | UL steady state before; power control brings the PUSCH SNR back to the target within a bound, the MCS reaches the oracle's within a bound, less than 1 % of TBs lost |
| `ul_first_tx_loss` | as `first_tx_loss`, in UL | as `first_tx_loss` |
| `ul_power_limited` | UL full buffer, 10 dB, headroom 40 dB falling to 25 dB between slots 9000 and 11000 | UL steady state before; from slot 11000, at most 1 % of PUSCHs lack power, and the steady state checks at the SNR the UE reaches |
| `ul_sr` | a 1000-byte UL packet every 20 slots, 20 dB | the UE sends SRs, every packet is sent within a bound of its arrival, less than 1 % of TBs lost |

The bounds are what the MAC needs with a margin of about 25 %. Its outer
loop link adaptation (OLLA) lowers its SNR estimate by 0.2 dB per NACK and
raises it by 0.2 dB / 9 per ACK. In DL, a CQI report replaces the estimate
when it differs by 3 dB and the BLER is below half or above twice the 10 %
target. The start of `steady_mid` is the slowest: the estimate starts from
the 20 dB UL SNR, 8 dB above the DL's. The PUSCH power control averages the
SNR over about 40 PUSCHs. A UL packet waits 27 slots for most of its grants
with the default `sl_ahead`.

Known failures, reported as `XFAIL`:

- `ul_step_drop`, UL MCS: the MCS follows the NACKs down after the step, then
  power control restores the SNR, but the MAC does not use the PUSCH SNR for
  link adaptation: the estimate regains 0.02 dB per ACK, 122 TBs to the
  oracle's MCS.
- `ul_power_limited`, headroom and throughput: a retransmission moved to the
  mixed slot, which has fewer UL symbols, gets more RBs to keep its TBS
  (`check_ul_retx_feasibility()`), beyond the headroom. It fails in every
  round.

## Adding a scenario

A scenario (`scenarios.c`) sets the number of slots, the seed, the UEs (SNR
and headroom traces, traffic, forced failures), the bounds of its checks and a
check function. The check function
reads the per-transmission results (`results.h`) and reports with
`sim_check()`, or `sim_check_xfail()` for a known failure with its reason. Add
the scenario name to the `foreach` in `CMakeLists.txt` to run it in ctest.
