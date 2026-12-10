# IWRL6432 component firmware update through EZ-DEV54

ESP32 keeps its existing Object5 self-update. EZ-DEV54/nRF54L15 does **not** self-update:
its registered updater is Advanced Firmware Update `/33629/0` for the external IWRL6432
META_IMAGE1, registered only in the selected radar hardware mode. Camera/GPS/base
registrations do not claim that a radar component is present. `/3/0/3` remains the nRF version. No MCUboot/slot migration, BLE removal,
external nRF storage or recovery SBL installation is part of this implementation.

## Provisioning and hardware gate

The default build contains the downloader, verifier and real TI ROM protocol. It refuses
operation without external trust material and a configured radar hardware identity.
Execute additionally requires radar runtime mode, working explicit boot straps and an
external application version response contract. No unknown SOP pin is assigned.

Supply CMake cache paths `EZ_RADAR_OTA_PUBLIC_KEY` (P-256 SPKI PUBLIC KEY PEM) and
`EZ_RADAR_OTA_CA_CERT` (CA certificate PEM, max4096 bytes). Generated headers contain only
public material. Private signing keys stay outside the repository. These are separate
from ESP32 OTA packages/trust. Set the following in an untracked/local Zephyr config:

```
CONFIG_EZ_RADAR_OTA_HARDWARE="your-radar-board-revision"
CONFIG_EZ_RADAR_OTA_PROJECT="radar"
CONFIG_EZ_RADAR_OTA_VERSION_COMMAND="version"
CONFIG_EZ_RADAR_OTA_VERSION_PREFIX="exact prefix emitted by your application:"
```

The version command is sent with CRLF. The prefix must match the start of a response line;
the following trimmed version must be1..31 printable ASCII bytes without whitespace and
must equal the signed package version exactly. This is a real peripheral response, not
the nRF git revision or a copy of candidate metadata. Empty current version means unknown.
TI documents the `version` command for its demo, but that output includes SDK/RF library
versions, which are not necessarily unique application build identities. Do not use a
shared SDK version to claim a different application image is running. The installed/new
radar application must expose a unique application version under the configured prefix;
its implementation/source is not included in this host repository. Confirm this contract
with the installed/updated radar application. A version response is
the implemented postboot communication health test; it is not an RF functional self-test.

Add `radar-ota-sop0-gpios` and, unless physically tied low, `radar-ota-sop1-gpios` to
`/zephyr,user` in a board overlay. Both properties use GPIO_ACTIVE_HIGH: logical0 is
physical low. Alternatively explicitly set `CONFIG_EZ_RADAR_OTA_SOP1_FIXED_LOW=y` when
SOP1 is physically low. These GPIOs must be the real wired boot straps, distinct from
one another and reserved UART/power/radio pins. No example pin number is supplied because
the current board files do not establish their wiring.

Current board code controls the radar supply through P1.09; NRESET is not connected.
In radar mode UART22 uses TX P1.11/RX P1.12. During ROM entry it powers the radar off,
holds TX low across external power-on (break), then enables115200/8N1 without flow control.
Normal radar baud erratum compensation is restored on leaving ROM. Confirm target UART
logic levels and boot-strap electrical wiring before deployment. Camera and GPS share the
connector but cannot be targeted by this updater.

## Signed package and bounded verification

Use a TI-generated **multicore `.appimage`**, not an ELF, ESP32 bin or nRF image:

```
python firmware/scripts/radar_package.py --image radar.release.appimage \
  --signing-key /outside-repository/radar-signing-key.pem \
  --revision 1 --hardware your-radar-board-revision --project radar \
  --version radar-application-version --output radar.ezrad
```

The new288-byte network-endian envelope signs224 bytes with ECDSA-P256/SHA256. It binds
model IWRL6432, hardware identity, project, version, monotonic revision, payload size,
whole-image SHA256 and a Merkle root. Each1024-byte block carries its index, exact size and
bounded authentication proof. Leaf hashes bind index and length; node/leaf domains differ.
The image limit is512KiB for this META_IMAGE1 profile; no backup partition is assumed.
A193-byte minimum test container is accepted structurally; real artifacts must be produced
by the TI toolchain. The native192-byte multicore header, MSTR/MEND, APPEND mode, image
count/size/magic and total length are checked before erase. The ROM performs its native
image CRC validation; the host's cryptographic authentication is additional protection.

The first URI pass reads and verifies the **entire** package and payload hash without
acquiring UART or writing the radar. Only after that does State become2 (Downloaded).
This ROM profile uses a **verified remote-backed candidate**: the signed header and URI
are retained in RAM, while the repository retains the immutable package. It is not an
inactive target slot or durable locally stored package. The URI must remain available
through Execute. After host reboot a new URI/preflight is required.

Execute reopens HTTPS, requires the exact same signed header, and checks each Merkle proof
before forwarding that block. The first block is authenticated before ROM entry/open
(download/erase). No unauthenticated payload block is written. The fixed working data is
one1024-byte block, at most320 proof bytes, header/hash state and bounded parser state;
there is no complete-image or unbounded hash-table allocation. Network progress follows
UART ACKs, providing backpressure.

