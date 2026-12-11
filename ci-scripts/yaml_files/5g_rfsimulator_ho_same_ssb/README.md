<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# rfsim N2 and Xn handovers between cells with the same SSB (2 gNBs, Open5GS 5GC)

CI scenario: `ci-scripts/xml_files/container_5g_rfsim_ho_same_ssb.xml`

The deployment of [5g_rfsimulator_xn_ho](../5g_rfsimulator_xn_ho/README.md) (two gNBs, each CU-CP + CU-UP + DU,
peered over Xn, one rfsim NR-UE, Open5GS 5GC, same addresses), with the two cells configured as in a network:

- both cells on the same SSB frequency (intra-frequency neighbours, `neighbour-config-same-ssb.conf`), sending their
  SSB at the same position (bitmap 1): the UE has to separate the PSS/SSS of the two cells to measure them, and the
  SIB1 of the two cells collide;
- distinct PRACH roots (DU-1 `prach_RootSequenceIndex` 64, after the 16 logical roots of DU-0);
- one channel model per gNB on the UE (`rfsimu_channel_ue0` for gNB-0, `rfsimu_channel_ue1` for gNB-1), whose path
  loss is changed through the UE telnet server (192.168.71.190:8091).

The scenario does, with ping and DU checks after each hop:

1. N2 handover gNB-0 -> gNB-1 and back (`ci trigger_n2_ho <target PCI>,<UE id>`);
2. Xn handover gNB-0 -> gNB-1 and back (`ci trigger_xn_ho <target PCI>,<UE id>`);
3. 8 A3-triggered handovers (offset 5 dB): the path loss of the link to the serving gNB jumps from 10 to 18 dB
   (SIR -8 dB): the UE has to measure the neighbour, report A3 and get the handover command (Xn, as the gNBs are
   peered) before T310 expires; an RRC re-establishment in a CU-CP log fails the test. With a neighbour
   measurement rate as low as in develop before PR #1142, most of these handovers end in re-establishment.

The Open5GS image and configuration are those of `5g_rfsimulator_xn_ho/open5gs`.

## Run locally

```bash
cd ci-scripts && ./run_locally.sh xml_files/container_5g_rfsim_ho_same_ssb.xml
```
