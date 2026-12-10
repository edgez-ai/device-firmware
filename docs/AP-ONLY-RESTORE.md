# Pre-UDP AP-only source restoration — 2026-12-10

## Evidence and exactness boundary

There is **no uniquely recoverable Git commit for the pre-UDP AP experiment**.
The last earlier parent `23d1b80` has no experiment directory. Its first tracked
snapshot `1746153` already contains both UDP workloads, their common packet
header and the AP/Mesh allocation profile. Restoring that entire snapshot would
not remove UDP. No earlier Git snapshot exists. A subsequent targeted search of local operation
records recovered the literal source replacements/appends that introduced UDP
at 2026-12-09T22:49:42.126Z. Reversing only those edits against `1746153`,
without executing historical commands, recovered six pre-UDP source/config files.
The reconstructed files and checksums remain in ignored local evidence.

The selected behavioral baseline is the documented AP-only DTIM10 observer
before the later UDP workload. Evidence predating that workload includes:

- The AP-only / DTIM10 profile and prior received-Beacon observations recorded
  in the experiment READMEs at `1746153`.
- Retained AP-only image SHA256
  `b5cbc6d83749d0ee18a2a44e53ebf13f68ba13febc7b39bf66d03877108c4684`,
  which has the AP-only marker and no UDP receiver marker.
- The retained HC33 pre-UDP observer image, whose original success string is
  `AP ASSOCIATION PASS; DHCP/IP traffic and Mesh peering are separate checks`.
  It contains received-Beacon TIM diagnostics and no UDP workload markers.

This restoration reverses the recorded UDP edits and the later pair-version
changes. The recovered nRF main source, preparation script and CMake file match
the pre-UDP evidence byte for byte. HC33 main source and its component CMake
source list were also verified byte for byte and left unchanged thereafter.
The retained old Mesh-probe branches/dependencies belong to that historical
scaffolding; they are not extra new features of this restoration.

One intentional configuration difference remains: the historical scratch
PlatformIO file defaulted to `ap-mesh-us915`, while the actually tested pre-UDP
AP baseline was selected explicitly as `ap-only-dtim10-us915`. The restored
default selects that AP-only/DTIM10 environment to prevent accidental Mesh-VIF
allocation. Existing dormant environments and their original macros are retained.
This configuration/default difference does not affect the explicitly selected
AP-only build. The final image comparison below establishes binary identity.

## Saved state and scope

`1746153`, `e38a433` and `b9ca6f5` retain the UDP/coexistence work and its local
validation. Before removal, the complete tracked experiment and pairing sources
at `b9ca6f5` were also archived under ignored local artifacts, SHA256
`a34212f4603100faea2168c5a2763d6a5a34b646e116932cc49eaa117b84a045`.
Private backups, original logs and compiled images were not deleted or committed.
The worktree was clean before this restoration; unrelated OTA, sleep, radar,
production Mesh and other firmware features were left unchanged.

The active experiment changes are:

- Default nRF environment is `ap-only-dtim10-us915`; retain open test SSID,
  channel 25 / 914.5 MHz, 1 MHz bandwidth, 100-TU interval and DTIM10.
- Remove UDP receiver/sender, common packet header, UART `power` command,
  static test addressing, UDP poll configuration and dedicated UDP environment.
- Retain the pre-existing dormant Mesh capability-probe environment, VIF helper,
  source-library dependency and beacon diagnostics exactly as pre-UDP source.
  The selected AP-only environment defines `AP_MESH_AP_ONLY=1`, excluding VIF
  allocation and Mesh beacon preparation/runtime paths from the active app.
  Do not silently switch to the historical non-AP-only environment.
- Restore HC33 to scan/association/received-Beacon observation, using the
  original success message recovered from its pre-UDP application image.
- Remove the later pair-version header generation, pair manifest/packaging
  helper, pairing tests and pair deployment instructions. Existing repository
  GitHub Actions files are unchanged.

## Validation and hardware boundary

Static checks and local compilation are performed on the restored active
profiles. The default built ELFs/images must contain AP/Beacon observer markers, with no
UDP workload entry, pair marker or active application Mesh-VIF/runtime entry.
The earlier extra-cleanup version is retained at `3538a39`; this correction
restores historical scaffolding rather than rewriting that commit. A local
build does not establish that AP broadcasts or DTIM10 reception work on hardware.

