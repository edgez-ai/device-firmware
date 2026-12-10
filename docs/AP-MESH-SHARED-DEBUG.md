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
