# HC33 AP association / received-Beacon observer

This standalone ESP32-S3 profile observes the native HaLow AP
`EZ-AP-MESH-TEST` in the US regulatory domain. It initializes the existing NVS
without erasing it, scans, associates, then observes up to 40 actual received
Beacons from the associated AP. Bluetooth and client power save remain disabled
in the existing profile. Use only under the previously authorized test conditions.

The read-only observer runs after the native SDK has checked the Beacon BSSID
and removed optional S1G header fields. It parses TIM IE 5 and reports received
DTIM count/period plus host arrival timing. Period 10 is distinct from the
modulo-10 count. A scan frame without TIM does not confirm the received period.

After association the application returns from `app_main`; the SDK callbacks
continue receiving. It contains no `power` command loop, custom UART parser,
UDP sender, static test address or application traffic workload. Ordinary native
DHCP/ARP behavior is not a custom workload and is not an IP-delivery test.
This observer does not perform Mesh peering or forwarding.

Build locally with the existing SDK/toolchain:

```sh
pio run -d firmware/experiments/hc33_ap_mesh_probe -e hc33-probe
```

The known macOS PlatformIO SCons `FortranCommon` packaging error may require
using its generated Ninja target `hc33_ap_mesh_probe.elf`, with the same
`IDF_PATH`, compiler PATH and Python environment. Convert the linked ELF to an
ESP32-S3 application image with the installed esptool and the existing DIO /
80 MHz / 16 MiB image settings. Physical Flash was read as 16 MiB; do not infer
capacity from the old bootloader's 8 MiB banner.

No build command programs the device. Any separately authorized repair must
confirm chip identity, back up data and write only the existing application
slot (`ota_0` previously verified at `0x10000`, size `0x300000`), without changing
bootloader, partition table, OTA-selection, NVS, factory or device-data areas.

In the initial historical pre-UDP test, 40 connected Beacon samples advertised
period 10 with correct countdown, and association passed. Those are historical
results. The most recent board test after AP-only device rollback did not see
the AP; current air reception remains unverified. See
[restoration evidence](../../../docs/AP-ONLY-RESTORE.md).
