# nRF54 shared-radio Mesh debug experiment

## Updated air evidence: both Beacons are received

The HC33 raw-monitor milestone below **supersedes the earlier inference that
the AP stopped transmitting**. Native STA scan/association failed, but that
did not establish absence of AP Beacons. A calibrated, same-channel raw
receiver now independently receives both AP and Mesh Beacons together.

Using nRF54 sender checkpoint `79125d3` and the isolated HC33 raw observer,
914.5 MHz / 1 MHz was held throughout. HC33 monitor creation returned API and
raw firmware status 0 (VIF 1). Last periodic receiver snapshots were:

| Window | AP S1G Beacons | Mesh legacy Beacons | AP TIM period-10 frames |
| --- | ---: | ---: | ---: |
| Before Mesh runtime | 101 | 0 | 101 |
| During active Mesh runtime | 1079 | 1034 | 1079 |
| After successful Mesh STOP/removal | 197 | 0 | 197 |

These are cumulative **periodic snapshots**, not complete-window totals or
peer counts. All windows had zero reported CRC, parser, channel or queue-drop
errors. Forty detailed AP samples in each window advertised period 10 with
valid modulo-10 counts. AP frames matched both the expected AP source and
SSID; Mesh frames matched both the distinct Mesh source and Mesh ID. AP
Beacons were S1G extension frames (`0x001c`); current software Mesh Beacons
were legacy management frames (`0x0080`). The latter confirms reception of
the diagnostic frames, not standards interoperability or established peering.

Redacted AP frame samples before/during Mesh had equal length (101 bytes) and
differed only at timestamp offsets 11..13 and TIM-count offset 34. Static AP
Beacon content therefore showed no regression in these samples. The original
STA scan/association problem remains a separate RX/discovery-path issue.
Raw evidence is local under `artifacts/ap-mesh-dual-beacon-20261210/`; sample
MAC fields are redacted. See the HC33 experiment README for the receiver and
portable parser tests. No device backup is needed for subsequent tests in
this session; existing verified rollback images are reused.

## Continuous debug entry and final state

The explicit `ap-mesh-openwrt-live-dtim10-us915` nRF profile sets
`AP_MESH_RUN_SECONDS=0`. The existing shared debug profile retains its
120-second limit; the default remains `ap-only-dtim10-us915`. HC33's explicit
`HC33_MESH_PEER_CONTINUOUS=ON` modifier removes its 180-second peer-test limit;
OFF keeps the bounded default. Neither option adds security or forwarding.

Both live applications were built, programmed application-only and verified.
They reported the zero/continuous setting on hardware. During a 215-second
capture, the nRF peer remained ESTABLISHED past its old 120-second deadline;
HC33 still reported ESTABLISHED at 191286 ms, beyond its old 180-second limit.
The last nRF snapshot received 1606 frames and completed 1714 management TXs;
AP remained enabled on VIF 1 with its Beacon queue advancing. The two initial
nRF failed-TX reports did not increase after peering recovered. No event drops
or hardware restarts were reported. HC33 reported zero TX/protocol failures,
restarts and event drops. These are bounded observations of live mode, not a
long-duration reliability or throughput certification.

Repetitive per-Beacon debug messages are suppressed; MPM/state diagnostics and
10-second counters remain. Queues/frame storage remain bounded. On HC33 exit,
the RF worker is unbound before the observer and event queue are released.
At completion the devices are intentionally left running: nRF AP + Mesh and
HC33 Mesh peer. HC33 is no longer the AP STA in this live configuration.

HC33 complete application digest and existing system/NVS/factory/device-data
references verified successfully. nRF settings/factory readback matched the
existing reference. No new device backup was created. Both continuous and
bounded peer builds passed locally. The AP-only default was rebuilt without
flashing it: its 1,024,520-byte filled binary is **byte-identical** to the
verified rollback (`b5cbc6d83749d0ee18a2a44e53ebf13f68ba13febc7b39bf66d03877108c4684`).
Matched live images, source/build context and phase results remain local under
`artifacts/ap-mesh-apsta-20261210/`; nothing is pushed by this work.

