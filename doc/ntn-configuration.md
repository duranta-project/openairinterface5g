<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# How to run a NTN configuration

This tutorial explains how to run non-terrestrial network (NTN) setup for both
low-earth orbit (LEO) and geostationary orbit (GEO) scenarios.

It assumes you have a working terrestrial network (TN) setup, include core
network.

[[_TOC_]]

## NTN channel

A 5G NR NTN configuration only works in a non-terrestrial setup.
Therefore either SDR boards and a dedicated NTN channel emulator are required, or RFsimulator has to be configured to simulate a NTN channel.

As shown on the [rfsimulator page](../radio/rfsimulator/README.md), RFsimulator provides different possibilities.
E.g. to perform a simple simulation of a satellite in geostationary orbit (GEO), these parameters should be added to both gNB and UE command lines:
```
--rfsimulator.[0].prop_delay 238.74
```

For simulation of a satellite in low earth orbit (LEO), two channel models have been added to rfsimulator:
- `SAT_LEO_TRANS`: transparent LEO satellite with gNB on ground
- `SAT_LEO_REGEN`: regenerative LEO satellite with gNB on board

Both channel models simulate the delay and Doppler for a circular orbit at 600 km height according to the Matlab function [dopplerShiftCircularOrbit](https://de.mathworks.com/help/satcom/ref/dopplershiftcircularorbit.html).
An example configuration to simulate a transparent LEO satellite with rfsimulator would be:
```
channelmod = {
  max_chan=10;
  modellist="modellist_rfsimu_1";
  modellist_rfsimu_1 = (
    {
      model_name     = "rfsimu_channel_enB0"
      type           = "SAT_LEO_TRANS";
      noise_power_dB = -100;
    },
    {
      model_name     = "rfsimu_channel_ue0"
      type           = "SAT_LEO_TRANS";
      noise_power_dB = -100;
    }
  );
};
```
This configuration is also provided in the file `targets/PROJECTS/GENERIC-NR-5GC/CONF/channelmod_rfsimu_LEO_satellite.conf`.

Additionally, rfsimulator has to be configured to apply the channel model.
This can be done by either providing this line in the conf file in section `rfsimulator`:
```
  options = ("chanmod");
```
Or by providing this the the command line parameters:
```
--rfsimulator.[0].options chanmod
```

## gNB

The main parameters to cope with the large NTN propagation delay are cellSpecificKoffset, ta-Common, ta-CommonDrift and the ephemeris data (satellite position and velocity vectors).

The parameter `ntn-UlSyncValidityDuration-r17` indicates the maximum time duration from epochtime during which the UE can apply assistance information without having acquired new assistance information. i.e this enables UE to re-read SIB19 before timer with value ulSyncValidityDuration expires. The unit of the field is in seconds. Example values for GEO: 240s, MEO: 20s, LEO: 5s.
When SIB19 omits `epochTime-r17`, the UE uses the end of the scheduled SI window,
even if it received SIB19 in a later frame of that window (TS 38.331, NTN-Config).

The parameter `cellSpecificKoffset_r17` is the scheduling offset used for the timing relationships that are modified for NTN (see TS 38.213).
The unit of the field Koffset is number of slots for a given subcarrier spacing of 15 kHz.

The gNB reads the following raw values from `servingCellConfigCommon` (TS 38.331, TA-Info-r17).

- `ta-Common-r17` sets the common timing advance in steps of 4.072 ns (0 to 66485757).
- `ta-CommonDrift-r17` sets the drift in steps of 0.2 ns/s (-257303 to 257303).
- `ta-CommonDriftVariant-r17` sets the quadratic coefficient in steps of 0.02 ns/s² (0 to 28949).

The gNB sends either optional coefficient only when configured, including an explicit zero.
Both require `ta-Common-r17`. The UE uses zero for each missing coefficient.
At time t in seconds after the epoch, the common timing advance is
`common + drift * t + variant * t²` in ns after scaling the fields (TS 38.213, clause 4.2).

The following parameters describe the satellite position and velocity:

`positionX-r17`, `positionY-r17`, `positionZ-r17`:
X, Y, Z coordinate of satellite position state vector in ECEF. Unit is meter.
Step of 1.3 m. Actual value = field value * 1.3.

`velocityVX-r17`, `velocityVY-r17`, `velocityVZ-r17`:
X, Y, Z coordinate of satellite velocity state vector in ECEF. Unit is meter/second.
Step of 0.06 m/s. Actual value = field value * 0.06.

### Keplerian orbital parameters (`orbital-r17`)
  
As an alternative to the `positionVelocity-r17` state-vector representation  
above, `EphemerisInfo-r17` also supports the `orbital-r17` CHOICE, which  
describes the satellite orbit using classical Keplerian elements instead of  
a Cartesian position/velocity pair (see 3GPP TS 38.331, `Orbital-r17`).  
  
`semiMajorAxis-r17`:  
Semi-major axis of the orbit. Unit is meter. Offset 6500000 m, step 4.249e-3 m.  
Actual value = 6500000 + field value * 4.249e-3.  
  
`eccentricity-r17`:  
Orbit eccentricity (dimensionless). Step 1.431e-8.  
Actual value = field value * 1.431e-8.  
  
`periapsis-r17`:  
Argument of periapsis. Unit is radian. Step 2.341e-8 rad.  
Actual value = field value * 2.341e-8.  
  
`longitude-r17`:  
Longitude of ascending node (RAAN). Unit is radian. Step 2.341e-8 rad.  
Actual value = field value * 2.341e-8.  
  
`inclination-r17`:  
Multiply the signed field by 2.341e-8 rad. For negative field values add π radians.
  
`meanAnomaly-r17`:  
Mean anomaly at epoch. Unit is radian. Step 2.341e-8 rad. Unsigned field  
(range 0..2*pi); negative angles must be wrapped into [0, 2*pi) before  
conversion to the raw field value.  
  
In `servingCellConfigCommon`, provide all six position and velocity components,
all six orbital elements, or neither. The gNB rejects incomplete sets, mixed
representations and values outside the ASN.1 ranges. In libconfig files, append
`L` to values above 2147483647 for compatibility with older versions. Use plain
decimal integers on the command line.

Older libconfig snapshots may contain placeholders for absent fields. If all six
position and velocity values are `9223372036854775807L`, remove all six entries.
If `ta-Common-r17` is `-1` and `ta-CommonDrift-r17` is `0`, remove both entries.
For a valid common TA, keep a zero drift only if you want to broadcast it.

The RFsimulator LEO model overrides the static ephemeris. It sends a state vector
by default. Use `--channelmod.use_orbital 1` on the gNB to send orbital elements.
The built-in model assumes a non-rotating Earth and places the UE at the North Pole.
For this geometry Earth rotation has no line-of-sight component at the epoch.

The UE position and `positionVelocity-r17` use Earth-fixed coordinates (ECEF).
The orbital elements describe an inertial frame (ECI) aligned with ECEF at the epoch.
At that instant the UE subtracts the velocity due to Earth rotation from the inertial
velocity before computing timing advance and Doppler. The UE then uses circular propagation
for Earth-fixed speeds above 1000 m/s and constant velocity otherwise.

A static configuration omits `epochTime-r17`. The UE uses the end of the SI window
as the epoch each time it receives SIB19. Repeating the same values assumes the
same state at each epoch. A moving satellite needs updated ephemeris and timing
coefficients during the run.

```
...
# GEO satellite
      ntn-UlSyncValidityDuration-r17                                = 240;
      cellSpecificKoffset_r17                                       = 478;
      ta-Common-r17                                                 = 58629666; # 238.74 ms
      positionX-r17                                                 = 0;
      positionY-r17                                                 = 0;
      positionZ-r17                                                 = 32433846;
      velocityVX-r17                                                = 0;
      velocityVY-r17                                                = 0;
      velocityVZ-r17                                                = 0;
# Alternative to the six components above. GEO at longitude 0 requires the matching UE location
# position0 = { x = 6377900.0; y = 0.0; z = 0.0; }; in the UE configuration.
#      semiMajorAxis-r17                                             = 8393504354L; # 42164000.0 m
#      eccentricity-r17                                              = 0;
#      periapsis-r17                                                 = 0;
#      longitude-r17                                                 = 0;
#      inclination-r17                                               = 0;
#      meanAnomaly-r17                                               = 0;
# LEO satellite
#      cellSpecificKoffset_r17                                       = 40;
#      ta-Common-r17                                                 = 4634000; # 18.87 ms
#      ta-CommonDrift-r17                                            = -230000; # -46 µs/s
#      positionX-r17                                                 = 0;
#      positionY-r17                                                 = -2166908; # -2816980.4 m
#      positionZ-r17                                                 =  4910784; #  6384019.2 m
#      velocityVX-r17                                                = 0;
#      velocityVY-r17                                                = 115246; # 6914.76 m/s
#      velocityVZ-r17                                                =  50853; # 3051.18 m/s
...
```

Besides this, some timers, e.g. `sr_ProhibitTimer_v1700`, `t300`, `t301` and `t319`,  in the conf file section `gNBs.[0].TIMERS` might need to be extended for GEO satellites.
```
...
    TIMERS :
    {
      sr_ProhibitTimer       = 0;
      sr_TransMax            = 64;
      sr_ProhibitTimer_v1700 = 512;
      t300                   = 2000;
      t301                   = 2000;
      t319                   = 2000;
    };
...
```

To improve the achievable UL and DL throughput in conditions with large RTT (esp. GEO satellites), there is a feature defined in REL17 to disable HARQ feedback.
This allows to reuse HARQ processes immediately, but it breaks compatibility with UEs not supporting this REL17 feature.
To enable this feature, the `disable_harq` flag has to be added to the gNB conf file in the section `gNBs.[0]`
```
...
    min_rxtxtime = 6;
    disable_harq = 1; // <--

    servingCellConfigCommon = (
    {
...
```

The settings for a transparent GEO satellite scenario are already provided in the file `ci-scripts/conf_files/gnb.sa.band254.u0.25prb.rfsim.ntn.conf`.
Using this conf file, an example gNB command for FDD, 5 MHz BW, 15 kHz SCS, transparent GEO satellite 5G NR NTN is this:
```
cd cmake_targets
sudo ./ran_build/build/nr-softmodem -O ../ci-scripts/conf_files/gnb.sa.band254.u0.25prb.rfsim.ntn.conf --rfsim
```

To configure NTN gNB with 32 HARQ processes in downlink and uplink, add these settings in conf files under section `gNBs.[0]`
```
...
    num_dlharq = 32;
    num_ulharq = 32;
...
```

To simulate a LEO satellite channel model with rfsimulator in UL (DL is simulated at the UE side) either the `channelmod` section as shown before has to be added to the gNB conf file, or a channelmod conf file has to be included like this:
```
@include "channelmod_rfsimu_LEO_satellite.conf"
```

The settings for a transparent LEO satellite scenario are already provided in the file `ci-scripts/conf_files/gnb.sa.band254.u0.25prb.rfsim.ntn-leo.conf`.
Using this conf file, an example gNB command for FDD, 5 MHz BW, 15 kHz SCS, trasparent LEO satellite 5G NR NTN is this:
```
cd cmake_targets
sudo ./ran_build/build/nr-softmodem -O ../ci-scripts/conf_files/gnb.sa.band254.u0.25prb.rfsim.ntn-leo.conf --rfsim
```

### Four-step random access

When the gNB uplink and downlink frame timing differ, set `kmac-r17` in
`servingCellConfigCommon` to the offset in 15 kHz slots (1 to 512 ms).
For example, `kmac-r17 = 13;` signals 13 ms in SIB19 and in the target
cell configuration for handover. Omit the field for zero offset.

The gNB and nrUE use this offset to align the random access response window,
including for a dedicated handover preamble, and contention resolution after
Msg3. The offset shifts the start of monitoring without extending the configured
windows. `cellSpecificKoffset_r17` controls uplink scheduling separately.
This setting does not shift the radio frame timing or apply to two-step access.

### Service link polarization

Set `ntn-PolarizationDL-r17` and `ntn-PolarizationUL-r17` independently in an NTN
cell's `servingCellConfigCommon`. Both accept `0` (RHCP), `1` (LHCP) and `2` (linear).
If only DL is set, the nrUE uses it for UL too. A UL-only setting leaves DL
unspecified. Omitting both clears any previous polarization information.

The gNB signals the configured fields in SIB19 and in the handover target cell
configuration. The nrUE logs the effective polarization. This does not control
the antenna hardware.

### NTN neighbours in SIB19

Include `19` in `du_sibs` and keep at least one regular SIB, for example
`cu_sibs = [2];`. Add the neighbour list to `servingCellConfigCommon`.
A terrestrial cell can advertise NTN neighbours without configuring NTN for itself.

```cfg
ntn-NeighCellConfigList-r17 = (
  {
    physCellId-r17 = 11;
    carrierFreq-r17 = 497770;
    ntn-UlSyncValidityDuration-r17 = 240;
    positionX-r17 = 32433846; positionY-r17 = 0; positionZ-r17 = 0;
    velocityVX-r17 = 0; velocityVY-r17 = 0; velocityVZ-r17 = 0;
  },
  { physCellId-r17 = 12; carrierFreq-r17 = 497770; }
);
ntn-NeighCellConfigListExt-v1720 = (
  { physCellId-r17 = 13; carrierFreq-r17 = 499210; }
);
```

The first entry supplies its own NTN configuration. The second uses the
previous entry's configuration. Each list holds up to four cells.
An extension entry without a configuration uses the same position in the
ordinary list. In this example cell 13 uses cell 11's configuration.
The gNB requires an explicit configuration in at least one of the two positions.
When receiving a list from another gNB, the nrUE also handles an ordinary
entry that inherits its configuration. Put neighbours needed by older UEs
in the ordinary list.
Only the NTN configuration is inherited. An omitted PCI or carrier stays absent.

Use the same field names and units as for the serving cell. For static
assistance, configure only Earth-fixed positions with zero velocity and
constant common TA. A fixed epoch would recur every 10.24 s, so the gNB
rejects explicit neighbour epochs, orbital elements, nonzero velocity and
nonzero TA drift or drift variation in the configuration file.

For a moving neighbour, configure its PCI, carrier and validity duration
without a static position or common TA. For example, on serving PCI 0,
use this entry in the neighbour list.

```
{ physCellId-r17 = 1; carrierFreq-r17 = 497770; ntn-UlSyncValidityDuration-r17 = 5; }
```

Start the DU or integrated gNB with
`--telnetsrv --telnetsrv.shrmod ci --telnetsrv.listenaddr 127.0.0.1`.
On the local OAI command interface, `ci sib19_neighbour 0` returns the
serving cell's radio time in milliseconds across SFN wraps. Date the state
at its actual epoch on that clock. For example, for a state at 10237 ms
the complete update is

```
ci sib19_neighbour 0 1 497770 10237 0 0 5136687 1 0 0 245580 0 0
```

The arguments are serving PCI, neighbour PCI, SSB ARFCN, epoch in ms,
position X/Y/Z, velocity X/Y/Z, common TA, drift and drift variation.
Use the same integer units as in the configuration file. Use the serving
SSB ARFCN if the entry omits its carrier. An entry that inherits its NTN
configuration follows the source entry. Update that source directly.

Send fresh states regularly, for example once per second. The gNB checks
the entire update before accepting it. It selects a single version for
all beams at the start of each SI window. It omits the timed fields if
they would expire or their SFN would become ambiguous during the window
(512 frames from the epoch). The list and the other entries stay in place.
A UE can use previously received assistance until its signalled validity
expires. Use five seconds for prompt withdrawal and reacquisition.

The nrUE uses the nearest SFN for an explicit neighbour epoch. On an NTN cell
it takes an omitted epoch or validity duration from the serving cell. On a
terrestrial cell it uses the end of the SI window and a five-second fallback
duration. If neighbour assistance expires sooner, RRC brings forward the next
SIB19 read without changing serving-cell T430. On a terrestrial cell, set the
validity duration explicitly to avoid reading SIB19 every five seconds for
static assistance.

For a connected nrUE, configure the neighbour PCI in the intra-frequency
measurement object as well as in SIB19. Provide ephemeris and common TA for
both cells, signalling zero explicitly where applicable. The nrUE predicts
the difference in one-way delay and Doppler. It searches
around the predicted SSB arrival and corrects only the measurement samples.
The serving cell still determines the uplink timing and frequency.

This assumes the same SSB occasion, index and period at the two reference
points and a fixed UE position. The time-domain receiver searches within
10 microseconds of the prediction. An absent, expired or ambiguous match
leaves the ordinary measurement procedure in use.

In RRC_IDLE on an NTN cell, the nrUE measures neighbours in either SIB19
list with an explicit PCI and the same SSB ARFCN as the serving cell.
Each paging cycle it checks the serving SS-RSRP against the minimum in
SIB1 and `s-IntraSearchP` in SIB2 (TS 38.304 clause 5.2.4.2). It can skip
the search only above the threshold. It keeps measuring if samples or
thresholds are missing, or if SIB1 includes `q-QualMin`, because the nrUE
does not yet supply SS-RSRQ. Idle results stay local to the UE. They
do not trigger measurement reports or cell reselection.

For a (quasi-)Earth-fixed NTN cell, the gNB can signal a reference location
and a distance threshold in SIB19. In `servingCellConfigCommon` set, for example,

```
referenceLocationLatitude = 49.625;
referenceLocationLongitude = 6.125;
distanceThresh-r17 = 50;
```

Use degrees (north and east positive) and a threshold in steps of 50 m
(0 to 65525). In this example the nrUE must measure at or beyond 2500 m
even with a strong serving cell. It uses the configured UE position
(`position0` for the first UE) in ECEF metres and estimates the WGS 84
surface distance. It can start measuring early near the boundary, as it
allows for the reference point's coding uncertainty of less than 3 m
(TS 23.032 clause 6.1). With no usable position, reference location or
threshold, the other measurement rules still apply.

Set `t-Service-r17` in the same section to announce when the serving cell
will stop covering the area. Use an absolute count of 10 ms intervals
since 1900-01-01 00:00:00 UTC (0 to 549755813887). Append `L` to large
values with older libconfig versions. Omit the field for continuous service.

The nrUE starts measuring before that time even inside the reference
area with a strong serving signal. For each same-frequency neighbour
it allows the FR1 detection time in TS 38.133 Table 4.2C.2.3-1, plus
one paging cycle in total for the next decision. This assumes one SMTC
and allows for sequential searches. To defer the search, the nrUE needs a
time service that maintains the kernel's UTC synchronization status and
error estimate. If the clock is unavailable or unsynchronized, the nrUE
measures immediately. Once triggered, measurements continue until the
announced deadline changes, disappears or the idle measurements are reset.
A backward clock step cannot postpone the same deadline.

At startup the gNB checks that SIB19 fits an otherwise empty SI slot, including
the largest serving satellite update. If an SSB or SIB1 leaves too little
room, the gNB retries on the next occasion of the same beam in the SI window.
The cell still needs enough free occasions for all beams.

### Timing Advance Reports

Set `ta-Report-r17 = 1;` in an NTN cell's `servingCellConfigCommon` to request
a Timing Advance Report during random access. The gNB includes the field in
SIB19 and in the dedicated NTN configuration sent with a reconfiguration with
sync (TS 38.331 clause 6.3.2). Omit the setting to leave the field absent.

For nrUE, use `uecap0 = { release = 17; };` and a matching `--uecap_file`.
The first band must match `--band` and the serving band. It must include `uplink-TA-Reporting-r17`
and `uplinkPreCompensation-r17`. The default minimal capability advertises neither.
The split receiver (`--ue-fd`) does not apply NTN timing corrections.

The gNB stores the latest report for each UE in milliseconds (TS 38.321
clause 6.1.3.56).

To request reports from connected UEs, add the optional section under
`gNBs.[0]`.

```libconfig
tar-Config-r17 = {
  offsetThresholdTA-r17 = 0.5;
  timingAdvanceSR-r17 = 1;
};
```

The threshold accepts 0.5 ms or an integer from 1 to 15 ms. The UE compares
its timing advance with the value at the last report and sends a new report
when the change reaches the threshold (TS 38.321 clause 5.4.8). The gNB
includes the connected configuration after capability exchange if the UE
advertises `uplink-TA-Reporting-r17` for the serving band.

With `timingAdvanceSR-r17 = 1;`, a pending report can trigger a Scheduling
Request when the UE needs an uplink grant (TS 38.321 clauses 5.4.4 and 5.4.8).
The gNB includes this field only for a UE that also advertises
`sr-TriggeredBy-TA-Report-r17`. A UE advertising this capability must also
indicate `nonTerrestrialNetwork-r17` (TS 38.306 clause 4.2.6).
Either setting may be omitted independently.
Omitting the threshold disables threshold-triggered reports.

## NR UE

At UE side, only few parameters have to be provided, as the UE receives most relevant parameters via SIB19 from the gNB.
But to calculate the UE specific TA, the UE position has to be provided in the `ue.conf` file.
Also the LEO channel model has to be configured, e.g. by using an `@include` statement, just like on the gNB side:
```
...
position0 = {
    x = 0.0;
    y = 0.0;
    z = 6377900.0;
}

@include "channelmod_rfsimu_LEO_satellite.conf"
```

So an example NR UE command for FDD, 5MHz BW, 15 kHz SCS, transparent GEO satellite 5G NR NTN is this:
```
cd cmake_targets
sudo ./ran_build/build/nr-uesoftmodem -O ../targets/PROJECTS/GENERIC-NR-5GC/CONF/ue.conf --band 254 -C 2488400000 --CO -873500000 -r 25 --numerology 0 --ssb 60 --rfsim --rfsimulator.[0].prop_delay 238.74
```

For LEO satellite scenarios, the parameter `--ntn-initial-time-drift` must be provided via command line, as the UE needs this value to compensate for the time drift during initial sync, before SIB19 was received.
This parameter provides the drift rate of the complete DL timing (incl. feeder link and service link) in µs/s.

To perform an autonomous TA update based on the DL drift, the boolean parameter `--autonomous-ta` can be added.
If that parameter is omitted, the TA is continuously computed based on the SIB19 information.

For LEO satellite scenario we assume the LO to be very accurate and the main FO contribution comes from Doppler shift.
Therefore, we use the command line parameter `--cont-fo-comp 2` to continuously compensate the DL Doppler and pre-compensate the UL Doppler.
The initial Doppler frequency offset must be provided via command line with the parameter `--initial-fo`.

For other information on optional NR UE command line options, please refer [here](./runmodem-nrue.md#optional-nr-ue-command-line-options).

So an example NR UE command for FDD, 5MHz BW, 15 kHz SCS, transparent LEO satellite 5G NR NTN is this:
```
cd cmake_targets
sudo ./ran_build/build/nr-uesoftmodem -O ../targets/PROJECTS/GENERIC-NR-5GC/CONF/ue.conf --band 254 -C 2488400000 --CO -873500000 -r 25 --numerology 0 --ssb 60 --rfsim --rfsimulator.[0].prop_delay 20 --rfsimulator.[0].options chanmod --time-sync-I 0.1 --ntn-initial-time-drift -46 --initial-fo 57340 --cont-fo-comp 2
```


### Interoperability testing with OCUDU gNB
> Follow the [OCUDU documentation](https://docs.ocudu.org/tutorials/ntn/) to build gNB and install the external GNU radio emulator

1. GNU Radio Emulator
  - [geo_ntn_channel_emulator.py](https://gitlab.com/ocudu/ocudu_docs/-/blob/main/docs/tutorials/ntn/assets/geo_ntn_channel_emulator.py)
```bash
python3 geo_ntn_channel_emulator.py --channel-delay-us=119680 --samp-rate=7.68e6
```

2. OCUDU gNB
   - [gnb_zmq.yml](https://gitlab.com/ocudu/ocudu_docs/-/blob/main/docs/tutorials/ntn/assets/gnb_zmq.yml)
       <details>
       <summary>modify the following value </summary>
    
       ```bash
       # Update amf and zmq related IP address based on your setup
    
       # Set the exchanged samples with the GNU Radio emulator 
       ru_sdr:
         srate: 7.68
       ```
    
       </details>

   - [geo_ntn.yml](https://gitlab.com/ocudu/ocudu_docs/-/blob/main/docs/tutorials/ntn/assets/geo_ntn.yml)
       <details>
       <summary>modify the following value </summary>
    
       ```bash
       # Set Preamble Format 
       prach:
         prach_config_index: 27
       ```
    
       </details>

```bash
sudo ./apps/gnb/gnb -c gnb_zmq.yml -c geo_ntn.yml
```

3. OAI nrUE
- We calculated the value for `position0` in `ue.conf` based on the geodetic position used
when testing this same OCUDU gNB against an [Amarisoft UE](https://gitlab.com/ocudu/ocudu_docs/-/blob/main/docs/tutorials/ntn/assets/ue-nr-ntn-geo.cfg?ref_type=heads#L38),
converted to ECEF via the standard WGS84 geodetic-to-ECEF formula:
  ```bash
  position0 = {
    x = -4242224.3;
    y =  4755940.1;
    z =  -253924.6;
  };
  ```
```bash
sudo ./nr-uesoftmodem -O ../targets/PROJECTS/GENERIC-NR-5GC/CONF/ue.conf --band 256 -C 2185000000 --CO -190000000 -r 25 --numerology 0 --ssb 60 --uecap_file ../targets/PROJECTS/GENERIC-NR-5GC/CONF/uecap_ports1.xml --device.name oai_zmqdevif --zmq.[0].tx_channels tcp://127.0.0.1:2101 --zmq.[0].rx_channels tcp://127.0.0.1:2100
```
