# nRF54 shared-radio Mesh debug experiment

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
