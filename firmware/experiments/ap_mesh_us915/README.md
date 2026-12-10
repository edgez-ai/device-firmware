# US915 AP + Mesh concurrency experiment

Independent radio-only profile for the EZ-DEV54 carrier. Production configuration,
factory data and persisted settings are not changed. Run only under the confirmed
permitted or compliant shielded test conditions.

Stage 1 starts a native open HaLow AP on US S1G channel 25 (914.5 MHz / 1 MHz)
and attempts an additional firmware MESH VIF through the same initialized driver.
Allocation is a capability probe, not proof of mesh beaconing, peering or forwarding.
The ordinary EdgeZ companion currently hands the radio from the reference driver
to an exclusive RF-only driver; it must not be used to fake concurrent operation.

Build: `pio run -d firmware/experiments/ap_mesh_us915`.
Raw artifacts are under the ignored root artifacts directory. No mass erase is
part of this experiment; back up the running image and settings before flashing.

## OpenWrt reference and embedded implementation boundary

Reference: Morse Micro `morse_driver` (local version reports 1.16.4 with
pre-existing modifications). `mac.c:morse_mac_config_wiphy` advertises
STA/AP/MESH combinations when firmware capabilities permit them, with one shared
channel. `beacon.c:morse_beacon_irq_enable` and `morse_beacon_init` use per-VIF
beacon interrupts and per-VIF tasklets.

The embedded SDK differs: its native beacon state is global, while the existing
EdgeZ raw-RF adapter owns initialization, teardown, and callbacks exclusively.
Starting both existing stacks independently is therefore not a valid solution.
The shared implementation needs one radio lifetime, VIF-based RX/TX ownership,
and independent AP/Mesh beacon handling on the same channel. Existing EdgeZ
Mesh security and BATMAN routing should remain above that boundary.

## Capability-probe status

The first programmed probe started the AP successfully but the additional MESH
interface command returned SDK status 14. This does not establish a hardware
limitation: the SDK may retain a boot-only placeholder interface. The second
compiled probe releases only that placeholder in the native UMAC event context,
preserves the AP, and captures the raw firmware result before error mapping.
It has not yet been programmed because current SWD target access fails despite
normal reference voltage. No recovery or mass erase has been performed.

AP association, Mesh peering, simultaneous traffic, and AP-to-Mesh forwarding
remain separate unverified checks. Interface allocation alone proves none of
those outcomes.

An independent HC33 native-STA test subsequently observed and associated with
the AP from the first nRF54 probe (US channel 25, 1 MHz). This confirms AP
beacon reception and L2 association over the air, despite current SWD access
failure. It does not confirm the additional Mesh interface or traffic relay.

## Second probe: verified interface allocation

After SWD access recovered, the second image was programmed and verified.
The settings/factory region compared byte-for-byte unchanged. New runtime
results: native boot STA VIF 0, AP VIF 1, STA role mask 1 (NONE), idle placeholder
released, firmware ADD_INTERFACE result 0, SDK result 0, MESH VIF 0. AP local
state continued to query successfully after allocating MESH.

This establishes that the firmware can allocate AP and MESH concurrently when
the unused native placeholder is released. The original status 14 was therefore
resolved by freeing the occupied interface slot, without mass erase or firmware
replacement on the radio. Mesh beaconing, peering and forwarding are not yet
implemented by this allocation-only probe.

Follow-up air check after the second nRF54 probe: HC33 native initialization
and scan completed successfully, but the target AP was not observed on this
scan and no association was attempted. Thus successful local AP-state queries
and MESH VIF allocation do not establish that the AP continued beaconing. This
is an unresolved runtime issue; neither AP/Mesh air coexistence nor Mesh
forwarding should be reported as passed.

## Source debug build

`prepare.py` resolves `EDGEZ_HALOW_MESH_SOURCE_ROOT` from the environment,
defaulting to the sibling `edgez-halow-mesh` checkout, and fails if its Zephyr
component is missing. All 33 common/Zephyr core translation units are compiled
into `edgez_mesh_source` from that checkout with
`EDGEZ_DIAGNOSTICS_ENABLED=1`; no protected EdgeZ prebuilt core archive is used.
The application links the diagnostic sink and Mesh beacon encoder from that
source library. Unused core objects are subject to normal link-time garbage
collection. The full Mesh RF runtime is **not yet attached or started** by this
allocation probe; compiling the source core is not proof of Mesh operation.

Zephyr application DEBUG and RTT are enabled; unrelated modules retain INFO defaults to avoid SPI trace flooding. Selected native interface,
command, and beacon driver files use `MMLOG_LEVEL_OVRD=6`. Diagnostics report
beacon enable state, owner VIF, successfully queued beacon count (not measured
air transmissions), configured interval, and driver-started state before and
after Mesh VIF allocation and periodically afterward. The source encoder
prepares a Mesh beacon but does not transmit it. This keeps one native RF
owner and avoids starting the exclusive second-driver adapter.

