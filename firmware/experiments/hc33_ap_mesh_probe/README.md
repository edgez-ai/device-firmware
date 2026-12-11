# HC33 peer for the nRF54 AP/Mesh experiment

## Explicit STA/IP and Mesh peer applications

The three application selectors are OFF by default and mutually exclusive.
`HC33_STA_PING=ON` retains native scan/association, uses transient
10.88.0.2/24 on the HaLow netif, and sends eight ICMP requests to 10.88.0.1.
A PASS requires eight replies. The nRF shared debug configuration supplies
the test address and sufficient IPv4 interface state. This is a separate
data-path gate; association and DTIM reception do not imply its success.

`HC33_MESH_PEER=ON` selects a source-built RF-only backend, without the native
STA UMAC or production provisioning service. Set
`EDGEZ_HALOW_MESH_SOURCE_ROOT` to the editable Mesh checkout. It explicitly
uses open `EZ-MESH-TEST`, US 914.5 MHz/1 MHz, 100 TU and DTIM10. It does not
load production Mesh credentials or write NVS. A copied, bounded event queue
serializes RX/status events and timers in the application task. Software
management Beacons preserve the same open-auth/no-forwarding normalization
as the nRF diagnostic sender. A real established count requires received
Mesh discovery and MPM exchange; no firmware command ACK is a peering pass.
The peer stops after 180 seconds or a hardware-restart event.

Example configure (use the ESP-IDF environment described below):

```sh
export EDGEZ_HALOW_MESH_SOURCE_ROOT=/path/to/edgez-halow-mesh
cmake -DHC33_MESH_PEER=ON -DHC33_MESH_PEER_CONTINUOUS=OFF \
  -DHC33_STA_PING=OFF \
  -DHC33_DUAL_BEACON_OBSERVER=OFF \
  -S firmware/experiments/hc33_ap_mesh_probe \
  -B artifacts/hc33-ap-mesh-probe/build/hc33-probe
```

This test wrapper supplies the RF boundary's SPI/pool/shim link dependencies
and links the real regulatory database. No vendor checkout is edited.
Only the existing HC33 application slot is programmed, with the original
STA observer image retained for rollback. These applications are test tools,
not a claim that IP or cross-node Mesh peering has passed hardware validation.

## Mesh restart discovery

The explicit RF-only Mesh application enables `HC33_MESH_DISCOVERY_RX` by
default. A small control function compiled in `morse_rf_boundary` calls the
SDK's `mmdrv_cfg_scan(true)` after runtime startup, requesting discovery-frame
delivery on the configured channel. This starts no scan job, hopping or probe
transmission. It is not enabled for the native STA or passive-observer programs.
The setting can be disabled with `-DHC33_MESH_DISCOVERY_RX=OFF` for a control build.
The receive filter is disabled before a normal runtime stop; initialization
failure tears down the radio rather than claiming a working Mesh peer.

This matters when an MCU restarts while the gateway retains its old neighbor
entry: receiving a matching Mesh Beacon lets the fresh runtime initiate its
own peering exchange. A retained gateway ESTAB entry alone is not a recovery
pass. The single RF owner may receive discovery packets tagged VIF 255; the
runtime still checks channel and Mesh ID before discovering a neighbor.
`DISCOVERY S1G` and `JETSON_MESH` count actual received Beacons independently
of successful peer states. Per-Beacon RX/TX UART logs are suppressed; peering
logs and periodic counters remain. The application event queue is bounded to
64 frames to accommodate discovery/handshake bursts. The raw-observer queue
is separate and remains at 32 frames.

## Raw AP + Mesh Beacon receiver

The independent receiver is selected with the ESP-IDF CMake cache option
`HC33_DUAL_BEACON_OBSERVER=ON` (default OFF). It creates a firmware monitor VIF
using the same ADD_INTERFACE monitor type used by the OpenWrt Morse driver,
holds US 914.5 MHz / 1 MHz, disables chip PS, and enables a receive scan filter.
It does not start a scan job, hop channels, transmit probes or associate.

The test component creates local driver/UMAC source copies. It taps received
802.11 frames before native STA/BSSID filtering, copies them to a bounded
queue, and releases native packets exactly once. It accepts both normal
management Beacons and S1G extension/short Beacons, including optional next
TBTT, CSSID and ANO fields. AP TIM values come from received IE bytes. Mesh
identification separately reports source-address and Mesh-ID matches, so an
ordinary infrastructure scan is not used to infer missing Mesh Beacons.

Against an existing configured ESP-IDF build, use the toolchain/Python setup
from the build workaround below, then:

```sh
cmake -DHC33_DUAL_BEACON_OBSERVER=ON -DHC33_MESH_PEER=OFF \
  -DHC33_MESH_PEER_CONTINUOUS=OFF -DHC33_STA_PING=OFF \
  -S firmware/experiments/hc33_ap_mesh_probe \
  -B artifacts/hc33-ap-mesh-probe/build/hc33-probe
ninja -C artifacts/hc33-ap-mesh-probe/build/hc33-probe hc33_ap_mesh_probe.elf
python3 tests/test_hc33_dual_beacon.py
```

Convert the ELF using the documented ESP32-S3/DIO/80-MHz/16-MB settings. Only
the existing application slot at `0x10000` is programmed. Reuse the known STA
observer image for rollback. To build the normal STA observer again, explicitly
configure all application selectors and `HC33_MESH_PEER_CONTINUOUS` OFF; do not
leave a reused cache in another mode.
The original `main/main.c` scan/association observer remains unchanged.

