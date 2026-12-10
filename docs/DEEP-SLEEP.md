# Sleep Object: MCU deep sleep and cold association

Execute **`/31026/0/12`**, with no arguments, to shut down HaLow and put the
MCU into true deep sleep. Existing resource0 still performs its existing
association-preserving WNM sleep. No existing resource IDs change.

Both operations use resource1, Sleep Duration (1..86400 seconds, default60),
and nRF54 uses the **same persisted** resources8..10: IMU mode0 disabled,
1 motion,2 orientation, motion threshold and orientation threshold. No second
IMU policy is introduced. Last Wake Reason resource11 remains0 unknown/none,
1 timer,2 motion,3 orientation,4 ESP USER button. State/result and timing/cycle
resources remain readable/observable; Execute-only resource12 is discoverable
but excluded from whole-instance reads.

The callback validates arguments, wake capability and update busy state, then
returns2.04 without sleeping. The normal Wakaama response is sent before the
step loop's two-second grace period. Pending confirmable transactions drain
for up to ten more seconds. Failure, link loss or an update starting during
that interval cancels the request; Last Result reports a negative errno.
Acceptance confirms scheduling, not measured physical sleep or delivery of the
response across the network. A request must not be used as a factory reset.

## nRF54L15 / current Zephyr4.4 board profile

The actual GRTC driver provides `z_nrf_grtc_wakeup_prepare()` with
`CONFIG_NRF_GRTC_START_SYSCOUNTER` and `CONFIG_POWEROFF`. It programs the existing
Sleep Duration immediately before `sys_poweroff()`. **Do not call
`sys_clock_disable()` after preparing GRTC:** that uninitializes the wake timer.
A build without this wake backend refuses the new Execute (4.05); it never
substitutes a kernel idle/WNM/light sleep.

When IMU mode is enabled, the same `board_imu_wake_arm()` configures the same
latched accelerometer INT1 as WNM (current board P0.02, active high). The terminal backend changes this to
active-high level SENSE for System OFF and rejects an already-active/failed wake
source. This board's active-high polarity is checked; altered/unsupported wiring
is rejected. Motion/orientation thresholds and the sensor supply remain intact.
An event after the final level check can cause an immediate genuine wake reset.

The backend stops Bluetooth if active, pauses the radar UART owner, stops UART
DMA, cleanly shuts down the Morse SDK, suspends SPI and powers off the known
HaLow and external UART peripheral rails. The final IRQ-locked section parks
radio/UART pins and enters System OFF. Only GRTC and the configured IMU INT1 are
used; the normal button is not added as a separate nRF wake policy. Preparation
errors resume suspended buses/owner and request ordinary reconnection.

System OFF wake performs reset. Before normal sensor initialization can clear
the latched IMU line, startup consumes a small dedicated `coldslp/pending`
settings checkpoint and decodes the reset cause/IMU level. A latched IMU wins a
simultaneous timer event. It restores duration/cycle count and Last Wake Reason;
GRTC startup ticks measure checkpoint-to-wake time (including final journal/preparation and early reset latency, excluding later association).
The nRF entry/exit timing fields reset at cold boot. An unrelated software,
pin, debug or power-on reset is not reported as a completed deep-sleep cycle.
The checkpoint contains only sleep bookkeeping and the single accepted CoAP MID/token, no copied credentials. The current single-server profile suppresses that Execute retransmission for300 seconds after wake, even though the connection pointer changed on reset; it does not preserve network/association state.

## ESP32-S3 / HC33 profile

The new path calls `mmwlan_shutdown()` under the existing radio lock, **without
entering WNM**. It parks the bus, holds radio RESET low, and uses
`esp_deep_sleep_start()` with the same duration on the RTC timer and the known
active-low USER button GPIO0 as an alternate EXT1 wake source. A held button or
invalid wake GPIO rejects the request; a new press during preparation aborts
entry. RTC sleep bookkeeping retains cycle/timing information through reset.

HC33's existing Sleep Object has no IMU hardware/backend: resource8 reads0 and
writes to8..10 are rejected. The new operation preserves that limitation,
rather than accepting IMU settings it cannot honor. Adding a different ESP board
with an IMU requires actual RTC-capable pin/polarity/sensor support before
advertising that capability.

## Why waking performs full association

The cold path does not negotiate or save a WNM connection. nRF removes radio
power; ESP holds radio reset through deep sleep. MCU reset discards volatile
network/SDK state. Normal boot reloads radio firmware, then uses the existing
saved SSID/password/country and factory/device identity for scan, SAE/authentication,
association, DHCP and LwM2M registration. No provisioning/configuration namespace
is erased. This differs from resource0's existing WNM/connection recovery path.

OTA/download/write activity gates sleep. nRF radar recovery also remains governed
by the existing updater; this command does not erase flash, clear its journal,
or restart a partially programmed radar application.

## Validation and remaining hardware checks

Native ASan/UBSan tests exercise actual nRF callbacks/platform source and ESP
Execute/step source with mocked kernel/SDK boundaries: deferred response grace,
transaction drain, busy updates, invalid wake capability, shared IMU modes,
shutdown/timer/storage failures, wake decode and no WNM call in the cold path.
Both target builds must compile/link; server model31026 and generated resource
metadata include the new Execute. Existing WNM lifecycle tests remain in place.

No live device sleep, reset, flash, current measurement or over-air reassociation
was performed. The actual GRTC/IMU/EXT1 timing, leakage/current and full fresh
association must be checked on the corresponding nRF MM8108 and ESP HC33 MM6108
boards before production use; these are different targets.

References: [Zephyr Nordic System OFF sample](https://github.com/zephyrproject-rtos/zephyr/blob/main/samples/boards/nordic/system_off/src/main.c),
[Zephyr poweroff API](https://docs.zephyrproject.org/latest/doxygen/html/group__sys__poweroff.html),
[ESP32-S3 sleep modes](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/sleep_modes.html).
