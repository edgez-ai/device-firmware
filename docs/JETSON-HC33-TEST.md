# Jetson1 / HC33 gateway validation — 2026-12-11

## Current working baseline: AP + Mesh enabled, recovery probes disabled

Per user request, restored normal AP+Mesh operation and tested it separately
from reboot recovery. Current Jetson environment is
`HALOW_MESH_ENABLED=1`, `HALOW_MESH_OPEN_PROBE=0`; open Mesh ID
`EZ-MESH-TEST`, US 914.5 MHz / 1 MHz. Existing b546336 image, AP credentials,
installed host drivers and MCU applications are unchanged. Gateway start:
`2026-12-11T13:15:41.963598559Z`. No agent-initiated MCU reset, radio rail
cycle, firmware flash or reboot-recovery test was performed in this phase.

nRF established first. HC33's USB port was initially absent, then reappeared;
Jetson observed a fresh HC33 session and passive UART confirmed HC33's own
two-neighbor state. All three nodes subsequently reported the expected Mesh
peers. Jetson AP remained ENABLED / DTIM10 in all recorded gateway samples.
Its Mesh DTIM remains 1, as required by the pinned Morse supplicant.

| Observation | Result |
| --- | --- |
| Jetson initial 178-second capture | 59 AP ENABLED / DTIM10 samples; nRF ESTAB throughout; HC33 joined during this window |
| Jetson later 147-second three-node capture | Both peers ESTAB in all 49 samples; one unchanged container start |
| Jetson RX packets during later capture | nRF 5692 -> 8190; HC33 2514 -> 4936; TX failed remained zero for both |
| HC33 passive summaries, 200-second span | Two established neighbors and unchanged transition count 10; operation failures / TX failures / radio restarts / queue drops all zero |
| HC33 received Jetson Mesh Beacons | 489 -> 2442 |
| HC33 received nRF AP/TIM10 Beacons | 487 -> 2311; matching AP and TIM10 counts in every summary |
| nRF follow-up RTT capture | Two allocated/established neighbors; AP enabled; failed TX / drops / radio restarts zero; no firmware assert observed |
| nRF settings/factory | Existing 40-KiB reference matched in RAM before and after the observation |

Later direct Jetson station readback still showed both ESTAB, with connected
times nRF 511 s / HC33 344 s, received packets 8970 / 5668 and zero failed TX.
This accepts the bounded normal peering/Beacon-flow baseline; it does not
establish payload forwarding, SAE interoperability, long-duration stability or
reboot recovery. With session probes intentionally disabled, `peer_health`
reports unverified and `session_checks=false`; that is not a missing-peer error.
This run does not isolate the cause of the earlier recovery failures.

Leave the working AP+Mesh baseline enabled. Do not automatically switch back
to AP-only or turn on recovery probes when checking this baseline. Reboot
recovery remains a separate unresolved experiment. Local evidence:
`jetson-baseline-reenabled.jsonl`, `jetson-baseline-three-node.jsonl`,
`hc33-baseline-mesh-reenabled.log`, `nrf-baseline-reenabled-120s.log`,
`nrf-baseline-three-node-followup.log`. Raw logs/build artifacts/device-data
backups are not committed; no new device-data backup was created.

## SWD reseat follow-up: access still intermittent

After the user reseated the debug cable, explicit J-Link 9.30a briefly read
probe 607000398 / VTarget 3303 mV / CPUID 0x411fd210 with CPU not halted.
The following RTT capture retrieved buffered messages, but the settings-region
read failed again. Those mixed buffered records are not accepted as a fresh
radio-fault trace or current firmware identity proof. Subsequent low-clock and
4-MHz attach checks failed; no competing debugger process was found.
The user was asked to restart only the J-Link USB connection, keeping both
target boards powered, before another bounded read/identity check.

The recovery helper now accepts optional `--jlink-dll` so diagnostics can select
the library corresponding to the installed Commander rather than silently
choosing an older installed library. Local help/syntax checks passed; a missing
explicit library is rejected before any hardware connection. The option does
not change default behavior or permit erase/unsecure/recover. No board flash,
settings write or additional radio reset was performed after the cable reseat.
Jetson remains in the previously recorded healthy AP-only fallback.

## After user-reported nRF and HC33 reboots: initial peering, then stale