## Cross-node Mesh peering milestone

The source-built HC33 RF-only peer and nRF shared AP/Mesh backend now complete
real open-Mesh peering on US 914.5 MHz/1 MHz, Mesh ID `EZ-MESH-TEST`.
Both use the same editable Mesh core checkpoint `c216b88c`; native radio
ownership differs appropriately between the standalone HC33 and shared nRF AP.
HC33 application-only programming passed full digest verification.

During the bounded hardware test, nRF reported one discovered/allocated peer
and **one ESTABLISHED link**. Its native peer state updates for ASSOCIATED and
AUTHORIZED both returned zero. HC33 independently received the nRF Mesh
Beacons, exchanged MPM actions and reported one ESTABLISHED peer with firmware
peer programming status zero. This is cross-node RX/MPM/FSM evidence, not an
ADD_INTERFACE or TX-completion-only claim.

HC33 was reset again while nRF Mesh remained active. Its new runtime completed
peering again; both sides then continued reporting ESTABLISHED. The last nRF
active snapshot received 941 frames and completed 1004 queued management
transmissions, with zero reported TX failures or event drops. After rejoin,
HC33 reported zero protocol-operation failures, TX failures, restarts or queue
drops. Counts are periodic snapshots, not full-window traffic totals.

The nRF diagnostic window stopped after 120 seconds, successfully removed its
Mesh VIF and retained the AP. Settings/factory matched the existing reference.
Evidence, matched ELF/images and phase summaries remain local under
`artifacts/ap-mesh-apsta-20261210/mesh-pair-*` and `runtime-peer-*`.

HC33's Mesh firmware filter did not report foreign infrastructure AP Beacons
in this mode (AP counter zero); that does not contradict the independently
validated dual-monitor Beacon and AP/STA IP milestones above. This test proves
Mesh peering with AP locally active, while the separate STA/traffic test proves
AP data alongside active Mesh transmission. A third simultaneous STA client,
secure SAE/AMPE, Mesh payload forwarding and sustained throughput are outside
these measured gates. The diagnostic remains explicitly open/no-forwarding.

## AP/STA IP milestone: correct SAP selection

The shared debug entry now selects the **actual Morse AP device API** instead
of assuming `net_if_get_wifi_sap()` distinguishes roles. In this Zephyr 4.4
build `CONFIG_WIFI_NM=n`: that helper returns the first Wi-Fi interface (STA).
The radio AP request still succeeded through the shared PHY, which hid the
wrong netif selection. The initial bench consequently configured 10.88.0.1
on STA while received ARP requests entered the separate, unaddressed AP netif.

Read-only native-state inspection and temporary hardware breakpoints confirmed
a valid HC33 ARP request (10.88.0.2 asking for 10.88.0.1) reached the AP RX,
Ethernet and ARP layers. The actual AP IPv4 context was empty. Breakpoints
were removed and the CPU resumed after each bounded capture. This supersedes
the earlier guesses about missing carrier or a broken native RF data path.

The debug bench now assigns its transient IPv4 address to the driver-identified
AP, provisions IPv4 state for both native interfaces, and ensures that AP netif
is ready. The original AP-only default is not given these test addresses.
The HC33 `HC33_STA_PING` application supplies 10.88.0.2 without NVS writes.

Hardware results, with the same nRF boot and fixed channel:

| HC33 fresh-reset window | Association | ICMP replies | Received AP Beacons | DTIM period |
| --- | --- | ---: | ---: | ---: |
| Before Mesh START | PASS | 8/8 | 40 | 10 |
| After Mesh START | PASS | 8/8 | 40 | 10 |
| Second reset during active Mesh | PASS | 8/8 | 40 | 10 |

Native logs show actual ARP (0x0806) and IPv4 (0x0800) responses leaving the
AP TX path. Mesh management transmission remained active during the last
two windows; this is a basic concurrent IP gate, not a long-duration throughput
or forwarding claim. Settings/factory readback matched the existing reference.
Local evidence is `artifacts/ap-mesh-apsta-20261210/ip-real-ap-phases.json`
and its matched UART/RTT/image files. Both builds and portable policy/parser
checks passed. The next gate switches HC33 to the source-built Mesh peer;
this IP milestone does not claim MPM peering or secure Mesh forwarding.

