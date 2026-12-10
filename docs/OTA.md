> Current target scope: ESP32 retains Object5 self-update. nRF54L15 does not self-update;
> it now exposes the external IWRL6432 component through `/33629/0`. See
> [UART radar updater](RADAR-UPDATE.md). The nRF self-OTA layout and size sections below
> are historical investigation evidence, not the current upgrade target or a request to
> remove BLE. `firmware_update_zephyr.c` is retained as a legacy fail-closed backend and
> is no longer registered by the unified nRF client.

# LwM2M firmware update and measured platform limits

This change adds standard OMA Firmware Update Object **5**, version 1.0 resource
semantics, to both clients. It does not flash, migrate or reboot any installed
device. The existing Geofence/Event commits are preserved. It does not remove
BLE, mesh, HaLow, GPS or other features from the default build.

Sources: [OMA Object 5](https://raw.githubusercontent.com/OpenMobileAlliance/lwm2m-registry/prod/5.xml),
[ESP-IDF 5.5.4 OTA](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/system/ota.html),
[MCUboot/Zephyr](https://docs.mcuboot.com/readme-zephyr.html).

## Object 5 resources and lifecycle

| Path | Access | Implemented behavior |
| --- | --- | --- |
| /5/0/0 | W | Push is unsupported (4.05); a single NUL resets the state machine |
| /5/0/1 | RW | HTTPS Package URI, at most 255 ASCII bytes; empty resets/discards |
| /5/0/2 | E | Update only in Downloaded; select verified candidate then defer reboot 2 s |
| /5/0/3 | R/Observe | 0 Idle, 1 Downloading, 2 Downloaded, 3 Updating |
| /5/0/5 | R/Observe | Standard result codes 0..9 |
| /5/0/8 | R multiple | HTTPS=3 only when the backend is provisioned/enabled; otherwise empty |
| /5/0/9 | R | 0 Pull only |

Result codes: 0 initial, 1 success after post-boot confirmation, 2 insufficient
flash, 3 insufficient RAM, 4 interrupted/failed connection, 5 integrity/signature
failure, 6 unsupported package or unprovisioned verifier, 7 malformed URI,
8 update/boot/storage failure, 9 unsupported URI protocol. Read-all omits
write-only Package and executable Update. Discover exposes supported resources.
Downloads and state transitions notify normal Wakaama Observe from its task.
The transport retains existing CoAP block-wise handling; firmware bytes stream
over HTTPS with 1024-byte chunks, not a multi-megabyte CoAP RAM allocation.

A new nonempty URI is accepted only in Idle. Changing URI while busy returns
5.03. Reset is rejected during Updating. A failed boot-selection preparation leaves
the verified candidate Downloaded with Result 8, so Update can be retried or
the candidate explicitly reset. Interrupted downloads discard their
candidate logically and return Idle; they do not resume across reboot. State
and URI are volatile, while final result and pending boot identity are in NVS.
The SDK aborts the inactive image write on failed/cancelled download. The old
active application and bootloader are never erased by this code. A completed
image is not selected for boot until Execute Update. Resetting Downloaded
removes its in-memory eligibility; it never changes the active boot partition.

## ESP32-S3 / EZ-DEV01

The existing partition table already provides OTA0 at 0x10000 and OTA1 at
0x310000, each 0x300000 (3 MiB), plus 8 KiB OTA metadata at 0x7c0000. The
worker checks the selected partition is an application distinct from the
running one, bounds both Content-Length and manifest size, and uses
`esp_ota_begin/write/end`, partition descriptor validation and
`esp_ota_set_boot_partition`. HTTP redirects/chunked responses are rejected;
only HTTPS with the SDK certificate bundle and certificate-time checks is used.

### Trust and release packaging

OTA is **fail-closed by default** until a release public key and positive
compiled revision are supplied, and the rollback-capable bootloader setting
is enabled. There is no default test key and no signing private key in the
repository. The build requires Python cryptography (already in the IDF venv).

Supply `EDGEZ_OTA_PUBLIC_KEY=/absolute/path/release-public.pem` and
`EDGEZ_OTA_REVISION=N` during CMake/PlatformIO configuration. The key must be a
P-256 public PEM, not a private key. CMake emits a public-only C header in the
build directory. Revision is a monotonic uint32 release counter. A future
candidate must be built with its own new revision matching its signed manifest.
The active/candidate project_name and candidate app version must also match
the authenticated manifest. The target is explicitly EZ-DEV01.

The distribution file is a signed envelope, not a raw ESP BIN:

```sh
python firmware/scripts/ota_package.py --signing-key /outside/repo/release-private.pem \
  --image candidate.bin --output candidate.ezota --revision 2 \
  --image-version EXACT_ESP_APP_VERSION
```

The 224-byte header contains: magic 8 bytes; platform format 1, image length
and revision as big-endian uint32; 12 reserved zero bytes; zero-padded 32-byte
project, target and version strings; SHA-256 of the complete raw image; then
64-byte raw ECDSA-P256 signature (r||s) over SHA-256(header bytes 0..159).
Signature verification precedes the first flash erase. Payload SHA-256 and
ESP-IDF image/chip/descriptor checks precede Downloaded. Revisions <= the
running/last-confirmed counter are rejected. Counter advancement occurs only
after confirmation so rollback can still boot the prior application.

### First deployment and confirmation

The initial installed bootloader must have
`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`; the defaults now request it, but
existing cached sdkconfig files may retain n and require explicit menuconfig
or a fresh reviewed build. The existing installed bootloader's settings cannot
be inferred from this source tree. A reviewed **initial bootloader/app bundle**
installation is required if the live bootloader lacks rollback. This task does
not perform that installation or any irreversible eFuse changes. This is
software image authentication, not hardware Secure Boot against physical flash
modification; secure boot/flash encryption provisioning remains a separate
manufacturing decision.

Before fetching HTTPS, set valid UTC through standard Device Current Time
`/3/0/13` (Unix seconds, accepted 2023..2100), or another existing trusted clock
source. No certificate-time checks are disabled. Missing clock returns Result 4.

Execute writes pending target/revision to NVS before selecting the SDK boot
partition. Reboot is deferred 2 seconds to let the LwM2M ACK leave. A trial image
must match its compiled release revision and maintain a registered LwM2M client
for 30 seconds, then calls `esp_ota_mark_app_valid_cancel_rollback`; only then is
Result 1 persisted and the minimum revision advanced. This health gate proves
startup, radio/IP, Wakaama and registration, not every optional peripheral.
Failure to confirm within 120 seconds or an inconsistent pending revision
requests SDK rollback. A crash/reset before confirmation is handled by the
rollback bootloader. The previous application reports Result 8 after rollback.
Remote WNM sleep is held while Downloading/Downloaded/Updating and while a
cancelled worker is finishing its bounded HTTP cleanup. Reset reports Idle
immediately; a new transfer waits for worker cleanup to avoid races.

## nRF54L15 / EZ-DEV54: actual current blocker

The installed-board requirement is **no external flash**. Current build:
`CONFIG_BOOTLOADER_MCUBOOT=n`, load offset 0, app limit 0x15c000. The nominal
MCUboot partitions in the board DTS do not make OTA usable: the current
application spans them, including part of the nominal secondary slot. The
nRF54 backend deliberately never opens/erases either slot, advertises no pull
protocol, and reports Result 2 for a valid attempted download. Execute cannot
enter Updating. This is an explicit unavailable capability, **not nRF54 OTA
support** and not an Update callback claiming success.

Measured pre-OTA full-feature build (23d1b80 functionality): raw zephyr.bin and
linker FLASH usage both 1,143,756 bytes; ELF file/debug size is not flash use.
There is no signed image. Internal RRAM is 0x17d000 = 1,560,576 bytes. Nominal
boot reserve 0x10000 = 65,536; each slot 0xa6000 = 679,936; Settings 0x9000 =
36,864; factory page 0x1000 = 4,096 at 0x165000. Tail 0x17000 = 94,208 is not a
contiguous replacement image slot. Raw image exceeds a current slot by 463,820
bytes (452.95 KiB): at least 40.55% payload reduction before signatures.

An illustrative 512-byte header + 256-byte signature/TLV budget + 4-KiB trailer
leaves 675,072 bytes payload and a 468,684-byte deficit. These are budgets, not
a measured production signed image; a swap algorithm may require another
sector. A 64-KiB MCUboot image itself has not been built/proven to fit.

Even optimistically repartitioning the whole RRAM while retaining the sizes
of bootloader/settings/factory reservations gives only 724,992 aligned bytes
per slot, requiring at least 36.61% payload reduction. That upper bound assumes
relocating persistent data/factory layout, not just reusing the existing fixed
factory address. Keeping its address restricts contiguous-slot placement more.
The theoretical extra NVM deficit for two current raw images plus those
reservations is 833,432 bytes, before signing/alignment/swap overhead.

Run the read-only audit:

```sh
python firmware/scripts/check_ota_layout.py firmware/.pio/build/ez-dev54/zephyr
```

It exits 2 when OTA is infeasible. A future safe internal-only OTA configuration
needs a materially smaller full-function signed image, a measured MCUboot
build with signature verification/test-revert support, non-overlapping slots,
a chosen swap/trailer layout and deliberate initial SWD migration preserving
factory/Settings data. Merely enabling BOOTLOADER_MCUBOOT on the present image
cannot make it fit. No unsafe self-overwrite, direct slot1 write, bootloader
replacement or silent feature removal is implemented.

## Validation and limits

`tests/test_firmware_update.py` links actual Object 5/manifest code with real
Wakaama under ASan/UBSan. Its backend is mocked: URI/state/Observe, oversize and
corrupt download results, reset/cancellation, prepare failure, delayed reboot,
confirmation and manifest metadata/partition bounds are exercised without
hardware writes. `tests/test_ota_package.py` verifies real P-256 signatures,
wrong keys, tampering of metadata/digests and package bounds using ephemeral
in-memory fixtures. Platform builds separately compile/link real SDK backends.
Power-cut, real HTTPS deployment, post-boot rollback and peripheral health
must still be validated on a spare device after reviewing a concrete release
bundle; none are claimed as hardware-tested here.

## BLE-off size experiment (temporary, not a product change)

The baseline before Object 5 is 1,143,756 bytes. Zephyr's ELF footprint report
attributes 255,097 bytes to the exact `morsemicro_firmware` symbol and 291,771
bytes to other HaLow driver/SDK source (separate, non-overlapping groups).
That is about 534 KiB/47.8% combined. Wakaama attributed source is 28,576 bytes,
GPS 4,872, and Geofence/Event 7,909. Another 300,334 bytes cannot be assigned
confidently by source (prebuilt archives, libc/compiler routines and merged
data); shared crypto and mesh are not counted again as BLE-only.

An isolated checkout of the committed feature sources was built with BT and
BLE provisioning/companion disabled, while retaining factory identity, Settings,
GPS, sensors, Wakaama, Geofence/Event, HaLow station and companion mesh backend.
Because the mesh build entry is normally BLE-gated, the temporary comparison
explicitly retained its sources, protocol entry points and roots, and replaced
BLE delivery/name access with minimal stand-ins. The same two-byte weak Newlib
`_fini` hook was retained. The embedded app-revision string matched the baseline.
This is a size proxy, not a fully operational no-BLE product or a new transport.

The resulting actual BIN/linker usage is **1,037,212 bytes**, saving **106,544
bytes (104.05 KiB, 9.32%)**. Important retained symbols were verified in the ELF.
It still exceeds the existing 679,936-byte slot by **357,276 bytes (348.90 KiB)**,
or 362,140 bytes with the illustrative signing/trailer budgets. Even the
optimistic 724,992-byte repartitioned slot has a 312,220-byte raw deficit.
Therefore removing BLE alone is insufficient for safe internal dual-slot OTA.
The comparison files remain outside the repository; default BLE/mesh sources
and feature configuration were not removed. A future no-BLE product would lose
the present encrypted BLE provisioning/control path and require a deliberately
chosen provisioning alternative; none is implemented by this experiment.

The hardware memory figure also agrees with Nordic's detailed specification
(1524 KiB RRAM, marketed as 1.5 MB):
https://docs.nordicsemi.com/r/bundle/ps_nrf54l15/page/overview.html-features_and_peripherals
An offline zlib level-9 test of the 255,097-byte radio blob produced 255,080
bytes (only 17 bytes saved). This is not a loader implementation; it indicates
that simply recompressing that shipped blob will not recover hundreds of KiB.

Final local validation: actual Object 5/manifest native regression, P-256 package
signature tests, Geofence/Event regression and three GPS tests passed. The
full default nRF54 feature build linked at FLASH 1,145,504 bytes (80.36%) and
RAM 239,096 bytes (91.21%); it still correctly refuses OTA. The enabled ESP32
variant compiled/linked with an ephemeral test public key, positive revision
and rollback enabled, and built a 20,016-byte rollback bootloader binary.
Those were build-only checks, not a production-key release or live OTA test.
The local ignored SDK configuration was restored afterward. No deployment,
flash, reset, eFuse operation, commit or push was performed. The server already
has standard Object 5 metadata and was not modified for a new UI or runtime.
