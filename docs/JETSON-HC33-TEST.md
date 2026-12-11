# Jetson1 / HC33 gateway validation — 2026-12-11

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