## AP/STA reconnect milestone: explicit same-channel configuration

After creating a firmware Mesh VIF, the shared backend now reapplies the
validated AP channel through `mmdrv_set_channel`: US 914.5 MHz, primary and
operating bandwidth 1 MHz, index 0, on-channel. It never chooses another
channel or bypasses regulatory validation. The native AP cache was configured
before the new VIF; validating that cache alone had not reliably preserved
reception. Reapplying it restored the two tested associations; the firmware
internal cause remains an inference. The Linux driver likewise has an explicit
channel configuration path (`mac.c:morse_mac_set_channel` in the pinned 2.0
checkout). This source
comparison motivated a controlled test; the API acknowledgement alone is not
the success criterion.

With the RX ownership fix and same-channel reapplication together, two HC33
fresh resets **after Mesh runtime START and during its 120-second active
window** each scanned, authenticated and associated successfully. Each reset
received 40 associated S1G Beacons with DTIM period 10 and valid count cycling.
Four actual Probe Requests (43 bytes, received frequency 9145 x 100 kHz) were
reported on Mesh VIF 0, classified as infrastructure probes and redirected to
AP VIF 1. Mesh management TX continued alongside the two associations, without
reported TX failures, queue drops or radio restarts. The prior unexpected-VIF
warning did not recur in the active runtime window of this test.

Matched local builds and raw evidence are under
`artifacts/ap-mesh-apsta-20261210/runtime-channel-reapply/` and its sibling
UART/RTT logs. This milestone verifies repeat L2 association and received
DTIM10 while Mesh transmits, **not DHCP/IP traffic, Mesh peering, forwarding,
security or long-duration stability**. A bounded IP gate comes next, followed
by switching HC33 from STA to a real Mesh peer. The default AP-only entry point
and the verified rollback image remain available. No push or new backup.

## AP RX ownership milestone (partial coexistence fix)

Native firmware delivers infrastructure Probe Requests on Mesh VIF 0 after
that VIF replaces the idle STA slot. Native UMAC only reassigns Probe Requests
when their VIF is invalid, so these requests previously reached the raw Mesh
owner and were consumed. The isolated control/runtime profiles now classify
bounded PV0 headers and SSID IEs before Mesh dispatch. Infrastructure probes
and frames addressed to the AP retain native AP processing. Mesh-ID probes,
foreign BSS traffic and malformed requests are excluded. The AP-only default
has no added hook. ASan/UBSan policy tests cover these boundaries.

Local control and full-runtime builds passed. With Mesh VIF 0 allocated, HC33
freshly scanned/associated and received 40 Beacons with DTIM period 10.
Firmware metadata showed two Probe Requests on VIF 0 redirected to AP VIF 1;
authentication and association requests subsequently arrived on AP VIF 1.
A first fresh association during actual Mesh management transmission also
passed, with another 40 period-10 Beacons. This establishes the RX ownership
bug and its first-association fix, **not complete stable coexistence**.

A second HC33 reset during the same active-Mesh window failed AP discovery.
The original observer only tests association/Beacon receipt; DHCP/IP traffic
is not established by this result. Native datapath warnings with unexpected
VIF IDs also remain to be diagnosed. Repeat discovery and a data-path gate
must pass before promoting this to a complete AP/STA coexistence milestone.
Raw UART/RTT evidence and matched build images remain local under
`artifacts/ap-mesh-apsta-20261210/`. Existing rollback images are reused;
no additional device backup was made.

## Baseline and entry points

The successful AP-only/DTIM10 baseline is committed at `eb21a9a` and retained
by local branch `codex/ap-only-verified-eb21a9a`. The existing default remains
`ap-only-dtim10-us915`. Verified rollback artifacts and private device backups
remain local and ignored. No push or cloud build is part of this experiment.

Explicit debug build (local build authorized):

