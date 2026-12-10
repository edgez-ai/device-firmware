# Pre-UDP AP-only source restoration — 2026-12-10

## Evidence and exactness boundary

There is **no uniquely recoverable Git commit for the pre-UDP AP experiment**.
The last earlier parent `23d1b80` has no experiment directory. Its first tracked
snapshot `1746153` already contains both UDP workloads, their common packet
header and the AP/Mesh allocation profile. Restoring that entire snapshot would
not remove UDP. No older experiment source backup was found.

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

This restoration removes the provably added workload and pairing paths and
retains that AP/observer behavior. It is **not a claim of byte-for-byte recovery
of unavailable original source, or of reproducing the exact old binary**. The
AP application is now explicitly AP-only rather than retaining the dormant
Mesh-probe branches from the earlier combined experiment source.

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
- Remove the capability-probe environment, extra Mesh-VIF allocation path,
  Mesh beacon encoding and editable Mesh source-library build dependency.
  Preserve native AP timing and beacon diagnostics through a scalar helper.
- Restore HC33 to scan/association/received-Beacon observation, using the
  original success message recovered from its pre-UDP application image.
- Remove the later pair-version header generation, pair manifest/packaging
  helper, pairing tests and pair deployment instructions. Existing repository
  GitHub Actions files are unchanged.

## Validation and hardware boundary

Static checks and local compilation are performed on the restored active
profiles. Built ELFs/images must contain AP/Beacon observer markers, with no
UDP workload entry, pair marker or application Mesh-VIF/runtime entry. A local
build does not establish that AP broadcasts or DTIM10 reception work on hardware.

This source-restoration phase performs **no device programming, reset or radio
configuration change**, no push and no Mesh test. The nRF board remains on the
previously flashed AP-only DTIM10 rollback image; HC33 retains its repaired valid
application. The earlier unresolved radio assertion/disabled beacon state and
requested physical power cycle are not concealed by a source-build result.
