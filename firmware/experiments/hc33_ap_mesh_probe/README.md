# HC33 peer for the nRF54 AP/Mesh experiment

Native HaLow scan and open-AP association probe, Bluetooth disabled. This first
stage is not a Mesh peering test and does not infer a missing mesh from a native
station scan. Target AP: EZ-AP-MESH-TEST, US domain. Use only in the user-confirmed
permitted or shielded environment. Factory, NVS and device-data partitions are
preserved; never erase-all or erase NVS in this experiment. Back up the current
HC33 flash before programming.

## Build status and host workaround

PlatformIO configures the ESP-IDF project but this host currently fails in its
SCons stage (`SCons.Tool.FortranCommon` missing). After configuration, the
application was successfully linked directly with the generated Ninja build:

```sh
export IDF_PATH="$HOME/.platformio/packages/framework-espidf"
export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"
"$HOME/.platformio/packages/tool-ninja/ninja" \
  -C ../../../artifacts/hc33-ap-mesh-probe/build/hc33-probe \
  hc33_ap_mesh_probe.elf
```

Convert that ELF with a working ESP-IDF Python environment and `esptool
--chip esp32s3 elf2image --flash_mode dio --flash_freq 80m --flash_size 16MB`.
The resulting application fits the existing 3 MiB `ota_0` partition. Program
only the application at its existing offset `0x10000`; do not program a new
bootloader, partition table, or OTA-selection data for this experiment.

The local wrapper adds the native `mmhalow.c` adapter omitted by the pinned
component and excludes private Mesh runtime archives from this native STA
probe. Its AES-unwrapping helper is namespaced to avoid a collision with
ESP-IDF's separate 2.4 GHz supplicant. No shared SDK checkout was edited.


## Observed hardware result

The application-only flash was verified and booted on the confirmed HC33.
Native HaLow initialization returned 0; the target AP was observed at roughly
-66 dBm with 1 MHz bandwidth; scan completed successfully; STA association
reached CONNECTED and the probe reported AP ASSOCIATION PASS. This is an L2
association result, not an IP/DHCP, Mesh peering, or forwarding result. The nRF54
was still running the first AP/Mesh capability probe at this point. Raw serial
logs remain local and are not part of this source profile.

Follow-up air check after the second nRF54 probe: HC33 native initialization
and scan completed successfully, but the target AP was not observed on this
scan and no association was attempted. Thus successful local AP-state queries
and MESH VIF allocation do not establish that the AP continued beaconing. This
is an unresolved runtime issue; neither AP/Mesh air coexistence nor Mesh
forwarding should be reported as passed.

## TIM/DTIM observation

The native scan callback logs the target AP's received Beacon interval and
parses bounded TLV IEs for TIM (element ID 5), reporting the received DTIM count
and period when present. A scan/probe-response frame without TIM is explicitly
reported as lacking air-interface DTIM evidence, not treated as a DTIM failure.
The client power-save configuration and association behavior remain unchanged.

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