User confirmed rebooting both boards. HC33's fresh uptime (~71 s at the first
captured summary), one established neighbor, and advancing received nRF AP/TIM10
and Mesh counters established a working initial endpoint baseline. No firmware
was programmed. Jetson's existing b546336 image was reconfigured from AP-only
to open AP+Mesh with session probes, retaining AP credentials and installed
radio drivers. Container start: `2026-12-11T12:41:19.894149612Z`.

Both named Jetson peers initially returned matching session confirmations.
Direct MIB ages were 6 s with no pending probe; the actual REST response now
reported both peers as `peering-confirmed` with age 4 s and
`payload_verified=false`. This positively validates b546336's pinned CLI EOF
handling on the live bench. HC33 also reported two established neighbors,
zero operation failures, zero failed TX, no radio restart and no queue drop in
its initial summaries. Received Jetson Mesh Beacon counts advanced to 701.

The longer run failed. Confirmation ages later stopped refreshing for both
Jetson peers while kernel rows remained ESTAB. The 240-second gateway capture
contains 79 samples, all with AP ENABLED / DTIM10 and the same container start.
Each peer had 46 `peering-confirmed` samples followed by 33 `stale` samples;
the first stale sample was at observation elapsed 141.11 s (age 95 s), and the
last at 239.29 s (age 190 s). Those labels use the documented 90-second age
window and do not imply continuously successful probes throughout that window.
HC33's nRF AP/TIM10 counters reached 1541 and then stopped; its Jetson Beacon
counter also ceased advancing normally. Thus startup peering is reproduced,
but stable three-node operation and the three-isolated-nRF-reset gate are not
accepted. No new nRF firmware assert is claimed without readable RTT logs.

nRF SWD access is now an independent blocker: probe 607000398 reports target
voltage around 3.27-3.30 V, but CPU/flash reads fail. The Python tooling had
auto-selected J-Link 8.96; explicitly retrying installed 9.30a also failed.
Lower-clock attach, one reset-line attach (reset released afterward), and a
read-only CoreSight DP register-ID check failed. No erase, recover, unsecure
or flash operation was attempted. The retained image's actual zephyr.config
has APPROTECT/secure APPROTECT disabled and RTT no-block/drop modes enabled;
there is no evidence justifying a destructive unlock or a claim that blocking
RTT caused this failure. Fresh settings/factory readback could not be completed.
The user was asked to check/reseat the SWD cable while keeping the board powered.

While awaiting that physical check, Jetson was returned to healthy AP-only /
DTIM10 with Mesh and probes disabled at
`2026-12-11T12:50:38.322323717Z`. Image remains b546336 /
`sha256:46db9eba160ea62d459c419866f86888114f52e8cdc5e0dbd6fcf91d85a54578`.
Jetson firmware health query succeeded, operating channel read back
914.5 MHz / 1 MHz, and configured duty cycle was 100%; these local checks do
not establish receiver-side AP delivery or working Mesh payload traffic.
Raw captures remain local as `hc33-cold-user-reboot-observer.log`,
`nrf-cold-user-reboot-initial.log`, and `jetson-cold-user-reboot-observe.jsonl`.
No device-data backup, application build or firmware flash was performed.

## Jetson targeted recovery implementation: acceptance still blocked

Implemented in openwrt-firmware `51ba3f5`, `bd481ec`, `dc2432b`, and
`b546336` on `codex/jetson-ap-mesh`. Morse hostap is pinned to
`e7309b438eaec4b82f2db29e8ef7beaca3ca52c6`; the reproducible patch lives in
`jetson/patches/hostap/001-open-mesh-peer-recovery.patch`. It is opt-in through
`HALOW_MESH_OPEN_PROBE=1`, restricted to open Mesh, and rejected for SAE by
configuration. AP credentials and existing installed radio drivers are retained.
No MCU application was changed or flashed during these tests.

Every 30 seconds, an established peer receives a duplicate MPM Open. A matching
Confirm refreshes session confirmation age. A validated matching-MBSS protocol-0
Open with a changed nonzero peer link ID during an outstanding probe rebuilds
only that old peer through the ordinary FSM. Silence remains unverified/stale;
it never triggers container/radio restarts. A gateway restart can expose the
reverse mismatch: an open peer returns a Confirm naming the gateway's former
link ID. The opt-in patch closes precisely that obsolete nonzero ID pair and
holds only that peer for 30 seconds before normal discovery retries, without
accepting the mismatched Confirm. Explicit peer removal also gets its missing
HOLDING expiry timer. SAE/AMPE recovery and payload verification are not added.

