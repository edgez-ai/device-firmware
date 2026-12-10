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
This is not a claim that a new build is byte-identical to the old binary.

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