```sh
EDGEZ_HALOW_MESH_SOURCE_ROOT=/path/to/edgez-halow-mesh \
  pio run -d firmware/experiments/ap_mesh_us915
```

The standalone profile explicitly locates Zephyr's Python object generator
from the PlatformIO framework package because this host's CMake requires that
path even when packaged Python files have no executable bit. This is a local
profile workaround, not a shared framework patch. Large build/flash/RTT logs
and fallback images remain ignored local artifacts; no automatic commit/push.

### Source-debug hardware observation

The targeted source-debug profile built successfully (native linker: flash
1,026,016 bytes, RAM 243,308 / 262,144 bytes, 92.81%). All 33 source units have
`EDGEZ_DIAGNOSTICS_ENABLED=1`; selected native driver translation units have
`MMLOG_LEVEL_OVRD=6`. ELF symbols confirm source diagnostic and beacon-encoder
functions are linked. The application was programmed, verified, and reset;
settings/factory bytes remained unchanged. RTT captured live source diagnostics.

AP beacon state before Mesh allocation: enabled=1, owner VIF=1, queued=21,
interval=100 TU. After successful Mesh allocation on VIF=0, AP remained enabled
on VIF=1; queued count subsequently increased 118, 216, 314, 411, 509. These
counts are successful host queue submissions, **not firmware TX completion or
measured over-the-air transmissions**. The source Mesh encoder returned 0 and
prepared 93 bytes; that Mesh beacon was not transmitted. HC33 initialized and
completed its follow-up scan but did not observe the AP, so association was not
attempted. The AP/Mesh air-interface issue remains unresolved.

A first debug image enabled all Zephyr DEBUG messages and flooded RTT with SPI
traces. The final programmed image retains INFO as the unrelated-module default
and DEBUG for the test/EdgeZ/selected wireless paths. Large raw logs are local
only; the previous allocation-probe image is preserved as an ignored fallback.
The local source checkout itself remains unmodified; no commit or push was made.

## AP-only control profile

Build with `pio run -d firmware/experiments/ap_mesh_us915 -e ap-only-us915`.
The application uses `AP_MESH_AP_ONLY=1`: it does not remove the native boot
STA placeholder, allocate MESH, prepare a Mesh beacon, or start a Mesh runtime.
SSID, US channel 25 (914.5 MHz / 1 MHz), open security, native SDK, source-core
build and targeted DEBUG/RTT configuration remain the same for comparison.
The default AP/Mesh allocation profile is preserved separately.

This profile built successfully and its ELF contains the AP-only marker but
not the concurrent-MESH-allocation marker. Normal programming and verification
passed, with settings/factory bytes unchanged. New startup RTT explicitly
reported AP-only mode and AP enable result 0. Beacon submissions increased
21 -> 118 -> 216 while AP remained enabled on VIF 1.

HC33 independently observed the AP at approximately -67 dBm / 1 MHz, completed
its scan successfully, and reached STA CONNECTED / AP ASSOCIATION PASS. This
confirms AP beacon reception and L2 association, not DHCP/IP traffic or relay.
In contrast, the preceding AP+allocated-MESH probe was not observed on its
HC33 follow-up scan. The difference is associated with placeholder removal
and/or MESH creation; these two actions have not yet been isolated separately.
The nRF54 is left running this AP-only control, with DEBUG/RTT available.

## AP-only DTIM=10 profile

Build with `pio run -d firmware/experiments/ap_mesh_us915 -e ap-only-dtim10-us915`.
This inherits AP-only and sets `custom_dtim_period=10`. Since the Zephyr wrapper
only exposes max-station configuration, the isolated build generates a copy of
native `umac.c` that copies the AP enable arguments and overrides only
`dtim_period` before invoking the unchanged native AP startup path. The shared
SDK is untouched. The generated-signature match is checked at configure time.
The active AP configuration is read back through a test-only `mmwlan*` helper.

The profile built successfully and was normally programmed and verified, with
settings/factory bytes unchanged. Live startup RTT confirmed
`beacon_tu=100 DTIM=10 count=8`. The AP-only marker was present, no Mesh VIF
allocation was executed, and beacon queue submissions continued increasing.
At 100 TU per Beacon, ten Beacon intervals correspond to 1.024 seconds. This
is the configured DTIM period, not measured application latency or power savings.
HC33 retains its existing power-save-disabled test settings; association alone
cannot establish low-power delivery, multicast buffering, or client current.

### DTIM=10 peer result

The enhanced HC33 application was programmed at the existing `ota_0` offset
and verified, without writing the bootloader, partition table or data areas.
HC33 initialized successfully, observed the AP at about -71 dBm / 1 MHz, read
Beacon interval 100 TU from the received scan frame, and reached CONNECTED /
AP ASSOCIATION PASS. The scan frame did not contain a TIM IE, so this run
did **not** independently confirm DTIM=10 over the air. DTIM=10 is confirmed
by the nRF54's normalized active AP configuration readback. Client power save,
IP traffic, multicast delivery and latency/current measurements were not tested.
Final state: nRF54 running AP-only DTIM=10, targeted DEBUG/RTT retained; HC33
associated using the diagnostic STA application. No commit/push was performed.