```sh
pio run -d firmware/experiments/ap_mesh_us915 -e ap-mesh-debug-dtim10-us915
python3 tests/test_shared_mesh.py
```

This isolated configuration waits 15 seconds with AP-only, then initializes
and starts the actual `edgez_umac_mesh_runtime` using a shared native-driver
backend. It is not the old allocation-only probe. The diagnostic runtime runs
for at most 120 seconds, or ends early on a radio-restart event, then attempts
to remove only its Mesh VIF and retain AP. There is no UDP workload.

## Shared-driver boundary

The native AP owns radio initialization/teardown, country, power/regulatory
setup and hardware beaconing. The backend reuses the active US/914.5 MHz/1 MHz
channel, releases only the unused native STA placeholder, and adds a distinct
Mesh VIF. Country/channel/AP readiness are checked. Mesh BSS timing must match
AP's 100-TU/DTIM10 settings because this SDK stores beacon interval globally.

Mesh uses copied templates and ordinary management TX on its own VIF. A
best-effort software tick requests a beacon roughly every 103 ms. It never
calls the singleton native hardware-beacon start/stop for the Mesh VIF.
Native AP RX/TX packet ownership remains unchanged. Mesh packets are copied
into a bounded four-event slab/FIFO before dispatch into the real runtime;
TX tokens are tracked separately and completed packets released exactly once.
Commands execute through the native UMAC queue. No second RF-only driver is
initialized or bound, and SDK/source-Mesh repositories are not modified.

Generated SDK copies hook Mesh RX/TX completions and radio restart reporting.
On an AP-active radio restart, the debug path reports it rather than running
the native unsupported recovery/assert sequence; the bench must check AP and
restore the known AP image if required. A startup/driver error is not hidden.

Allocation-only comparison, with the same AP timing:

```sh
pio run -d firmware/experiments/ap_mesh_us915 -e ap-mesh-alloc-control-dtim10-us915
```

This uses the historical placeholder-release/Mesh-VIF probe, encodes a template
without transmitting it, and does not initialize/start the Mesh runtime.

## Diagnostic capability and remaining boundaries

This profile is **open, isolated diagnostic Mesh** (`EZ-MESH-TEST`), not the
production secure Mesh implementation. The backend normalizes the outgoing
Mesh Configuration IE to open authentication and clears forwarding capability.
It does not load credentials, implement key operations or forward data. The
peering state machine, neighbor parsing, retries and peer-state programming are
real; whether they complete requires a compatible peer. HC33 remains the same
native AP STA observer and is not a Mesh peer.

Software management-beacon scheduling does not implement independent per-VIF
hardware beacon timing/TSF or establish S1G interoperability. Protected-data
normalization, SAE/AMPE/key handling, vendor-specific peering-frame translation
and forwarding remain unsupported/unverified here. Do not equate a queued
frame or a successful runtime start with a completed or interoperable Mesh link.

Logs distinguish:

- prepare/radio reuse, interface type/VIF/resource/firmware status;
- channel validation, BSS setup, template and scheduler activation;
- management-frame queue return versus actual TX completion/flags/attempts;
- RX, dropped events, candidate neighbors, allocated peers and **established**
  peering count, transitions and operation failures;
- data arrivals (forwarding unsupported), radio restart, AP beacon enabled
  state and AP queued-beacon count.

Debug summaries are every 10 seconds. Only the first three successful queue/
completion records are explicitly logged by the adapter; errors are retained.
The existing source-core DEBUG sink may also report management status/events.
No payload/key dump is added. Logging and the extra runtime increase power/RAM;
this is not a low-power profile or a power measurement.

Before debug deployment, require fresh HC33 AP association/40 received Beacons
with period 10 and valid count cycling. During debug, separately verify AP air
continuity with the unchanged HC33 image. If no compatible Mesh peer exists,
report neighbor/peering as unproven, not a radio or protocol pass. On AP
regression, preserve logs and restore the verified AP-only image without mass
erase/recover; factory/settings must remain unchanged.

## Hardware observations (2026-12-10)

