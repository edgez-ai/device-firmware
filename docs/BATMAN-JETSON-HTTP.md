# Jetson BATMAN HTTP bench

## Verified result — 2026-12-11

The nRF54L15 fetched `http://example.com/` through its HaLow Mesh link,
BATMAN_IV and Jetson1's eth0 Internet gateway. The MCU logged **HTTP 200**,
**931 response bytes**, and **Example Domain** present. DNS resolved through
10.84.0.1. TCP explicitly bound to the nRF Mesh address **10.84.91.182**;
Jetson's bat0 packet capture shows the DNS exchange and TCP/HTTP traffic to
172.66.147.243:80. The scoped NAT rule counted the connection. A Jetson-local
HTTP request was only an upstream prerequisite, not this end-to-end result.

The first DNS attempt was canceled during initial route/ARP convergence;
the bounded automatic second attempt resolved DNS and completed HTTP. This
is a one-hop, small-response test, not a throughput, multi-hop, full-MTU,
secure-Mesh, failover or reboot-recovery qualification.

## Existing implementation reused

- `edge-device-esp32-internal`, branch **v2**, commit **476dcdb**, with earlier
  tested `batman`/`batman2` history: `docs/openmanet-internet.md` and
  `main/src/platform/esp32/openmanet_internet.c`.
- `edgez-halow-mesh` source **dc2bda79f5acab2cfaeb0dfb948a69c0c4bfdd64**:
  the existing BATMAN_IV core and Mesh frame/control/MSDU codecs.
- Wire format: BATMAN_IV, compatibility 15, EtherType 0x4305, MTU 1400.
  No new routing algorithm, private tunnel or fragmentation protocol.
- The current v2 code uses deterministic /16 transit addressing after gateway
  selection; its older Internet document describes DHCP/NAPT. This isolated
  single-gateway bench uses Jetson 10.84.0.1 and the same MAC-derived host
  suffix policy. It does not replace Alfred discovery or multi-gateway policy.

## Exact tested builds

| Component | Identity |
| --- | --- |
| nRF application | `54a63a2f4e18d547730cd38ca018d5160805fced` |
| Firmware CI | https://github.com/edgez-ai/device-firmware/actions/runs/48802149702 |
| nRF HEX SHA256 | `6b0ef8eb82e7171b37123e3a7677cb1062e2961d71b2a858e8805fd99e95fee6` |
| Gateway image source | `bc802d562b209745b9197a239106ac077ee95419` |
| Gateway CI | https://github.com/edgez-ai/openwrt-firmware/actions/runs/48798323702 |
| Gateway test image | `sha256:505b304d656808d956c04085ce0ce8878a584615959ce7261704dad7aee8d80f` |
| BATMAN kernel module SHA256 | `7dc0a46b1fcd9136bcb3f7592f70c922be87a526c04ce6034a2b6155d25959e7` |
| Kernel / module | NVIDIA 5.10.192-tegra, L4T 35.5.0 / BATMAN 2020.4, IV only |
| Gateway helper | openwrt-firmware `3d48c48`, `jetson/docker/batman-http-bench.sh` |

Firmware and native C tests were built in GitHub Actions only. Seven existing
Mesh/BATMAN/frame-codec tests passed with ASan/UBSan. Gateway CI build/smoke
checks passed; local Python validation passed 60 tests (7 environment skips).
The test image's HEX records end at **0x10c4e4**, below settings at 0x15c000.
Every programmed byte was read back and matched. The existing 40 KiB
settings/factory reference matched before and after flashing and after the
live test. No full erase, recover or new device-data backup was performed.

## Changes needed for this target

The ordinary nRF AP + Mesh profile previously supported management/peering
only. The separate `ap-mesh-batman-http-dtim10-us915` profile adds raw open
Mesh data TX/RX, a bounded Ethernet output queue, a third IPv4 interface,
DNS/TCP and at most ten HTTP attempts. TCP is bound to the Mesh source IP;
the HTTP thread exits after a successful response. BATMAN/peering continue.
The ordinary AP + Mesh profile and default AP-only rollback remain unchanged.