This source-restoration phase performs **no device programming, reset or radio
configuration change**, no push and no Mesh test. The nRF board remains on the
previously flashed AP-only DTIM10 rollback image; HC33 retains its repaired valid
application. The earlier unresolved radio assertion/disabled beacon state and
requested physical power cycle are not concealed by a source-build result.

## Final faithful-restoration validation

Restoration commit: `35de48e` on `codex/lwm2m-firmware-update`.
The earlier checkpoints remain in history; no reset/rewrite or push was used.

The default nRF54 `ap-only-dtim10-us915` local build passed in 173.66 seconds:
FLASH 1,024,520 bytes and native linker RAM 243,284 / 262,144 bytes. Intel HEX
checksums passed, all programmed addresses remain below `0x15c000`, and the
ELF contains the AP-only marker but no UDP workload/pair marker or referenced
application Mesh probe/encoder/runtime-start symbol. Historical dormant Mesh
source/library scaffolding remains available, as before UDP; the selected
AP-only macro excludes those application paths.

The freshly built nRF54 HEX was decoded to its 1,024,520-byte flash-image span
(with omitted bytes filled with erased `FF`) and compared against the retained
pre-UDP AP-only DTIM10 flash backup. **Every byte matches: zero differences**.
Both image SHA256 values are:

`b5cbc6d83749d0ee18a2a44e53ebf13f68ba13febc7b39bf66d03877108c4684`

This confirms the recovered pre-UDP AP firmware, rather than merely disabling
UDP in a different image. The default profile selection is the only intentional
PlatformIO configuration-file delta from the recovered historical scratch file.

The unchanged restored HC33 observer linked successfully using the generated
Ninja target. Its application version is `3538a39` (the commit at which those
HC33 files were restored); later faithful-restoration edits did not change
those files. Its generated ESP32-S3 image checksum/hash is valid and contains
the original association-success message and received-Beacon observer, with
no UDP workload, `power` command or pair marker. Runtime/build metadata means
no claim is made that the HC33 image is binary-identical to its older backup.

Final build outputs and hashes are retained locally under ignored
`artifacts/pre-udp-ap-restored-35de48e/`; raw comparison/provenance evidence is
also ignored. SDK submodules, production features and GitHub Actions files
were not changed. This final source-restoration phase performed no device
programming/reset, no push and no Mesh or air-interface test. The previously
observed radio/AP hardware fault remains a separate unresolved issue.

## Subsequent explicitly authorized flash and air verification

After the code-restoration-only phase, the user explicitly requested flashing
both restored images. No Mesh or UDP-workload image was deployed.

- nRF54 probe 607000398: J-Link compared the full restored HEX and reported
  contents already identical, then reset/run normally. The settings/factory
  region remained byte-identical to its private backup. Live beacon state was
  enabled on VIF 1 at 100 TU; queued count increased from 1831 to 1850 between
  observations. Queue count alone was not used as air-delivery evidence.
- HC33 MAC `b4:3a:45:a4:5a:2c`: its previous valid application was verified and
  fresh device data backed up. Only the restored observer application at
  `0x10000` was programmed: 1,238,720 bytes, full-image hash verified. Boot
  version `3538a39` matches the unchanged restored HC33 source.
- HC33 initialized HaLow, found the AP at -54 dBm / 1 MHz, associated, and
  received 40 connected Beacons. Every received DTIM period was **10**, with
  correct modulo-10 counts. Count zero appeared at samples 7/17/27/37;
  host-observed zero-to-zero intervals were 1020/1030/1020 ms. Received scan
  Beacon interval was 100 TU. These host timestamps are not precision RF timing.
- The entire HC33 preserved data area `0x7c0000..0x800000` was read back after
  programming and matched its fresh pre-flash backup exactly. Following this
  read, HC33 was restarted to leave it running, associated again at -53 dBm,
  and received another 40 Beacons with period 10 and valid count progression.

Final device state is AP-only/DTIM10 on nRF54 and the native Beacon observer
on HC33. The previous AP-not-observed condition was not present in these final
captures; no physical power cycle was required during this flash verification.
This confirms current association and DTIM reception, not long-term stability,
IP delivery, power savings, or AP/Mesh coexistence. No mass erase/recover,
bootloader/partition rewrite or Git push was performed. Raw evidence and private
backups remain ignored local files.