J-Link 607000398 / nRF54L15 and the unchanged HC33 ESP32-S3 observer were used.
Before shared-runtime deployment, HC33 associated and received 40 Beacons with
DTIM period 10 and valid modulo-10 counts. Both local build profiles passed;
the preserved AP rollback image is byte-identical to the verified pre-UDP baseline
(1,024,520-byte FF-filled span, SHA256
`b5cbc6d83749d0ee18a2a44e53ebf13f68ba13febc7b39bf66d03877108c4684`).

The debug image successfully initialized/started the real runtime, added Mesh
VIF 0 beside AP VIF 1, validated the inherited channel, configured BSS timing,
and submitted 93-byte management Beacons. The first three completion callbacks
reported flags 0 / one attempt. A later live counter snapshot recorded 1,123
queued frames, 1,122 completions, zero TX failures, one RX callback, zero radio
restart callbacks and zero event drops. Summaries during the captured interval
reported no neighbors or established peers. No compatible Mesh peer was present;
these TX completions do not establish Mesh interoperability or air reception.

**AP coexistence failed:** HC33's fresh scan during the active runtime did not
find the test AP and could not associate or receive its Beacons. Native UMAC
also logged unknown-VIF warnings; their cause remains unverified. Long summary
lines were truncated by RTT, so the diagnostics are now split into short Mesh,
TX and AP lines. After preserving the evidence, the known AP-only image was
restored and HC33 again associated/received 40 DTIM10 Beacons with valid counts.

The matched allocation-only control also reproduced loss of AP usability:
DTIM 10 / 100 TU were confirmed before allocation; the boot STA placeholder
was released and firmware accepted Mesh VIF 0 (return/status 0), while AP VIF
1 remained locally enabled and its queued-beacon counter rose from 21 to 216.
HC33 initially scanned the AP during the startup window, then failed to
complete association and received zero tracked Beacons after allocation.
Native UMAC explicitly warned that VIF 0 had no interface context. No runtime,
Mesh BSS setup or Mesh management-frame transmission was involved in this
control. Thus the interface transition alone reproduces an AP regression;
software beacon scheduling is not required to trigger it. This does not yet
separate placeholder removal from Mesh-interface creation, or prove a specific
closed-firmware defect.

Next integration work is native per-VIF lifecycle/event mapping and AP air
continuity across that transition, before peering or forwarding tests. The
native UMAC has STA/AP contexts; accepting an extra driver Mesh VIF does not
register an equivalent host context. Its singleton hardware-beacon ownership
also remains a limitation. A compatible second Mesh node is still required
for actual neighbor/peering and data-path interoperability testing.

Final device state is the restored AP-only baseline, not the failed debug
profile. Full application readback matched the SHA256 above; the 40-KiB
settings/factory region at `0x15c000` matched its private pre-test backup.
Fresh HC33 association and 40 received Beacons again passed DTIM period 10
and modulo-10 count checks. HC33 firmware was not changed during these tests.
No push, mass erase, UDP workload or claim of established Mesh peering is part
of this result.

The host ASan/UBSan ownership and beacon-policy checks pass. The debug image's
static RAM use is 249,708 / 262,144 bytes (95.26%); this is a constrained bench
configuration, not a production memory budget. Raw evidence, flash logs and
backups remain ignored/local under `artifacts/ap-mesh-shared-debug-20261210/`.

## Interface-lifecycle follow-up

The follow-up uses independent local evidence under
`artifacts/ap-mesh-lifecycle-20261210/`. Fresh AP-only rollback checks again
passed association and 40 received DTIM10 Beacons before the experiments.
The `ap-mesh-lifecycle-dtim10-us915` profile separates operations into 25-second
windows without starting Mesh runtime or transmitting its frames:

| State after operation | HC33 association | Received DTIM10 Beacons |
| --- | --- | --- |
| AP-only startup | pass | 40, valid counts |
| Remove only idle STA placeholder | pass | 40, valid counts |
| Add Mesh driver VIF 0 | fail; AP absent from scan | 0 |
| Reapply original channel directly (bypass host cache) | fail | 0 |
| Reapply original AP BSS and restart its beacon scheduler | fail | 0 |

