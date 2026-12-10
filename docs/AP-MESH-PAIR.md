# AP/DTIM10/UDP baseline pair and coexistence gates

## Status and scope

Local checkpoint `1746153` preserves the previously uncommitted source. The initial
2026-12-10 read-only check found nRF54 running the old AP-only DTIM10 image,
without the new UDP receiver, and HC33 rebooting because neither application
slot was bootable. nRF54's startup log reported DTIM period 10/count 8, but
later logs showed beacon/health-check/register failures. This is not current
air-interface DTIM evidence. No recovery, reset or programming occurred during that initial read-only phase;
subsequent authorized local work is recorded below.

The pair below restores a controlled **AP-only baseline**, not AP+Mesh. The
shared driver has one beacon owner; the concurrent-VIF probe does not attach
the Mesh runtime. Local interface allocation and successful queue submissions
cannot establish RF transmission, peering or forwarding.

## Matched local build (authorized 2026-12-10)

The user explicitly changed the earlier GitHub-only preference for this run.
Do not push or dispatch workflows. Both profiles are built from the same local
source commit, with the shared header and dependency revisions recorded in
`firmware/experiments/pair.json`.

| Role | Project | Environment | Deployable file |
| --- | --- | --- | --- |
| nRF54 AP receiver | `firmware/experiments/ap_mesh_us915` | `ap-dtim10-udp-power-us915` | `nrf54/firmware.hex` |
| HC33 STA sender | `firmware/experiments/hc33_ap_mesh_probe` | `hc33-probe` | `hc33/application.bin` |

Use the existing PlatformIO installation and pinned SDK checkouts. Point
`EDGEZ_HALOW_MESH_SOURCE_ROOT` to the clean editable Mesh checkout at the pinned
revision, and `EZ_DEV54_NINJA` to the installed modern Ninja. Build:

```sh
pio run -d firmware/experiments/ap_mesh_us915 -e ap-dtim10-udp-power-us915
pio run -d firmware/experiments/hc33_ap_mesh_probe -e hc33-probe
```

On the documented macOS SCons `FortranCommon` failure after configuration, use
only the generated HC33 CMake/Ninja build, with `IDF_PATH` pointing to the same
PlatformIO `framework-espidf`, its Xtensa compiler on PATH, and the same IDF
Python environment. Build `hc33_ap_mesh_probe.elf`, then convert that ELF using
`esptool --chip esp32s3 elf2image --flash_mode dio --flash_freq 80m --flash_size
16MB`. Do not substitute a different SDK or bootloader to bypass the error.

After both builds succeed, package into new output directories:

```sh
python3 firmware/scripts/experiment_pair.py package nrf54 artifacts/pair-local/nrf54
python3 firmware/scripts/experiment_pair.py package hc33 artifacts/pair-local/hc33
python3 firmware/scripts/experiment_pair.py combine artifacts/pair-local artifacts/ap-udp-pair-local
```

The pair includes binaries/ELFs, build configurations, dependency source
manifests, `pair-manifest.json` and `SHA256SUMS`. Packaging rejects mismatched
source commits, protocol hashes, Mesh revisions, roles, profiles and file
checksums. Both boot logs print `PAIR`, role, full source revision and protocol
hash. Do not mix these with older application backups or claim that a build
proves current over-the-air behavior. No script here flashes hardware.

## Matched transport and readiness

The two boards communicate over **HaLow UDP**, not an inter-board UART cable.
HC33 UART0 is the host command console: 115200 baud, SoC default TX GPIO43/RX
GPIO44. Its input driver uses a 512-byte RX buffer and a 24-byte command buffer.
Send `power` followed by LF; CR is ignored. Do not issue it before `POWER READY`.
There is no binary UART command ID or board-to-board UART handshake. The
nRF54 experimental overlay disables its external device UART.

Both sides include `firmware/experiments/include/halow_power_test.h`:

- AP `192.0.2.1/24`; STA `192.0.2.2/24`; UDP destination port 45454.
- Exactly 64 bytes: magic `HC33PWR1` at 0..7, nonzero 32-bit session at 8..11,
  32-bit sequence 1..60 at 12..15, both big-endian. Byte `i` at 16..63 is
  `(sequence + i) & 255`.
- HC33 initializes HaLow/static IPv4, scans, associates through its STA callback,
  then enters the blocking console loop. `power` waits 10 quiet seconds, sends
  60 packets at 1 Hz, and returns to waiting. Send success means queued only.
- nRF54 enables AP/DTIM10, assigns static IPv4 and binds its receiver before
  reporting `UDP POWER READY`. One poll slot blocks without periodic RX logs;
  a 65-byte buffer detects oversize datagrams. Validation counts unique packets,
  duplicates and bad data. No echo is sent. Three seconds without a packet
  closes an active partial run; all 60 unique packets close a complete run.
- A delivery pass requires the AP summary `unique=60 expected=60 bytes=3840`
  with `dup=0 bad=0`, not just the sender's 60 successful `sendto` calls.

HC33's prepared profile disables power save; it does not request listen interval
10, non-TIM, WNM or TWT. Received Beacon DTIM period/count must be observed by
the associated HC33 parser. Count cycles 9..0; it is not the period. Host log
timestamps are not precision RF timestamps. None of this alone proves a current
consumption reduction.

## Backup, controlled deployment and rollback

Use only the already authorized US915/shielded test conditions. First confirm
that the connected targets are the known nRF54L15 carrier and HC33, and record
probe ID, chip identity, flash capacity and current partition table. The HC33
bootloader previously reported 8 MiB while this experimental build config uses
a 16 MiB image header: reconcile physical capacity/header compatibility before
programming. Do not assume a generic ESP32 or nRF9151 is the target.

