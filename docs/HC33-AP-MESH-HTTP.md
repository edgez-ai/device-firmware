# HC33 STA through nRF AP and Mesh/BATMAN

## Instrumented relay and peer recovery

Relay build `d75424c` records the CMD53 write phase, HAL return code, response
data and YAPS queue on write failure. On a chip STOP interrupt it prints the
last four Beacon transport submissions. The length includes the transport
delimiter. A successful write records host submission only. The firmware
was built in [Actions 48880643447](https://github.com/edgez-ai/device-firmware/actions/runs/48880643447),
verified against its manifest and programmed with full application readback
and a matching settings/factory reference. SPI remained at 32 MHz.

On the first boot HC33 received HTTP 200 (931 bytes) through the relay. The
RTT reader briefly disconnected and resumed passively. On the second nRF
startup HC33 again received 40 DTIM10 Beacons but its gateway pings and DNS
attempts failed. nRF repeatedly reported zero established Mesh peers. Jetson
reported ESTAB for nRF while its last BATMAN originator packet was already
68.828 seconds old. Clearing only that peer with the supplicant's
`mesh_peer_remove` command produced a fresh nRF peer and gateway selection.
Jetson then reported a 0.940-second originator age. Repeating the HC33 reboot
and HTTP probe returned 200 and 931 bytes on the first attempt.

This isolates a stale Jetson peer session in the second run. Neither capture
recorded the MM8108 STOP/assert seen in earlier boots. The diagnostic image
was left on the working relay for the next occurrence. Raw captures are in
the ignored `artifacts/hc33-ap-relay-20261211/radio-trace-d75424c` directory.

## First-fault RTT capture

The original relay image already has RTT debug enabled for the Morse command,
interface and Beacon paths. A fresh 35-second capture on `0fb8dab` showed AP
enable, Mesh startup, a fresh Jetson peer and BATMAN gateway selection. Three
BATMAN OGMs arrived before the failure. This is the same setup that previously
passed a real HTTP request from HC33 after a manual Jetson peer refresh.

At radio uptime 13.555 s, the MM8108 host driver reported a failed write to
YAPS queue 2. In the pinned SDK this is the Beacon transmit queue, and
`-32768` is the generic `MORSE_FAILED` result. At 14.000 s the driver logged
the firmware assert `ab99326e11:384 (hart:2)`, then TX paused, commands timed
out and Beacon generation failed. The write error was the first recorded
transport failure in this boot. The firmware may already have faulted before
the host logged the assertion, so this ordering does not establish a trigger.

HC33's subsequent reboot scanned the configured AP channel three times
without seeing the nRF AP and never reached association or HTTP. Only RTT
capture and board resets were used. The existing settings/factory reference
matched. Raw evidence is in `reboot-check/nrf-debug-first-fault.log` and
`debug-http-retest/hc33-sta-http.log` under the local bench artifact folder.

## Relay and SPI comparison

The earlier `54a63a2` image, which has BATMAN but lacks the HC33 Ethernet
bridge, established a Jetson Mesh peer and selected the BATMAN gateway.
Its DNS request failed and the MM8108 reported `ab99326e11:384 (hart:2)`
at 13.451 seconds. The 32 MHz `0fb8dab` relay image was then restored.
Both bridge ports attached and Mesh briefly started before the same
assertion at 4.800 seconds, before peering. Both application images passed
full readback and the settings/factory reference matched after each run.
The failure therefore reproduces independently of the HC33 bridge.

The 8 MHz relay control `52f67ec` was built in
[Actions 48872217784](https://github.com/edgez-ai/device-firmware/actions/runs/48872217784).
The Mesh tests passed, the artifact source manifest and checksums matched,
and the ELF's SPI configuration read back 8 MHz versus 32 MHz in `0fb8dab`.
The host source change was confined to the test device-tree overlay.
The radio again started Mesh, selected the BATMAN gateway and asserted
`ab99326e11:384 (hart:2)` at 7.365 seconds. This clock change did not prevent
the failure. The pinned SDK's `bcf_boardtype_0804.mbin` and
`bcf_mf15457.mbin` were also byte-identical, so switching between those file
names would use the same calibration data.

All three tests reported chip firmware `rel_mm8108_2_0_0_2026_Apr_21`.
For vendor diagnosis, the first radio assert is the primary event. The
later command timeouts follow the SDK's recovery handler refusing an active
AP restart. The underlying assertion condition is still unknown. Raw RTT
for the comparison is retained under the local `reboot-check` and
`spi-control` directories. The original `0fb8dab` relay was restored with
full readback and matching settings/factory. Final RTT still reported
repeated Beacon generation failures. Jetson's Mesh remained COMPLETED and
its BATMAN server was active. The HC33 end-to-end HTTP test remains failed.

## J-Link and cold-start follow-up — not recovered

J-Link 607000398 became available again. With J-Link 9.30a, the target was
identified as nRF54L15 (CPUID 0x411fd210). Every programmed byte of the
deployed 0fb8dab relay application matched its original HEX. Existing
settings/factory reference comparisons also passed; no application flash,
full erase, recover or new device-data backup was performed in this check.

The newly observed startup failure is a HaLow firmware assertion,
`ab99326e11:384 (hart:2)`, followed by blocked TX/command timeouts and Mesh
startup or teardown failure (`-3`, driver error 6). Several attempts failed
before Mesh started; others briefly started Mesh before the assertion.
This is a later startup failure, and does not by itself establish the cause
of the earlier running-but-stalled BATMAN forwarding state.

Bounded controls reproduced the assertion with the BATMAN helper stopped,
with HC33 held in ROM, and finally with Jetson's Mesh network disabled as
well (Jetson AP remained enabled). In the last control there were no Mesh
neighbors; software Beacon TX initially completed before the assertion at
approximately 7.932 seconds of radio uptime. The user also confirmed a full
physical power disconnect/reconnect of nRF + HaLow; this did not restore
working Mesh forwarding. These controls do not isolate a single root cause,
but show that active HC33 traffic, BATMAN traffic or Jetson Mesh traffic
alone is not required for the startup failure. GPIO rail voltage was not
measured, so GPIO cycling is not treated as proof of physical cold power.

The MCU itself remained responsive: the system tick advanced, fault status
registers were clear, and its main thread was in the post-Mesh-error status
loop. The library RTT reader returned empty despite a full target RTT ring;
reading and consuming that ring directly recovered the pending diagnostics.
An empty library RTT read therefore did not prove that boot had stalled.

Restoring Jetson's Mesh network through enable/select/reconnect commands
did not return mesh0 from managed mode to Mesh operation. A normal restart
of the existing gateway container restored it, without a host reboot or
driver reload. Final checks: mesh0 is a Mesh point, EZ-MESH-TEST,
914.5 MHz / 1 MHz, supplicant COMPLETED; wlan0 is ENABLED with DTIM period
10. The existing BATMAN helper is running again at 10.84.0.1/16, gateway
server 10/10 Mbit. Jetson's own `http://example.com/` returned HTTP 200.
There are no established Mesh peers. HC33 was released from ROM back into
its unchanged STA application; nRF remains in the failed radio state.
Configured AP state is not evidence that nRF is transmitting valid Beacons.

The end-to-end HC33 HTTP recheck remains **failed**, not recovered by the
cold start. Further work must isolate the MM firmware/driver startup assert
and then repeat the exact HC33 reboot/HTTP test. No speculative radio fix or
replacement firmware was deployed. Bounded logs and read-only image/CPU
checks remain local in artifacts/hc33-ap-relay-20261211/reboot-check.

## Latest recheck — HC33 reboot: HTTP failed

Only HC33 was rebooted; neither nRF nor Jetson was reset, reflashed or given
a manual peer refresh. HC33 automatically reassociated to the expected nRF
AP BSSID at approximately 4.656 seconds uptime, and all 40 connected Beacon
samples again reported DTIM period 10. However, the initial ping received no
replies and five DNS attempts returned error 202; no HTTP response followed.
This supersedes any assumption that the earlier successful run establishes
restart reliability. The historical successful HTTP capture remains valid.

The Jetson capture showed its outgoing BATMAN OGMs but no incoming BATMAN
frames from nRF during the bounded observation. Its last-seen nRF OGM was
already about 32 seconds old before the HC33 reset and continued aging.
A separate ping to nRF's own 10.84.91.182 also failed (0/4), while Jetson's
own example.com request returned HTTP 200 and its 10.84.0.1 DNS service
returned a successful A-record response. The failure is therefore not
limited to HC33's AP reassociation or the gateway WAN/DNS service; its exact
cause is not yet established.

At the user's request, the live HaLow web UI at
http://192.168.12.136:8088/#/halow was checked and refreshed. It showed one
nRF peer (50:37:cd:f3:5b:b6), ESTAB, authorized/authenticated/associated,
about -6 dBm, with fresh snapshots and increasing received frame counters.
This is radio/management-state evidence, not proof of working BATMAN/IP
forwarding. Jetson's own AP having zero stations is expected: HC33 attaches
to the nRF AP in this scenario, not Jetson's AP.

J-Link 607000398 was absent from USB enumeration; the user confirmed it is
not connected and requested web checks instead. No internal nRF RAM/RTT
inspection was possible, and no recovery action was performed that could
hide the failure. Reboot UART logs and bounded gateway packet evidence are
kept locally under artifacts/hc33-ap-relay-20261211/reboot-check and Jetson's
hc33-reboot-evidence directory. The web UI alone cannot identify the internal
nRF data-path fault. This recheck does not claim end-to-end recovery.

## Verified result — 2026-12-11

**Passed:** HC33 fetched only `http://example.com/` through its nRF AP link,
nRF's Ethernet bridge and BATMAN_IV/Mesh, then Jetson eth0 NAT. The client
logged HTTP 200, 931 response bytes, and `Example Domain` present. Captured
TCP payload independently confirms `GET / HTTP/1.1`, Host example.com,
source 10.84.0.2 and the same complete 931-byte HTTP 200 response.
No repeated-path request was sent.

HC33's native STA MAC is 02:00:45:a4:5a:2c, and its associated AP BSSID was
52:37:cd:f3:5b:b6 (nRF). All 40 received connected-AP Beacon samples had
DTIM period 10, with count cycling independently. Jetson's only Mesh peer
was nRF 50:37:cd:f3:5b:b6, ESTAB with zero reported TX failures; HC33 was
not a direct Jetson Mesh peer. The BATMAN global translation table mapped
client 02:00:45:a4:5a:2c through originator 50:37:cd:f3:5b:b6. The mesh0
capture verifies both the outer nRF Ethernet source and inner HC33 source.
The nRF-local HTTP thread is disabled in this relay profile.

Initial HC33-to-gateway ping was **7/8**, so startup was not loss-free.
A subsequent Jetson bat0-to-HC33 ping was **8/8**, no loss, RTT min/average/max
30.705/34.764/41.645 ms. HTTP succeeded on its first attempt. nRF had one
established Mesh peer, native AP client status 3, bridge data counters
increasing, no radio restarts and no bridge input/output queue drops.
One MPM Confirm TX failed during initial peering and its retry completed;
the cumulative nRF TX-failure count stayed at one afterward.

## Tested images and deployment

| Component | Exact source / evidence |
| --- | --- |
| nRF AP/Mesh relay | `0fb8dab2be1e363ccc7e9bbbbd0407d93ef8da88` |
| nRF CI | https://github.com/edgez-ai/device-firmware/actions/runs/48835659673 |
| HC33 STA HTTP | `ce53e28ab6feddc1dd2babe0f482caf5a958683f` |
| HC33 CI | https://github.com/edgez-ai/device-firmware/actions/runs/48836262518 |
| Mesh core | `dc2bda79f5acab2cfaeb0dfb948a69c0c4bfdd64` |
| Jetson gateway | Existing matched BATMAN 2020.4 / BATMAN_IV test service; see [gateway report](BATMAN-JETSON-HTTP.md) |

Both images were built only in GitHub Actions, checksums/manifests verified,
and written only to their application regions. nRF programmed bytes ended
at 0x10c94c; every byte read back correctly. Its existing 40 KiB
settings/factory reference matched before/after flashing and after the live
test. HC33's 1,266,768-byte app at 0x10000 verified, as did the existing
64 KiB system/NVS and 256 KiB data/factory references before and after the
write. No full erase/recover or new device-data backup was performed.

HC33 was held in its bootloader while nRF's new radio lifetime started, then
booted into STA-only mode. A single normal refresh cleared Jetson's stale
nRF peer after flashing; automatic recovery probes stayed off. This does
not qualify unattended reboot recovery. The successful AP/Mesh relay and
HC33 STA images are left running with the existing temporary Jetson gateway.
A later source-only diagnostic string cleanup removes the obsolete
“forwarding unavailable” message; it does not change these tested images.

## Configuration and reproduction

Requested path: HC33 native STA → nRF54 AP → transparent Ethernet bridge →
nRF BATMAN_IV/Mesh → Jetson bat0 → eth0 NAT → example.com.

This isolated bench uses Zephyr's Ethernet bridge, not a second NAT or a
private relay protocol. HC33 uses static 10.84.0.2/16, gateway and DNS
10.84.0.1. The native STA connects only to EZ-AP-MESH-TEST on channel 25.
HC33 does not run Mesh or BATMAN in this scenario. The existing Jetson
10.84/16 gateway rules cover this client without a new return route.

The nRF bridge connects only its native AP and virtual BATMAN Ethernet
interface. Both adapters expose software Ethernet promiscuity: native AP
already receives ToDS traffic from associated clients, and BATMAN supplies
decapsulated Ethernet frames. This does not enable radio monitor mode.
The ordinary AP/Mesh and previous local HTTP profiles remain separate.
The relay profile disables nRF's own HTTP test so the request source is HC33.

GitHub Actions only: firmware.yml `mesh_probe=true`, `batman_http=true`,
`ap_relay=true`; esp32.yml `sta_http=true`. Source manifest/checksum verification
and application-only flashing must preserve factory/settings/NVS. No full erase
or new device-data backup. Existing known-good images remain available.

The HTTP probe requests only `http://example.com/`, as corrected by the user.
It checks the associated BSSID against nRF AP 52:37:cd:f3:5b:b6 before HTTP.
Packet capture must confirm HC33's source 10.84.0.2, DNS, HTTP Host and `/`
request path through Jetson. AP association, Mesh peering or a host-local HTTP
result alone does not pass this test.

This is a bounded, single-client, open-Mesh functional test with static IP
configuration. DHCP, secure data, full-MTU/throughput, multi-hop/failover and
persistent gateway startup are not qualified here. The original profiles
and known-good images remain available. Raw UART/RTT logs, small PCAPs and
build artifacts remain local under ignored artifacts/hc33-ap-relay-20261211.
The packet observer was stopped after evidence collection.