All driver commands above returned success. The settings/factory region was
unchanged. Repeating the sequence with the original radio MAC instead of the
previous invented low-byte address gave the same AP failure; MAC selection
alone is therefore not the solution. Unknown-VIF warnings also occurred in
the pre-Mesh window after a client reboot, so those warnings alone cannot
establish the cause of the AP air regression.

The bridge now gives Mesh RX an independent owner ahead of native STA/AP
dispatch. Allocation-only packets are counted/released; with a runtime
attached, its existing copied-event path runs first. Native AP packets retain
their ownership. Invalid RX VIF 255 cannot become a Mesh owner. Context is
published atomically after successful creation and cleared only after a
successful driver removal. Runtime configuration, radio information, frame
source and interface creation all use the same original radio MAC; allocation
checks the requested identity rather than ignoring it.

Additional startup-order controls:

```sh
pio run -d firmware/experiments/ap_mesh_us915 -e ap-mesh-preallocated-control-dtim10-us915
pio run -d firmware/experiments/ap_mesh_us915 -e ap-mesh-preallocated-debug-dtim10-us915
```

They replace only the idle driver STA placeholder **before** enabling AP.
During that UMAC-serialized transition the boot host role retains native radio
lifetime; after AP takes ownership, only the temporary host alias is cleared.
No live Mesh VIF is removed during this handoff. Startup failures are returned;
a failed pre-AP creation attempts to reinstall the native STA placeholder and
logs its separate result. The control profile never starts Mesh runtime or
transmits its management frames. The debug profile attaches runtime to the
already-owned Mesh VIF. The default AP-only build is unchanged.

## OpenWrt Morse driver comparison

The local OpenWrt tree is `570a8160563d10fd3db0b804bd718bc02d456861`.
Its `patches/common/0001-morse-2.1-core.patch` pins driver
`4ce0a0272f8ac8e2fa58eea8ff08116e493399de` and firmware
`ce39cefb5fd01ad689a0c0b043557d9c2a3167d8`; the driver checkout is available
under `jetson/build/driver-inspect/`. It was inspected without modification.

The running nRF radio reports `rel_mm8108_2_0_0_2026_Apr_21`, while that OpenWrt
stack targets 2.1. The command ABI differs (IoT 57.3 versus Linux 2.1 57.13).
For wire definitions we additionally fetched the official **mm8108-2.0.0** tag,
commit `a76cb32c572cf03676b4e79a3a668f30424c1b3e`, whose header is also 57.3.
The reference files and hashes remain local under the follow-up artifacts.

Concrete source findings:

