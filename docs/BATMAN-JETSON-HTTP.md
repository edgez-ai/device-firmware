# Jetson BATMAN HTTP bench

Reference: `edge-device-esp32-internal`, branch `v2`, commit
`476dcdb` (with earlier tested `batman`/`batman2` history). Reuse the common
`edgez-halow-mesh` BATMAN_IV core at `dc2bda7`, compatibility 15, EtherType
0x4305, MTU 1400. No new routing algorithm, tunnel or fragmentation protocol.
The current v2 Internet code uses deterministic /16 transit addressing after
gateway selection; its older documentation still describes DHCP/NAPT.

This explicit diagnostic profile is `ap-mesh-batman-http-dtim10-us915`.
The ordinary AP + Mesh peering profile and default AP-only rollback remain
unchanged. HC33 stays on its existing observer firmware. No credentials or
persistent settings are written by this test.

Jetson prerequisites: matching optional `batman-adv.ko`, BATMAN_IV on `bat0`
with `mesh0` as its sole hard interface, both MTU 1400; gateway advertisement;
isolated 10.84.0.1/16 transit address; DNS on that address; narrowly scoped
forwarding/NAT to the existing eth0 upstream. Do not bridge eth0 or AP wlan0,
change the host default route, flush Docker firewall rules, reload Morse, or
restart the working AP/Mesh service just to install BATMAN.

The nRF profile adds a bounded Ethernet TX queue, raw open Mesh data TX/RX,
and a virtual Zephyr Ethernet interface. Gateway advertisements gate interface
activation. Its test-only gateway IP is explicitly 10.84.0.1; the host suffix
comes from the radio MAC, matching v2's deterministic policy. This is a
single-gateway bench, not a replacement for the reference Alfred directory,
multi-gateway policy or application bridge. A separate thread makes at most
ten DNS/TCP/HTTP attempts, binding TCP to the Mesh transit source address.
Success requires HTTP 200 and `Example Domain` in the received response.

Normal Linux three-address multicast QoS Mesh data is decoded at the adapter
boundary before the common core's canonical four-address parser. The existing
Mesh Control/LLC codec validates lengths and address extensions; only an
authorized direct peer can enter BATMAN processing. Native AP traffic remains
with the native driver. This open bench does not add secure data keys.

Build only through the existing `firmware.yml` workflow with `mesh_probe=true`,
`batman_http=true`, and the exact Mesh source revision. Artifact identity is
`nrf54-ap-mesh-batman-http-<source commit>`. Check the source manifest, checksum,
flash load size 0x15c000 and HEX address ranges before application-only flashing.
Keep the existing 146aa76 peering image available for rollback. No full erase.

Status: implementation/build validation in progress. Jetson-only example.com
HTTP 200 confirms upstream access, not device-through-Mesh connectivity.

The first CI link exceeded the 256 KiB RAM budget by 42,532 bytes. The isolated
HTTP profile bounds native data packet pools to 12 RX/12 TX (command pools stay
separate), reserves two management TX blocks, uses 48 Zephyr RX/TX buffers and
a four-frame output queue. Full-size frame/MTU support remains intact. These
limits apply only to this low-throughput bench; baseline pools stay 32/32.

Initial live test: application readback and preserved settings passed. Jetson
loaded BATMAN 2020.4, IV only. After flashing, nRF initially held only HC33;
Jetson retained an old ESTAB record for nRF. One normal `mesh_peer_remove`
refreshed that peer without restarting either device or enabling recovery
probes. Both sides then peered; nRF received Linux OGMs. Linux still saw no
incoming BATMAN frames. The test TX adapter was using Ethernet DA as Mesh A3
on replicated group frames; use the receiving Mesh STA as A3 and preserve
Ethernet DA/SA in AE=2. This changes only the new Internet bench adapter.
