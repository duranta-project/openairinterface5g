<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# rfsim F1 neighbour cell blind search (1 CU, 3 DUs, OAI 5GC)

CI scenario: `ci-scripts/xml_files/container_5g_f1_rfsim_blind_search.xml`

Same deployment as [5g_f1_rfsimulator_neighbour_meas](../5g_f1_rfsimulator_neighbour_meas/README.md), but the CU has
no neighbour list (`conf_files/neighbour-config-blind-search.conf`): the UE gets only the serving-frequency measObject,
which lists no neighbour PCI, and a periodic report. The UE then blind-searches the serving frequency for neighbours
(TS 38.133 §9.2.1). The test passes when:

- the UE finds and measures PCI 1 and PCI 2 (`nr_rrc` debug log);
- `nrRRC_stats.log` at the CU shows a MeasurementReport with serving PCI 0
  and neighbours PCI 1 and PCI 2.

## Run locally

Build the RAN images (`oai-gnb`, `oai-nr-ue`, see `doc/TESTBenches.md`), then:

```bash
cd ci-scripts && ./run_locally.sh xml_files/container_5g_f1_rfsim_blind_search.xml
```