HTTPS requires verified certificates, valid UTC and an ECDSA-compatible TLS1.2 server;
no redirects, chunked transfer, compressed payload, credentials-in-URI or plaintext fallback.
The server must send Content-Length, keep package content immutable, and honor the TLS
maximum-fragment-length extension (2048-byte receive budget). CA chains must fit the
configured12288-byte Mbed TLS pool. The OTA configuration is applied after BLE
configuration, so the pool is not silently reduced back to BLE's8192-byte baseline. Device `/3/0/13` and the existing gateway time-sync
path synchronize Zephyr system UTC used by TLS; expiration checks are never disabled.
The shared TLS/PSA allocator and key store use Zephyr-native mutex/condition hooks,
registered at POST_KERNEL priority0 before the library heap initialization at40. The
legacy prebuilt mesh arithmetic/entropy headers keep their original ABI; their shared PSA
backend is synchronized. Dynamic volatile key slots remain constrained by the shared
allocator; the existing persistent cache count was not mistaken for a session-key limit.
A missing clock/failed handshake reports a download error, not success. The new8192-byte
OTA worker stack and static TLS allocations must be included in the build map; actual
handshake/stack/heap high-water marks still require hardware validation. Allocation errors
must fail closed; passing a link is not proof that every certificate chain fits at runtime.

## LwM2M operations

1. Register the radar hardware mode using the existing persistent hardware selection.
   This is a separately initiated configuration change; the updater never reboots nRF.
2. Read `/33629/0/14` (component name) and `/33629/0/15` (last confirmed external version).
3. Set valid current UTC through `/3/0/13` or the existing gateway synchronization.
4. Write HTTPS URI to `/33629/0/1`; Observe State `/3` and Result `/5`.
5. After State2, Execute `/33629/0/2` with no payload (or AFU argument0 without a value).
6. Only after ROM close, external functional boot, matching version response and durable
   success checkpoint does Result become1. The nRF never calls its self-update reboot hook.
7. Cancel `/33629/0/10` before Execute reports10. Empty URI/single-NUL Package resets to0.
   Cancellation immediately resets visible state, but a cleanup busy gate prevents another
   job until the old worker has exited. Cancel/reset during Updating is rejected.

The object only implements one external component, no linked/batch components or server
Create/Delete. It uses normal Wakaama Read/Discover/TLV/Observe callbacks. Required server
XML/type metadata is included. Generic Device Event `/31031` reports coarse firmware
state/result changes from the Wakaama thread, never per UART block and never chat data.

## Failure, ownership and recovery

A cooperative supervisor handoff owns UART exclusively; normal sensor parsing and optional
configuration pause until release. Hardware-mode changes, controlled host reboot and WNM
sleep are gated while a candidate/update is active. No UI, cloud automation or host image
rewrite is introduced. A failed pre-erase attempt restores normal boot straps/UART. Once
open/erase may have occurred, failure keeps normal radar traffic paused and requests ROM
recovery instead of intentionally booting a partial image.

A small ZMS/settings transaction record marks recovery **before** Open Download. It is
cleared only after successful external version confirmation. Host power loss therefore
causes the next boot to hold the radar supervisor; configured SOP controls select ROM.
A bad/missing recovery record fails conservatively. There is no automatic resume based on
a guessed offset: ROM SEND_DATA is append-only and has no sequence ID. An ambiguous ACK,
NACK, timeout, network failure or partial transfer terminates that session. Retry requires
a fresh preflight and fresh ROM session starting from zero. Ping alone is retried3 times.

TI ROM frames are checked against SWRU599C4.6.3: strict5-byte ACK/NACK, payload checksum,
240-byte data payload, SFLASH2/META_IMAGE1=4 open, and SFLASH2 close, followed by the documented Get Status0x23 response with zero error bits. A nonzero native status or bad status checksum prevents functional boot. The old whole-buffer
API remains available through the same streaming implementation. No inactive-slot switch,
new bootloader, unknown command or installed factory fallback is invented.

**No guaranteed power-loss rollback.** ROM direct writing can leave the radar application
unbootable after interruption. Recovery requires nRF+network to return, working boot-strap
and power control, and a valid signed package, or physical TI ROM/USB service. nRF itself
remains bootable. TI documents fallback locations, but this board's backup images are not
known to be installed; this implementation does not claim them or overwrite them on purpose.
A restored application with the wrong version still reports failure. The signing revision
is saved only after confirmed success and older revisions are rejected on later preflight.

## Verification

`tests/test_radar_update.py` compiles the real package/transfer/ROM clients with ASan/UBSan
and verifies real P256 signatures using host OpenSSL. It covers boundary blocks, whole
preflight-before-UART ordering, malformed signature/target, proof/index/payload corruption,
truncation/extra data, second-pass substitution, UART partial reads/bad ACK/NACK, cancellation,
network interruption and poisoned-session non-retry. The Wakaama harness checks external
identity/version, TLV, Observe, Update gating, reset and cancellation. Dependencies are
Python cryptography, a C compiler and OpenSSL development/pkg-config files.

No test executes a real radar erase/reset, nRF reboot or installed-device firmware change.
See the task's build evidence for exact sizes and remaining board-dependent validation.

References: [TI SWRU599C](https://www.ti.com/lit/ug/swru599c/swru599c.pdf),
[TI ROM flashing](https://software-dl.ti.com/ra-processors/esd/MMWAVE-L-SDK/05_04_00_01/exports/api_guide_xwrL64xx/GETTING_STARTED_FLASH.html),
[AFU resource definitions](https://avsystem.github.io/Anjay-doc/FirmwareUpdateTutorial/FU-AdvancedFirmwareUpdate/FU-AFU-ResourceDefinitions.html).

TI documents `version` in [IWRL6432FSPEVM guide](https://www.ti.com/lit/ug/swru628/swru628.pdf).
The default prefix remains empty so an unverified demo response cannot silently count as
application confirmation.

Current Version becomes unknown while ROM recovery/erase is active. After a readable
application response it reports the actual version even if it is the wrong/fallback
version or the durable success checkpoint fails; those cases still report update failure.