The first link exceeded the 256 KiB RAM budget. Only the HTTP bench bounds
native data pools to 12 RX/12 TX, reserves two management TX blocks, uses 48
Zephyr RX/TX buffers and a four-frame output queue. Command pools remain
separate. Full-size frame/MTU support remains; baseline pools stay 32/32.
The resulting image fits at about 231 KiB RAM. CI explicitly checks that
three IPv4 interface slots and TCP are enabled.

Linux multicast uses a three-address QoS Mesh header. The adapter decodes it
before the common core's canonical four-address parser, using the existing
Mesh Control/LLC codec and authorized-peer gate. Replicated unicast frames
must set Mesh A3 to the receiving Mesh STA; original Ethernet DA/SA stay in
AE=2. Using the Ethernet broadcast DA as A3 caused Linux to drop those frames
before BATMAN, despite successful radio TX completions. After correcting A3,
Jetson learned nRF as a BATMAN originator (TQ 245 at final check), and DNS/HTTP
worked. See upstream Linux v5.10 `net/mac80211/rx.c`,
`ieee80211_rx_h_mesh_fwding()`:
https://github.com/torvalds/linux/blob/v5.10/net/mac80211/rx.c#L2825

## Live coexistence and remaining boundary

Jetson's original AP/Mesh gateway container remained on image
`46db9eba160ea62d459c419866f86888114f52e8cdc5e0dbd6fcf91d85a54578`,
started 13:15:41 UTC; it was not restarted. Its default eth0 route remained
via 192.168.12.1. The original `edgez-mm8108:jetpack5` tag was restored to
that baseline image after loading the separate test image.

Both Jetson Mesh peers (nRF and HC33) were ESTAB with zero reported TX failures.
The corrected nRF image held two established peers, AP enabled, zero radio
restarts and zero TX failures during the successful HTTP observation.
HC33 firmware was unchanged. In the final 40-second interval it received
**391 nRF AP Beacons, all DTIM period 10** (41125 to 41516), plus
**391 Jetson Mesh Beacons** (42701 to 43092). Both peers stayed established;
transitions stayed 32, failures/restarts/TX failures/queue drops stayed zero.

**Stale peer state after flashing is unresolved.** nRF initially held only
HC33 while Jetson retained its old nRF ESTAB record. One normal
`mesh_peer_remove 50:37:cd:f3:5b:b6` per deployment allowed automatic fresh
MPM exchange and restored the link. Recovery probes remained disabled.
This test does not claim unattended reboot recovery.

## Reproduction and current runtime

Build `firmware.yml` with `mesh_probe=true`, `batman_http=true`, and the exact
Mesh source revision above. The artifact is
`nrf54-ap-mesh-batman-http-<source commit>`. Check its source manifest,
checksums, three-interface config and HEX ranges before application-only
flashing. Keep the existing 146aa76 peering image available for rollback.

The gateway workflow's opt-in JetPack 5 `mesh=true`, `batman=true`,
`publish=false` build bundles the matched module separately from the radio
updater. Load only BATMAN/libcrc32c; do not reload Morse/mac80211. Use the
scoped helper in a host-network container with NET_ADMIN and
`BATMAN_TEST_DNS=192.168.12.1`. It creates bat0 on mesh0 only, MTU 1400,
10.84.0.1/16, gateway advertisements, DNS and scoped legacy iptables NAT to
eth0. It does not bridge eth0 or AP wlan0, change the default route, flush
Docker rules, or add a competing DHCP server.

The successful nRF test image and temporary **edgez-batman-bench** container
are left running. The helper cleans up only its own interface/rules when
stopped. This gateway test is **not configured for automatic host boot**;
production persistence is a separate change. Original AP/Mesh recovery
probes remain off. Raw RTT/UART logs, PCAPs and artifacts stay local/ignored.
