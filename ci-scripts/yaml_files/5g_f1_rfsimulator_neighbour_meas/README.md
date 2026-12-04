<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# rfsim F1 neighbour cell measurements (1 CU, 3 DUs, OAI 5GC)

CI scenario: `ci-scripts/xml_files/container_5g_f1_rfsim_neighbour_meas.xml`

One CU, three DUs on the same SSB ARFCN (641280) and one rfsim NR-UE. The UE
attaches on DU-PCI0, then DU-PCI1 and DU-PCI2 come up. The CU neighbour
configuration (`conf_files/neighbour-config-3cells.conf`) gives the UE a
periodic report and an A3 event (15 dB offset, so it does not trigger a
handover) on the serving frequency. The test passes when:

- the UE measures SSB RSRP for PCI 1 and PCI 2 (`nr_rrc` debug log);
- `nrRRC_stats.log` at the CU shows a MeasurementReport with serving PCI 0
  and neighbours PCI 1 and PCI 2.

Each DU sends a different SSB index (bitmaps 1, 2, 4) so the SSBs of the three
cells do not overlap in time.

| Node            | Address         | Notes                                        |
|-----------------|-----------------|----------------------------------------------|
| mysql/AMF/SMF/UPF | 192.168.71.131-134 | OAI 5GC; UPF 192.168.72.134 towards ext-dn |
| oai-ext-dn      | 192.168.72.135  | ping server                                  |
| oai-cu          | 192.168.71.150  | gNB_ID 0xe00, telnet :9090                   |
| oai-du-pci0     | 192.168.71.171  | gNB_DU_ID 3584, nr_cellid 12345678, PCI 0    |
| oai-du-pci1     | 192.168.71.172  | gNB_DU_ID 3585, nr_cellid 11111111, PCI 1    |
| oai-du-pci2     | 192.168.71.173  | gNB_DU_ID 3586, nr_cellid 22222222, PCI 2    |
| oai-nr-ue       | 192.168.71.181  | rfsim server, IMSI 208990100001100           |

## Run locally

Build the RAN images (`oai-gnb`, `oai-nr-ue`, see `doc/TESTBenches.md`), then:

```bash
cd ci-scripts && ./run_locally.sh xml_files/container_5g_f1_rfsim_neighbour_meas.xml
```

or by hand:

```bash
cd ci-scripts/yaml_files/5g_f1_rfsimulator_neighbour_meas
docker compose up -d --wait mysql oai-amf oai-smf oai-upf oai-ext-dn
docker compose up -d --wait oai-cu oai-du-pci0 oai-nr-ue
docker compose up -d --wait oai-du-pci1 oai-du-pci2
docker logs rfsim5g-oai-nr-ue 2>&1 | grep "Neighboring cell"
docker exec rfsim5g-oai-cu cat /opt/oai-gnb/nrRRC_stats.log
docker compose down -v
```
