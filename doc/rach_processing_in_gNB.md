<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# The gNB RACH Processing

## 1. Collect I/Q Samples

The local RU takes the PRACH requests queued for a receive slot in one pass
and copies the samples before the radio overwrites them. It marks the PRACH resources for the
current slot's noise measurement and submits one job to the RU thread pool.
The worker computes the DFTs, combines repetitions and marks the slot ready.
A full result queue leaves requests on the scheduler's queue. The RU releases
expired requests before taking the next one that is due. This includes requests
that arrive after the RU has collected the occasions for their slot.

O-RAN 7.2 hands the frequency-domain results to L1 after its workers finish.

## 2. Process the Samples

After a slot notification, `L1_rx_thread()` calls `rx_func()`, which takes the
ready entries of `prach_l1rx_queue` in submission order, even in downlink slots:
an entry whose job is still running holds back the later ones.
`L1_nr_prach_procedures()` detects each time occasion with `rx_nr_prach()`,
comparing it to the running noise estimate before updating that estimate.
For each entry, `rx_func()` sends one RACH indication with the original frame
and slot and one PDU per detected time/frequency occasion. A slot with no
detections produces no indication. The `nr_rach_indication` callback delivers it to
`nr_mac_handle_rach_indication()` or forwards it over nFAPI in PNF mode.

`nr_initiate_ra_proc()` creates a UE context if it needs, then sets `UE.ra.ra_state` to what it should do.

## 3. Send the RACH DL

`tx_func()` that is launched by `L1_tx_thread()` as it gets `L1_tx_out` msg (from main loop in [1.](#1-collect-iq-samples))
`tx_func()=>run_scheduler_monolithic()=>gNB_dlsch_ulsch_scheduler()=>nr_scheduler_RA()`
`nr_scheduler_RA()` process all existing UE contexts, to see it it has to schedule a RACH DL.

## 4. Global Synchronisation

`resp_L1` msg for ([2.](#2-process-the-samples)) is created in `tx_func()` that is launched by `L1_tx_thread()` (see [3.](#3-send-the-rach-dl)) when it receives slot indication as it gets `L1_tx_out` msg
this msg is sent by the main loop (see [1.](#1-collect-iq-samples))
`tx_func()=>run_scheduler_monolithic()=>nr_schedule_response ()=>nr_schedule_ul_tti_req ()=> nr_schedule_rx_prach()`
writes in the triggering structure to ([1.](#1-collect-iq-samples)) that it will have to process PRACH in a given future slot.