1. Keep private backups in ignored `.device-backups/`, with restrictive file
   permissions. Preserve a complete HC33 flash read, partition table, NVS,
   OTA-selection, factory and device-data areas; preserve the nRF application
   and settings/factory region. Record hashes. Do not print their contents.
2. Verify final artifact checksums and paired source/protocol IDs. Confirm the
   nRF HEX addresses fit application flash and do not touch the live reserved
   settings/factory range. Verify the observed partition table, HC33 application
   size and offset. No tool here automatically programs hardware.
3. Program nRF54 with ordinary J-Link loadfile, without recover/mass erase.
   Program **only** HC33's selected application at its confirmed existing offset
   (previously `ota_0` at `0x10000`, size `0x300000`). Never flash a generic merged
   image, bootloader, partition table, OTA-selection or data to fix this test.
4. Require normal program verification, then check both `PAIR` startup markers
   against the same manifest. Require AP readiness, HC33 association and actual
   received Beacon TIM records before issuing any traffic command. Treat boot
   loop and protocol mismatch as distinct failures.
5. On trouble, stop traffic and restore only the original backed-up applications
   to their recorded addresses. Verify data-area hashes still match. If SWD or
   serial transport fails, stop and repair the physical link; do not use erase
   or alter data/security settings to force recovery. Restoring a known working
   observer is preferable to the current invalid HC33 application snapshot.

## Bounded validation order

1. **AP-only:** healthy radio, association, 40 received Beacons with DTIM period
   10 and correct count cycle; one bounded 60-packet run with receiver totals.
   Keep debug connection/activity outside any quiet power measurement window.
2. **Mesh-only control:** use a separately matched known Mesh firmware pair,
   verify peering and two-way data. This workflow does not build that control;
   do not combine this AP receiver with the exclusive raw-RF Mesh adapter.
3. **AP+Mesh:** only after shared RF ownership and independent per-VIF beacon
   handling exist, compare AP-only and Mesh-only results against AP+Mesh.
   Require continuous AP association/beacon reception, Mesh peering, simultaneous
   bounded traffic on both links, then actual AP-client-to-Mesh forwarding.
   Exercise link recovery without losing the AP management/recovery path.
4. For an initial stability gate, collect sequence loss, disconnect/re-peer and
   reset counters over 10 minutes with finite timeouts; stop on radio/register
   errors. Configuration/build success alone is never a coexistence pass.

Do not mark later gates passed if an earlier gate fails. Raw serial/RTT logs,
images and device backups remain ignored local files, not Git commits.

## Local build and AP-only rollback result — 2026-12-10

Source `e38a433` was built locally after explicit user authorization; nothing
was pushed and no GitHub Actions run was requested. Pairing tests (5 cases) and
native ASan/UBSan checks of the shared packet encoder/decoder passed. The native
checks covered all 60 sequences, truncation, oversize, invalid session/sequence
and payload corruption.

- nRF54 AP/UDP profile: PlatformIO success; native linker FLASH 1,027,332 bytes,
  RAM 243,284 / 262,144 bytes. Intel HEX addresses were below `0x15c000`.
- HC33: PlatformIO configuration succeeded, but SCons failed on missing
  `SCons.Tool.FortranCommon`. The generated Ninja target linked successfully;
  esptool created a 1,260,784-byte image with valid checksum/hash and application
  version `e38a433`. Both images contained the same source/protocol markers and
  the pair checksums were verified. The initial parallel builds also exposed
  replacement of the shared PlatformIO CMake package; avoid overlapping package
  installation in subsequent reproductions.
- The original AP+Mesh-VIF allocation control also built successfully, FLASH
  1,026,380 bytes, RAM 243,308 bytes. It was **not flashed** and proves no Mesh
  peering or concurrent RF behavior.

Read-only HC33 ROM access identified MAC `b4:3a:45:a4:5a:2c` and actual 16 MiB
Flash. The old bootloader's 8 MiB banner was not a physical-capacity result.
The live partition table confirmed `ota_0` at `0x10000`, size `0x300000`.
The first 4 KiB of that slot were entirely erased (`FF`), establishing the
immediate cause of its invalid-magic boot loop. Private backups include the
full application slot and device-data region. Only the application image was
normally programmed; esptool verified its hash. It then booted the matching
revision and initialized HaLow successfully. The first air scan did not see AP.

The matched nRF application was normally programmed and verified, with its
40 KiB settings/factory region unchanged. AP startup configuration still read
back SSID `EZ-AP-MESH-TEST`, channel 25 / 914.5 MHz, 1 MHz bandwidth and DTIM 10,
but the AP did not remain discoverable. Configuration is not air evidence.

The user then explicitly stopped coexistence work and requested AP-only
rollback. nRF54 was restored to the previously verified AP-only DTIM10 image,
SHA256 `b5cbc6d83749d0ee18a2a44e53ebf13f68ba13febc7b39bf66d03877108c4684`.
J-Link program/verify passed and settings/factory remained unchanged. Neither
the matched AP-only application nor this rollback image starts Mesh peering;
no AP+Mesh control was deployed. HC33's repaired valid application was kept.

After rollback, the AP log recorded beacon start, then radio firmware assert
`ab99326e11:384 (hart:2)` and inability to recover with AP active. Subsequent
beacon state was disabled, invalid VIF and zero queued count, despite AP local
state returning success. A fresh HC33 reset/scan still did not observe the AP.
Consequently **current DTIM10 air reception, UDP delivery and coexistence have
not passed**. A full physical power cycle of the nRF54/HaLow board was requested
before another AP-only air check. Do not automatically resume Mesh experiments.

Large images, logs, pair manifests and device backups remain ignored local
artifacts. No mass erase/recover was used. This section records functional
checks, not any power-consumption measurement.
