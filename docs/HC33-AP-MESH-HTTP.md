# HC33 STA through nRF AP and Mesh/BATMAN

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

The HTTP probe first requests `/` as a control, then the exact supplied URL
`http://example.com/http://example.com/`, whose path is `/http://example.com/`.
The server may return a non-200 status for that path; report the actual status
separately from transport success. Packet capture must confirm HC33's source
10.84.0.2, DNS, HTTP Host and request path through Jetson. AP association,
Mesh peering or a host-local HTTP result alone does not pass this test.

Status: building the separate paired test profiles; not yet deployed/tested.