Actions [48774126195](https://github.com/edgez-ai/openwrt-firmware/actions/runs/48774126195)
and [48775743151](https://github.com/edgez-ai/openwrt-firmware/actions/runs/48775743151)
passed native builds, unit/configuration checks and image smoke checks. The first
attempt (48773347249) failed on a missing `config.h` include and was corrected.
Images were checksum-verified before loading. Installation used existing-driver
mode; installed morse/dot11ah/mac80211 file hashes were unchanged. No module
reload, MCU application/settings/factory flash write, erase/recover or
device-data backup was performed. nRF settings/factory matched the existing reference in RAM.

With the bd481ec gateway, isolated normal nRF MCU reset round 1 freshly
authorized both named peers; the first two-link periodic summary was at 14.60 s,
followed by 40 s stable with no radio restart, queue drop or failed TX. Round 2
also authorized both and showed two links at 14.57 s, but the MM8108 firmware
asserted `ab99326e11:384 (hart:2)` at 27.23 s. The gate failed and round 3 was
not run. The old 90-second no-rejoin failure improved, but stability did not pass.
The gateway container remained at `2026-12-11T11:40:05.915125239Z` throughout;
137 samples showed AP ENABLED / DTIM10. Hostapd PID 775544, supplicant PID
775563 and REST/DHCP PIDs remained unchanged. This is AP service/configuration
evidence; it does not establish receiver-side Jetson AP Beacon delivery.

The dc2432b image was separately deployed at
`2026-12-11T11:51:16.579280977Z`. Its stale-Confirm warning appeared for HC33;
HC33 removed/recreated that peer and a new Jetson ESTAB session was observed
without an HC33 reset. Subsequent probes were not answered reliably, however,
and direct MIB confirmation age exceeded 90 s. HC33's Jetson Beacon counters
also stopped advancing normally. This is an observed initial recovery, not a
stable HC33 link pass. The original automated status samples incorrectly lost
valid MIB data: pinned `wpa_cli all_sta` returns 255 after normal end of iteration.
Commit b546336 preserves that specific command's valid output, filters only
confirmation fields and adds a regression test. Other commands still require
zero exit status. Published `peer_health` distinguishes unverified/stale from
recent peering confirmation and always reports `payload_verified=false`.
The existing UI raw station display is unchanged.

Repeated GPIO rail cycles did not consistently recover nRF: one capture
asserted before Mesh interface creation, another asserted at 5.095 s even with
the entire Jetson gateway stopped. Therefore this failure cannot be declared
fixed by the gateway MPM patch. GPIO enable-latch readback was verified, but
actual rail voltage was not measured; a full physical board power cycle was
requested before further acceptance tests. No third reset or full data-path
pass is claimed. HC33 was not reset or flashed in this phase.

While awaiting that physical operation, Jetson was restored to healthy AP-only
operation (DTIM10) with `HALOW_MESH_ENABLED=0` and
`HALOW_MESH_OPEN_PROBE=0`; its start time is
`2026-12-11T11:59:13.035707512Z`. The loaded dc2432b image at that point was
`sha256:1274001d2a335520d86e3a2cdefe241c6fbebbcbb43c2aec85c860ac259b98be`.
The corrected b546336 image subsequently passed
[Actions 48778500441](https://github.com/edgez-ai/openwrt-firmware/actions/runs/48778500441),
including all 57 unit tests and the image/configuration smoke checks. Its
checksum-verified image was deployed at `2026-12-11T12:08:54.691534294Z` as
`sha256:46db9eba160ea62d459c419866f86888114f52e8cdc5e0dbd6fcf91d85a54578`.
Final REST readback: AP ENABLED, DTIM10, Mesh disabled, session checks disabled,
empty peer-health list; container healthy and WASM endpoint HTTP 404. Installed
driver files again matched their pre-upgrade hashes. No native radio reload was
requested. Positive live-Mesh API classification still awaits a working bench;
the pinned CLI normal-EOF behavior is covered by the new regression test.
nRF is not currently a working Mesh peer. Physical power-cycle confirmation
and final three-reset / stable three-node / payload tests remain outstanding.
Raw UART/RTT and gateway observations remain local under
artifacts/jetson-mesh-20261211; none are committed.

## nRF54 MCU restart test: Jetson auto-rejoin not passed

Tested the retained nRF image 146aa76 with one normal J-Link/SYSRESETREQ reset
on probe 607000398 / Cortex-M33 CPUID 0x411fd210. Jetson and HC33 were not reset.
After a fresh AP enable and Mesh runtime_start=0, a 90-second capture showed
only one established neighbor (HC33); Jetson's old ESTAB row was not evidence
of a new nRF session. AP timing read back 100 TU / DTIM10. No firmware assert
occurred in this baseline reset test, and settings/factory matched the existing
reference in memory. HC33's subsequently attached passive UART receiver kept
its runtime/connection age; no DTR/RTS reset command was used.

Source inspection found that the shared receiver observed foreign legacy
Beacons but did not observe foreign S1G Beacons. A bounded repair experiment
(ee1c571, Actions 48769967530) added S1G/short-Beacon ownership checks, a 12-frame
slab and a Mesh-VIF-scoped SCAN_CONFIG. Four Mesh tests plus the shared ownership
ASan/UBSan check and firmware build passed. Hardware did not: SCAN_CONFIG
returned success around 3.5 s, then `ab99326e11:384 (hart:2)` asserted around
6.2 s, and HC33's nRF AP/Beacon counters stopped. This is not a validated repair;
the exact closed-firmware assertion cause is still unproven. Linux driver API
acceptance cannot establish compatibility with the embedded MM8108 firmware.

The complete experiment was reverted by 0d46801; active nRF source/build entry
is restored to its pre-test state. The known 146aa76 application was normally
reprogrammed and verified without erase/recover or settings writes. A brief
initial recovery did not persist: HC33 AP counters stopped and native logs
reported Failed to generate beacon. CPU was running, not halted by debugging.
The already-verified HaLow-only GPIO rail cycle (P2.00 low 5.2 seconds with
signals isolated) then restored AP transmission and the HC33 neighbor, with
no firmware assert in that 50-second recovery capture. Settings/factory still
matched the existing reference. HC33 AP/TIM10 counts advanced from 8782 to
8879 in consecutive periodic snapshots. nRF still lacked its Jetson neighbor,
so the known gateway-container restart procedure was used afterward to clear
the old Jetson session and restore the working three-node bench. Neither
container restart nor HaLow rail cycle is counted as automatic recovery.
During the original isolated MCU test and the diagnostic image test, Jetson's
container remained at `2026-12-11T10:24:39.301079148Z`; the later recovery
restart is explicitly a separate step. HC33 firmware was not reset or flashed.

After that explicitly separate manual recovery, both Jetson station entries
were ESTAB; nRF reported neighbors=2 / allocated=2 / established=2 with AP
still enabled and no radio restart. HC33's received AP/TIM10 periodic counts
advanced 10050 -> 10147 -> 10245, and it also reported two established peers.
Settings/factory still matched. The recovery container start timestamp is
`2026-12-11T11:18:56.763165639Z`; it must not be confused with the unchanged
container timestamp during the original isolated reset test.

The known firmware remains deployed; automatic nRF-to-Jetson recovery after
an isolated MCU reset still needs work. Raw captures remain local in
artifacts/jetson-mesh-20261211; no device backup was created.

## Jetson follow-up assessment

The deployed gateway's `jetson/docker/mesh_runtime.py:mesh_joined` checks local
interface type and supplicant COMPLETED; its comment already distinguishes
local join from remote peering. `gateway_status.py:snapshot` publishes raw peer
state. These are service/startup checks, not bidirectional link verification.
Keep service health separate from per-peer availability: a lone Mesh node may
legitimately have no neighbors, and idle traffic is not a failure condition.

Priorities from the reset tests are: expose a separate verified/stale peer
health state; implement and validate a bounded, single-peer MPM reset/rejoin
path with cooldown/backoff; and isolate Mesh userspace restart from AP/REST
where the shared radio permits. Do not blindly schedule peer-remove/add:
peer-add was rejected on the current auto-peer network and peer-remove alone
left HOLDING. Whole-container restart is a recovery fallback, not the intended
normal peer-recovery mechanism. Beacon/RX counters alone cannot prove that a
rebooted node still owns its old session. Reliable automatic detection needs
bidirectional probes/session evidence; the current bench lacks a validated
Mesh payload/IP/heartbeat path. Add asymmetric MCU-reset tests alongside that
path, and retain the independent AP/DTIM observer. No Jetson auto-recovery
implementation is claimed in this assessment; nRF S1G discovery remains a
separate unresolved device-side issue.

## HC33 reboot recovery: receive-filter fix

This supersedes the HC33 asymmetric-reboot limitation in the earlier milestone
below. It does not claim to fix general supplicant RECONFIGURE behavior.

HC33's previous RF-only application received nRF legacy Mesh Beacons but no
S1G Beacons from Jetson. After HC33 lost its peer table, Jetson could retain an
old ESTAB entry and neither side initiated a fresh exchange. The HC33-only
`HC33_MESH_DISCOVERY_RX` setting now requests same-channel discovery delivery
with `mmdrv_cfg_scan(true)` after runtime startup. No scan job, hopping or probe
TX is started. The control is compiled inside the existing native RF boundary;
it is disabled before a normal stop. Native STA and production builds are not
changed. Actual S1G/Jetson counters now advance, including frames tagged VIF255.
Channel and Mesh-ID checks remain in the common runtime before discovery.

The initial receive-filter image recovered both links but had 21 startup queue
drops, so its strict hardware gate failed. The final image suppresses per-Beacon
RX/TX UART logging (keeps peering/state logs and periodic counters) and uses a
64-frame application queue. No timer-based gateway restart or stale-peer cleanup
workaround was added.

Final deployed HC33 application: device-firmware
`226f9baebac3acc4d43004518c3e4f9bb4ef50eb`, Mesh core
`dc2bda79f5acab2cfaeb0dfb948a69c0c4bfdd64`.
[GitHub Actions build 48767024980](https://github.com/edgez-ai/device-firmware/actions/runs/48767024980)
passed, including the existing credential-codec check. Manifest, artifact hashes
and application size (746928 bytes, inside the existing 0x10000/3-MiB slot) were
verified; app-only flash/hash verification succeeded. Existing boot/NVS and
factory references matched in memory after programming; no device backup was
created.

A single UART session independently reset only HC33 three times. Each round
required a fresh runtime start, new authorization of both named peers,
received Jetson Mesh Beacons, two established links, and at least 25 continuous
seconds with those conditions and no radio fault, restart or event-queue drop.
First-two-link times are periodic-summary observations, not subsecond handshake
latency measurements. Beacon counts are the last captured periodic snapshots.

| Reset round | First two links observed (s) | Established | Jetson Mesh Beacons | Radio restarts / queue drops |
| --- | ---: | ---: | ---: | --- |
| 1 | 11.31 | 2 | 293 | 0 / 0 |
| 2 | 11.27 | 2 | 293 | 0 / 0 |
| 3 | 11.25 | 2 | 294 | 0 / 0 |

Jetson's parallel station samples showed fresh HC33 connected-time counters and
OPN_RCVD to ESTAB, while its nRF link remained ESTAB. The container start time
was unchanged throughout: `2026-12-11T10:24:39.301079148Z`. Neither Jetson nor
nRF was restarted or reconfigured for this final test. Raw UART captures and
machine-readable gate results stay local under artifacts/jetson-mesh-20261211.
This verifies HC33 MCU resets in the open three-node bench; it is not a full
power-loss, secure-Mesh, data-forwarding or long-duration soak test.

## Three-node interop milestone: paired S1G fix

Both MCU application images come from device-firmware 146aa76c1164632db68ee78620b5aa0145fd16d5,
Mesh core dc2bda79f5acab2cfaeb0dfb948a69c0c4bfdd64:
[nRF Actions](https://github.com/edgez-ai/device-firmware/actions/runs/48761679850),
[HC33 Actions](https://github.com/edgez-ai/device-firmware/actions/runs/48761684605).
The four Mesh runtime/controller/MPM/operations tests passed with ASan/UBSan;
both firmware builds succeeded. Artifact identities, SHA256 and application
ranges were checked before normal application-only programming/hash verification.
No bootloader, partition table, settings or factory region was programmed.

Fresh two-sided evidence after the S1G capability fix:

| Link | Evidence |
| --- | --- |
| nRF54–Jetson | Jetson received Confirm and MESH-PEER-CONNECTED; station plink ESTAB; nRF authorized the matching peer |
| HC33–nRF54 | HC33 received Open/Confirm from 50:37:cd:f3:5b:b6 and authorized it; nRF authorized 02:00:45:a4:5a:2c |
| HC33–Jetson | HC33 received fresh Open/Confirm from 0e:bf:74:00:22:e1 and authorized it; Jetson station plink ESTAB |

HC33's post-gateway-restart capture reported candidates=2, allocated=2,
established=2, transitions=17, operation_failures=0. Jetson simultaneously
reported ESTAB for both MCU MACs. nRF separately reported two established
neighbors. The native HaLow status API also exposed the real station entries. A later
Jetson check still showed both fresh links ESTAB at 78 seconds. nRF's final
sample retained two established neighbors, TX queued/completed=4387/4387,
failed=0, queue_drop=0 and radio_restarts=0; AP remained enabled. HC33's last
captured sample had TX completed=997, failed/restarts/queue_drop=0.
The gateway retains the native viewer/no-WASM image and AP ENABLED/DTIM10.
HC33 now runs the continuous Mesh peer, not the native STA or raw observer.

**Recovery limitation:** a deliberate HC33 reset restored its nRF link but did
not automatically restore its Jetson link during the bounded observation.
Jetson retained an old ESTAB entry while HC33 had only one neighbor. Manual
peer-remove closed it; peer-add is unavailable for this auto-peer network.
Supplicant RECONFIGURE left mesh0 managed/disconnected; a network reselect
and MESH_GROUP_ADD did not restore it (scan blocked in Mesh). The normal gateway
container restart recreated both AP/Mesh interfaces and produced fresh,
successful handshakes with both MCUs. This briefly interrupted the gateway AP;
its final ENABLED/DTIM10 state was rechecked. Automatic asymmetric-reboot
recovery and supplicant reload are therefore not passed by this milestone.

Existing-reference comparisons in memory confirmed nRF 0x15c000–0x165fff,
HC33 0x000000–0x00ffff and HC33 0x7c0000–0x7fffff unchanged. No new device-data
backup was created. Captures/firmware remain local and ignored by Git.
This is an open-Mesh peering bench: no secure Mesh, payload forwarding, IP
route, batman-adv integration or long-duration stability pass is claimed.
The received DTIM10 samples below precede the final S1G peering patch; the final
AP configuration checks must not be presented as a fresh STA association/air test.

## Current follow-up (supersedes historical viewer and recovery state below)

LuCI has been removed. Jetson uses the native Wakaama HaLow tab on port 8088;
WASM is disabled in the deployed runtime. See wakaama-server
`docs/HALOW-STATUS.md` for the deployment. Historical LuCI URLs below describe
an earlier test, not the current service.

A user-confirmed full-board cold cycle restored nRF54 radio operation. With
Mesh core e46c354, the previously rejected unknown Open creates a candidate and
exchanges Open/Confirm. Jetson still cycles OPN_RCVD/HOLDING, so local MCU
`established=1` is insufficient to pass interoperability. The repeated-Open
Confirm path also demoted an authorized driver peer; Mesh commit 1a4a2c3 fixes
that, with an Actions-tested regression.

Device e1ef5b2, Mesh 1a4a2c3, uses a separate early-start diagnostic profile
(control window 0 seconds after the common AP startup wait). The AP-only
profile remains the default. Application-only programming and verification
passed; a subsequent GPIO rail-control restart gave runtime_start=0 and action
1/2 TX completions with flags=0 and one attempt. Settings/factory comparison
against the existing reference passed. No new device-data backup was created.
This does not prove that the earlier closed-firmware assert is permanently
fixed, nor that the GPIO enable latch measures physical rail voltage.

HC33 passive capture (device 55ba159, Actions 48760426727) independently saw
nRF Open and Confirm on US 914.5 MHz/1 MHz. At its last 41-second snapshot:
NRF Open/Confirm/Close=25/74/0; Jetson=74/23/49. AP S1G Beacons=392, all
392 with received TIM period 10; Mesh Beacons=763; CRC/parser/channel/queue
errors=0. Redacted management samples show nRF Confirm length 61 without
S1G Capabilities, versus Jetson Confirm length 86 with that IE. Raw logs remain
local under artifacts/jetson-mesh-20261211.

The exact deployed official driver is MorseMicro/morse_driver
4ce0a0272f8ac8e2fa58eea8ff08116e493399de (mm8108-2.1.0):
`mac.c:morse_mac_capabilities_validate`, lines 1602–1606, rejects Mesh Confirm
without S1G Capabilities before delivery to the supplicant. Open has no matching
mandatory-capability check, explaining Open-only user-space RX despite actual
Confirm transmission. This is a source-supported interop gap, distinct from
radio startup assertions. Mesh dc2bda7 adds the existing conservative S1G
full-node capability IE to open Open/Confirm; secure material is unchanged.
Paired nRF54/HC33 Actions builds pin that same source for the three-node test.
Their hardware results must be recorded separately; frame presence alone is
not a successful peer link, IP path or Batman forwarding result.

## Deployed gateway and viewer

Jetson1 (L4T 35.5.0 / 5.10.192-tegra, MM8108 USB) runs the GitHub Actions
Mesh-capable gateway image from openwrt-firmware b1b9e38. The replacement
mac80211, dot11ah and Morse modules are matched to this kernel. Ethernet and
other application containers are retained. AP and Mesh have distinct MACs,
one shared US channel 25 (914.5 MHz / 1 MHz), and independent supplicants.
The AP keeps its existing SSID, SAE credentials, address and DTIM10. The explicit
bench Mesh is open, ID `EZ-MESH-TEST`, DTIM1 as required by the pinned Morse
supplicant. No bridge, Mesh payload forwarding or batman-adv deployment is
claimed by this test.

The host NetworkManager leaves mesh0 unmanaged; its existing unmanaged-device
selectors are preserved. HALOW_INTERFACE is explicitly wlan0 so health checks
do not confuse the two Morse interfaces. Local Mesh `COMPLETED` and AP
`ENABLED` are startup checks, not proof of air connectivity.

Anonymous read-only LuCI is deployed from openwrt-firmware bca8473 at
<https://192.168.12.136:8443/cgi-bin/luci/admin/status/halow>. It retains its
existing TLS certificate. HTTP200 requires no cookie or login; live status is
readable, while file.exec and uci.set are rejected. CI additionally rejects
file.write and system.reboot. The viewer has no NET_ADMIN/SYS_MODULE or Docker
socket, and only the credential-free status directory is mounted read-only.
Its unused root account is locked; there is no password-configuration banner.

CI: [gateway](https://github.com/edgez-ai/openwrt-firmware/actions/runs/48738605651),
[viewer](https://github.com/edgez-ai/openwrt-firmware/actions/runs/48744955971).

## HC33 Mesh interoperability

Confirmed ESP32-S3 MAC b4:3a:45:a4:5a:2c, MM6108, application slot 0x10000 /
3 MiB. The retained continuous source-built Mesh application matched its flash
before the test (SHA256 b52a24ab65ae47157b30b75573b047cae4b4d564572cb4af0c4a0d66179e3913).
A bounded 120-second UART capture showed runtime_start=0, 921 completed TX,
zero TX failures/restarts/queue drops at the last 111-second sample, but no
allocated or established Mesh peers. Jetson saw HC33 Mesh MAC
02:00:45:a4:5a:2c and remained in OPN_SNT; HC33 received Jetson management
frames including MPM Open/Close and returned -6 (EDGEZ_UMAC_NOT_FOUND).

Source inspection confirms edgez_umac_mesh_controller_peering_action rejects
an action when no peering slot exists. Its discovery path normally creates the
slot from a matching Beacon. This narrows the next investigation to Beacon
reception/candidate creation and handling of a valid incoming Open before
Beacon discovery. It does not prove a malformed frame or an RF failure.
The diagnostic AIR counters match the old nRF MACs and cannot establish the
absence of Jetson Beacons. The core already has an S1G Beacon parser; claiming
that S1G support is wholly absent would be incorrect. Compressed-SSID filtering
and Linux/MCU firmware Mesh configuration still require direct verification.

## HC33 native STA checks

The credential-free test image is built only by GitHub Actions. Its UART0
configuration is temporary RAM data, never included in the repository, build
arguments or firmware. Only the application partition is programmed, with
write verification; bootloader, partition table, OTA selection, factory and
other data partitions are not programmed. No additional device backups are
created. Final in-memory comparisons against the existing pre-test references
confirmed both 0x000000–0x00ffff (boot/partition/NVS) and
0x7c0000–0x7fffff (OTA metadata, driver NVS, factory/device data) unchanged.
No readback data was saved to a new file.

The first image (b042373) initialized the native radio, accepted temporary
configuration and completed scanning, but did not find the AP. A paused-Mesh
scan and a normal idle-AP restart also did not find it. These were short native
30 ms wildcard scans, so they do not prove absence of AP Beacons. Pausing the
supplicant is not equivalent to removing its VIF. The gateway was returned to
healthy AP + Mesh operation after these bounded controls.

Follow-up f5ebb2a uses three directed channel-25 scans at 1500 ms per dwell,
covering a DTIM10 full-Beacon interval, with the same settings for initial
connection scans. CI also packages the resolved sdkconfig to check board and
radio settings. Association, DHCP, eight gateway pings and received TIM/DTIM
are separate checks; the AP configuration value alone cannot pass them.

CI: [first native STA image](https://github.com/edgez-ai/device-firmware/actions/runs/48743936887),
[longer-dwell image](https://github.com/edgez-ai/device-firmware/actions/runs/48745700332).

The follow-up image built successfully and was app-only programmed/verified.
Three 1500 ms directed scans completed with no target AP observed, both with
AP + Mesh and with a single AP VIF. A subsequent driver reload (morse only;
no full kernel/module stack replacement) reset firmware counters and restored
radio interfaces, but the fresh AP-only control still did not discover the AP.
At one fresh-radio sample, the firmware reported only 1 successful Beacon TX
against 432 Beacon TX lifetime expirations. Earlier successful Beacon TX stayed
at 1284 while lifetime expirations rose from 29962 to 30205. Configured duty
cycle read back 100%, so a configured low duty limit is not established as the
cause. These are firmware counters plus a receiver discovery failure, not a
complete RF capture proving the cause.

**Result:** Native STA association, DHCP, ping and received DTIM10 did not pass;
they were not reached. Mesh peering also did not pass. Local startup/health
alone is insufficient. The gateway is configured back to AP + Mesh, awaiting
a physical cold power-cycle of its HaLow USB adapter before retesting. No
claim of working AP/Mesh air coexistence is made for this Jetson run. HC33
retains the f5ebb2a native STA test application; its credentials are not persisted,
and the next run requires temporary UART configuration again. Raw captures
remain local and ignored by Git.

## nRF54 boundary

The existing nRF54 debug image has separately suffered an MM8108 firmware
assert and currently reports mesh VIF allocation=-3 in fresh capture. Its
settings/factory readback still matches the retained reference. No new nRF54
firmware or device-data write was made during these HC33 tests, and no
nRF54-to-Jetson peer establishment is claimed.

## nRF54 follow-up: remote rail cycle and unknown Open (2026-12-11)

A normal J-Link MCU reset reproduced `FW assert ab99326e11:384 (hart:2)`
before Mesh startup, including with Jetson Mesh removed for an AP-only control.
Jetson was restored to AP + Mesh after the control. This is separate from slot
exhaustion: the subsequent interface command times out after the firmware assert.

The carrier overlay and WNM pin document identify P2.00 as active-high HaLow
supply enable, P1.04 as RESETn and P1.05 as WAKE. No independent carrier schematic
was found in the checked local repositories/downloads. Readback confirmed the
expected GPIO configuration. With the MCU halted, SPIM00 was stopped/disabled,
RESETn/WAKE held low and the remaining signal pins made high impedance. P2.00
was held low 5.2 seconds, then high, followed by a normal MCU restart. GPIO
readback confirms the control transition; actual supply voltage was not measured.
No firmware, settings or factory data was written, and existing settings
reference comparison passed.

After that cycle, nRF Mesh runtime_start returned 0. A 50-second capture showed
277/277 completed TX, no failures/drops/restarts at the last summary, and received
Jetson Open/Close management frames. Jetson saw nRF Mesh MAC 50:37:cd:f3:5b:b6
at about -11 dBm, but remained OPN_SNT. Exact-ELF-derived controller counters
showed 551 received peering frames, zero malformed/security rejects and 551
state errors, with no discoveries: valid Opens were rejected because no prior
Beacon had allocated the sender's peer slot. An incoming-Open discovery fix is
being tested; this result is not yet a successful peer link or forwarding test.

The agreed persistent-mode design is primary_mode={none,STA,AP} plus an
independent mesh_enabled flag, with NVS override > Factory defaults > compatible
firmware fallback. Supported active combinations are STA, AP, Mesh and AP+Mesh;
STA+Mesh is rejected and none+Mesh-off is a stopped state. Both values must be
validated/persisted atomically. This is a design requirement, not a claim that
the current diagnostic firmware already implements runtime mode persistence.

The source fix also adds the matching open Mesh Configuration element to
outgoing Open/Confirm frames; the old open runtime emitted only Mesh ID/MPM.
Native Actions regression tests cover Open-before-Beacon discovery, duplicate
Open reuse, wrong recipient/channel/profile, truncated/duplicate IEs, protected
Open and secure-mode rejection. Firmware is built against the exact Mesh source
commit supplied to the workflow; both source identities are in its artifact.

The tested rail-cycle procedure is retained as
`firmware/scripts/halow_power_cycle_jlink.py` (requires pylink-square and the
exact running ELF). It is specific to the EdgeZ nRF54L15/FGH200M wiring above.
Pass a confirmed `--serial`, `--elf` and local `--log`; an optional
`--settings-reference` compares an existing reference in memory. Guard and
failure-recovery tests simulate MMIO without connecting hardware. This utility
is not an erase/recover tool and does not create device-data backups.
