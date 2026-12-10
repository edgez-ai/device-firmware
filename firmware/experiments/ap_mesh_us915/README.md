# AP-only US915 / DTIM10 observer

This standalone profile preserves the documented pre-UDP AP behavior: open
SSID `EZ-AP-MESH-TEST`, US channel 25 (914.5 MHz), 1 MHz bandwidth, 100-TU
Beacon interval and DTIM period 10 in the default environment. Use only under
the previously authorized permitted/shielded test conditions.

```sh
pio run -d firmware/experiments/ap_mesh_us915
```

The default is `ap-only-dtim10-us915`. `ap-only-us915` is the same AP-only
application with the SDK default DTIM. Neither environment starts a Mesh VIF,
Mesh runtime, UDP receiver, traffic workload or static test IP setup. The old
`ap-mesh-us915` and `ap-dtim10-udp-power-us915` environments were withdrawn.
The directory name is retained for compatibility with local artifact paths.

The application enables the native AP and reports normalized AP timing plus
best-effort local beacon queue state. Local AP enable/query success or queued
beacons are not proof of actual over-the-air transmission. HC33 must observe
and associate, then parse actual received TIM IEs to confirm DTIM10.

Targeted native driver DEBUG/RTT diagnostics remain enabled, as in the
pre-UDP AP observer. Generated source copies expose AP timing/beacon counters;
shared SDK/submodule sources are unchanged. No editable Mesh source checkout
or protected Mesh archive is needed by this profile. Factory/settings, external
UART and production firmware features are not changed by building it.

The 2026-12-10 device rollback to an older verified AP-only image still showed
a radio firmware assertion and disabled beaconing. This code restoration is a
separate operation and does not establish that the board/AP air state recovered.
No device is programmed by the build command.

Exact restoration limits, evidence and preserved checkpoints are documented in
[AP-only source restoration](../../../docs/AP-ONLY-RESTORE.md).