## Independent HC33 received-Beacon confirmation

The scan callback only exposed a probe/scan frame without TIM. A subsequent
isolated HC33 build now creates a local copy of native `umac_connection.c` and
adds a read-only observer at `umac_connection_process_beacon_ies`. The original
SDK datapath has already checked the received S1G Beacon's source against the
selected AP BSSID and removed optional S1G header fields before this callback.
The shared SDK checkout and nRF54 AP firmware were not changed for this test.
The observer reads TIM element 5 directly from the received IE bytes, without
using any nRF54 configuration or hardcoded expected DTIM value. Logging is
bounded to the first 40 received Beacons.

The HC33 application built, was normally programmed at its existing application
offset, verified, booted and associated. Raw receiver logs contain 40 complete
Beacon observations; every received `DTIM_period` was 10. The count decremented
consistently modulo 10, including `2,1,0,9,8,...`. Count-zero frames occurred at
samples 3, 13, 23 and 33. Receiver log-time differences between these were
1030, 1020 and 1030 ms; individual arrival differences were 100 or 110 ms.
These are host-side timing observations with approximately 10 ms tick resolution,
not precision RF timestamps. They are consistent with the received 100-TU
Beacon interval and 1.024-second nominal DTIM cycle. The first Beacon preceded
the CONNECTED event slightly; the remaining observations followed association.

This **does independently confirm the AP-advertised DTIM=10 from HC33**,
superseding the earlier scan-only evidence limitation. It does not measure
power, multicast delivery, IP traffic or application latency. The AP remains
AP-only DTIM=10; HC33 remains associated with its original power-save-disabled
configuration. Raw logs and firmware backups remain local; no commit/push.

DTIM is an AP-wide advertised parameter, not negotiated per STA by HC33. The
local SDK exposes `mmwlan_set_listen_interval` for a STA's listen interval
(before connection) and separately provides TWT requester support. No listen
interval, non-TIM, TWT or power-save settings were changed during this capture.

### Fresh receiver recheck and negotiation scope

A second capture was performed by resetting only HC33, with no firmware, AP
parameters or power-save settings changed. Forty new received Beacon records
all advertised DTIM period 10, with correct modulo-10 countdown. Count zero
occurred at samples 10, 20, 30 and 40; receiver log-time intervals were 1020,
1020 and 1030 ms. Association passed again. This remains a reception/parameter
check, not a station sleep-current or negotiated-sleep test.

Protocol clarification: AP-wide DTIM period is not changed by a STA's Listen
Interval. However, the Morse SDK also exposes non-TIM mode negotiation in
combination with a Listen Interval; this lets a supported STA/AP pair use
PS-Poll at the STA's listen interval instead of following TIM. The current
AP's acceptance of such a request has not been tested. The earlier summary
mentioning only Listen Interval omitted this additional negotiation path.
Neither non-TIM nor WNM/TWT was enabled during either Beacon capture.

## One-way UDP workload for AP-board power observation (prepared, not yet run)

The requested workload observes the nRF54+FGH200 AP board: HC33 sends one
64-byte UDP payload per second for 60 seconds. A new isolated nRF54 profile
`ap-dtim10-udp-power-us915` inherits AP-only / DTIM=10 and enables a one-entry
socket poll configuration. It binds a local-only static test address and waits
without periodic application polling/logging. The receiver checks the 8-byte
magic, session tag, sequence number and all remaining payload bytes, counts
unique packets/duplicates/invalid payloads, and prints only start/end summaries.
There is no application echo; normal Wi-Fi ACK and ARP traffic still exists.

HC33 uses a local static address without a gateway or DHCP. Its blocking UART
command `power` triggers 10 seconds quiet baseline, then 60 x 64-byte UDP sends
at 1 Hz, then stops sending and waits for another command. Successful local
`sendto` calls are queued-send evidence only; AP receiver counts are required
to claim delivery. The payload total would be 3840 bytes, excluding UDP/IP,
Wi-Fi headers, ARP and MAC ACKs. Existing radio, DTIM, source-core diagnostic
and HC33 power-save-disabled settings are preserved. For measurement, finish
SWD/RTT capture before the quiet baseline; retrieve AP summaries afterward.
USB/debug circuitry and configured logging remain part of the measured setup.

Both applications built successfully. The nRF54 image contains the UDP receiver
marker, with native link RAM 243284 bytes / 256 KiB. No actual UDP workload has
run yet: normal AP programming was blocked before writing by SWD connection
failure despite 3.303 V reference; HC33 application flashing was interrupted
first at 230400 baud, then at 115200 baud. Hardware identity matched the
original HC33 backup before retry. A ROM-loader retry also reported serial
stream corruption. No mass erase/recover was attempted; original images and
settings/factory backups remain local. The HC33 new application is not verified
complete and must be normally reprogrammed after hardware reconnection. AP
new-image programming did not occur. A full board power-cycle/reconnection has
been requested before proceeding. No packet-delivery or power result is claimed.