Raw capture is bounded to 180 seconds, 32 queued frames and 40 detailed records
per target role, with two redacted frame samples per role. Counters separate
CRC, parsing, channel and queue-drop errors. No data-frame payloads or unknown
network identifiers are dumped. The raw mode is a receive experiment; it does
not itself establish STA association or Mesh peering.

Hardware milestone: with monitor initialization returning API/firmware 0,
AP-only calibration received 198 S1G AP Beacons with DTIM period 10 and zero
errors. During the nRF54 Mesh runtime a last periodic snapshot reported 1079
AP S1G Beacons and 1034 legacy Mesh Beacons simultaneously; all 1079 AP TIMs
advertised period 10. Forty detailed AP samples retained valid count cycling.
After Mesh STOP/removal, AP reception continued and Mesh reception stopped.
Raw logs and samples remain local; see `docs/AP-MESH-SHARED-DEBUG.md` for the
separate historical scan/association failures and current scope.

Native HaLow scan and open-AP association probe, Bluetooth disabled. This first
stage is not a Mesh peering test and does not infer a missing mesh from a native
station scan. Target AP: EZ-AP-MESH-TEST, US domain. Use only in the user-confirmed
permitted or shielded environment. Factory, NVS and device-data partitions are
preserved; never erase-all or erase NVS in this experiment. Reuse the existing
verified rollback image; this session does not create additional device backups.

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

Build checkpoint for the additional applications: native STA/ping and RF-only
Mesh peer both compile and link locally. The RF-only MM6108 SPI shim, packet
pool and radio boundary have explicit static-library dependencies; no native
STA UMAC is linked into that peer. The received-Beacon parser is also available
in the peer event queue, so any AP/Mesh frames it actually receives are counted
separately. Mesh-VIF filtering may omit foreign AP frames; a zero AP count is
not evidence of no AP transmission. Peering remains unverified until deployed.

The initial IP gate currently fails both during Mesh activity and after Mesh
STOP, despite successful association. AP IPv4 interface allocation/readiness
was initially missing in the bench and has been added in the nRF diagnostic
configuration. Further native datapath diagnosis is required; no IP PASS is
claimed by this build checkpoint.

Follow-up IP gate passed after correcting the nRF bench's AP netif selection:
with Wi-Fi NM disabled, the generic SAP lookup had selected STA. In one nRF
boot, HC33 reset/associated before Mesh START and twice during active Mesh;
all three windows received eight of eight ICMP replies and 40 DTIM-period-10
Beacons each. See the latest milestone in `docs/AP-MESH-SHARED-DEBUG.md`.
The earlier failed IP measurements above are historical, not the current gate.

Hardware Mesh milestone: the RF-only application completed open MPM peering
with nRF54 AP/Mesh, independently reporting one ESTABLISHED peer on both ends.
A fresh HC33 reset during active nRF Mesh also rejoined successfully. Received
Mesh Beacons/MPM actions and firmware peer-state updates provide the evidence;
no secure data forwarding is claimed. See the latest shared-debug milestone.

## Continuous peer bench

For an explicit live bench, set `HC33_MESH_PEER=ON` and
`HC33_MESH_PEER_CONTINUOUS=ON`, keeping STA/ping and raw observer OFF. This
modifier removes the 180-second test deadline; hardware restart/fault still
ends the runtime. Leaving it OFF retains the bounded default. Use nRF profile
`ap-mesh-openwrt-live-dtim10-us915` for the matching continuous shared AP/Mesh
backend. The nRF project default remains the verified AP-only rollback.

Both live applications retain peering/state/MPM diagnostics and 10-second
counters while suppressing repetitive per-Beacon logging. Allocations stay
bounded. The HC33 event queue is released only after the RF callback worker is
unbound when a runtime exits. Continuous mode is still an explicit open,
no-forwarding diagnostic application; it does not enable security or routing.

## Temporary credentials for a configured gateway

Dispatch `Build HT-HC33 firmware` with `sta_probe=true` to build only the native
STA test in the pinned ESP-IDF container. `HC33_STA_UART=ON` keeps credentials
out of source, build arguments and artifacts. On UART0 at 115200 baud the image
prints `HC33_STA_CONFIG_READY`, then accepts one line within 90 seconds:
`HC33_STA <SSID encoded as hex> <password encoded as hex, or '-' for open>`.
Hex is transport encoding, not encryption: supply it only over the local USB
connection. The input is never echoed or saved to NVS. A secured network uses
native SAE with PMF; credentials are copied to the native adapter's RAM.

This mode uses DHCP, pings the obtained gateway eight times, and retains the
40-frame received-Beacon TIM observer. Association, DHCP, ping and received
DTIM are separate reported checks. It does not run Mesh or change the gateway.
Program only the existing 3 MiB application slot at 0x10000 after checking
board identity and partition layout; never flash CI bootloader/partition files.

The UART gateway profile uses three bounded directed scans of US channel 25,
914.5 MHz / 1 MHz, at 1500 ms per dwell. This covers the 1024 ms DTIM10 full
Beacon interval; the native default 30 ms wildcard dwell is insufficient to
establish absence of an AP. The same channel/dwell is used for the first three
native connection scans. This is a fixed bench profile, not a production roam
policy. CI includes the resolved sdkconfig alongside the application.