- [2.1 `mac.c`, `morse_mac_config_wiphy`](https://github.com/MorseMicro/morse_driver/blob/4ce0a0272f8ac8e2fa58eea8ff08116e493399de/mac.c#L7181)
  describes one shared channel and up to two VIFs, with AP and Mesh allowed
  when the Linux Mesh build/interface mode is enabled. This is a host-driver
  combination advertisement, not proof the loaded IoT binary supports it.
- [2.1 `mac.c`, VIF initialization](https://github.com/MorseMicro/morse_driver/blob/4ce0a0272f8ac8e2fa58eea8ff08116e493399de/mac.c#L3310)
  registers the returned VIF ID, queries capabilities **per VIF**, and allocates
  independent beacon/mesh state. The SDK's global AP beacon scheduler does
  not supply equivalent per-VIF state just by accepting `ADD_INTERFACE`.
- [2.0 `mesh.c`](https://github.com/MorseMicro/morse_driver/blob/a76cb32c572cf03676b4e79a3a668f30424c1b3e/mesh.c#L137)
  and [2.0 `command.c`](https://github.com/MorseMicro/morse_driver/blob/a76cb32c572cf03676b4e79a3a668f30424c1b3e/command.c#L2527)
  send firmware `MESH_CONFIG` (`0x0039`), distinct from ordinary `BSS_CONFIG`
  (`0x0006`). START/STOP, beacon enable and MBCA timing are explicit. The IoT
  SDK header/adapter omits this command entirely.
- [2.0 command layout](https://github.com/MorseMicro/morse_driver/blob/a76cb32c572cf03676b4e79a3a668f30424c1b3e/morse_commands.h#L1572)
  is a 12-byte header plus 8-byte payload. The isolated adapter asserts the
  matching ABI and size at compile time. It requests beaconless Mesh START
  with MBCA disabled, preserving native AP hardware-beacon ownership and the
  existing software management-TX experiment. Removal sends Mesh STOP first.

The `ap-mesh-openwrt-control-dtim10-us915` profile checks per-VIF capabilities,
configures matched 100-TU/DTIM10 BSS timing and sends that explicit Mesh START,
without starting the host Mesh runtime or transmitting its test frames.
`ap-mesh-openwrt-debug-dtim10-us915` adds the runtime to the same sequence.
Firmware return values are recorded separately from transport/API status;
unsupported commands are failures, followed by an explicit VIF cleanup attempt.
No unsupported-command fallback is counted as a Mesh startup success. This
experiment does not substitute Linux 2.1 firmware into the IoT SDK image.

Follow-up hardware outcomes:

- Pre-AP allocation and host handoff both returned zero, followed by AP enable
  success, but HC33 still found no AP. Changing creation order did not fix it.
- Matched-ABI per-VIF capabilities and Mesh BSS setup passed. `MESH_CONFIG`
  START returned raw firmware status **0**, yet HC33 found no AP/Beacons.
- Explicit AP firmware Beacon timer enable (`BSS_BEACON_CONFIG`, `0x003d`)
  also returned zero and did not restore AP reception. This differs from
  restarting only the host watchdog/IRQ in the earlier lifecycle test.
- The final control also disabled Mesh chip PS, set per-VIF Mesh/AP BSSIDs
  (`BSSID_SET`, `0x0052`), explicitly disabled the Mesh timer and enabled the
  AP timer. All commands returned zero; Mesh VIF 0 and AP VIF 1 remained
  distinct. HC33 again had no scan result, association or received Beacon.

For the last control, a generated native `skbq.c` copy observes Beacon-channel
completions **before their original release path**, without changing packet
ownership, TX descriptors or completion flags. AP queued and firmware-completed
counts both progressed from 21 to 119 to 216. Reported VIF was 1 and raw flags
were consistently `0x80000010`, including in the pre-Mesh snapshot; the known
NO_ACK/PS_FILTERED/PAGE_INVALID/DUTY_CYCLE failure bits were clear. These are
firmware reports, **not independent proof of correct air transmission**.
Periodic summaries retain the raw flags; no payload or credential dump is added.

The OpenWrt comparison has therefore identified and implemented missing host
initialization/teardown operations, but **has not fixed AP+Mesh coexistence**.
The remaining fault is at the native driver/firmware Beacon-to-air boundary,
not proven to be a particular firmware defect. Further isolation needs raw
S1G capture of the alleged AP transmissions or target-firmware diagnostics;
HC33's existing scan/association observer cannot show malformed or differently
addressed frames it does not report. Its firmware remains unchanged. A second
compatible Mesh node is additionally needed later for real peering; it does
not resolve this AP-only air-validation blocker.

Allocation/configuration controls failed the air gate, so the latest full
runtime combinations are compiled for review/reproduction, not promoted to a
hardware coexistence pass. The earlier runtime TX measurements above belong
to the historical debug image, not these un-deployed combinations. No driver
command acknowledgement, firmware completion counter or unavailable peer is
used to override the failed HC33 result. Raw evidence and all intermediate
images remain local; failed tests are followed by AP-only rollback.

Final rollback readback again matched the verified AP image SHA256 above and
the private settings/factory backup. HC33 associated and received 40 fresh
DTIM10 Beacons with valid counts. The default AP build was also rebuilt:
it is byte-identical to the 1,024,520-byte pre-UDP baseline. An explicit source
guard prevents PlatformIO's automatic source discovery from registering the
unused Mesh log module in AP-only images. Full OpenWrt/debug and control builds
passed locally; the RX ownership/beacon-policy ASan/UBSan checks passed.
