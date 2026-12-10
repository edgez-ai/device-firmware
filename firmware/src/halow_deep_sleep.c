/* SPDX-License-Identifier: Apache-2.0
 * Terminal MCU sleep, deliberately separate from association-preserving WNM.
 */
#include "halow_sleep.h"
#include "imu_wake.h"
#include "hardware_config.h"
#include "halow_sta.h"
#include "radar_app.h"
#include <errno.h>
#include <string.h>
#include <mmwlan.h>
#include <hal/nrf_gpio.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/pm/device.h>
#if defined(CONFIG_BT)
#include <zephyr/bluetooth/bluetooth.h>
#endif
#include <zephyr/settings/settings.h>
#include <zephyr/sys/poweroff.h>
#if defined(CONFIG_NRF_GRTC_START_SYSCOUNTER) && defined(CONFIG_POWEROFF)
#include <zephyr/drivers/timer/nrf_grtc_timer.h>
#include <zephyr/drivers/timer/system_timer.h>
#define HAVE_COLD_TIMER 1
#else
#define HAVE_COLD_TIMER 0
#endif
#define ABS_PIN(node, prop) NRF_GPIO_PIN_MAP(DT_PROP(DT_GPIO_CTLR(node, prop), port), DT_GPIO_PIN(node, prop))
#define RADIO DT_NODELABEL(morse_wifi)
#define PARK_PIN(node, prop, idx) NRF_GPIO_PIN_MAP(DT_PROP(DT_GPIO_CTLR_BY_IDX(node, prop, idx), port), DT_GPIO_PIN_BY_IDX(node, prop, idx)),
static const uint32_t passive_pins[] = {
    DT_FOREACH_PROP_ELEM(DT_PATH(zephyr_user), wnm_park_gpios, PARK_PIN)
};
struct cold_record { uint32_t magic, seconds, cycles, mode; uint64_t ticks; struct halow_sleep_exchange exchange; };
static struct cold_record retained;
static int load(const char *name, size_t n, settings_read_cb read, void *arg)
{
    if (strcmp(name, "pending")) return -ENOENT;
    if (n != sizeof(retained) || read(arg, &retained, n) != (ssize_t)n ||
        retained.magic != 0x434f4c31 || retained.seconds < 1 || retained.seconds > 86400 ||
        retained.mode > IMU_WAKE_ORIENTATION || retained.exchange.valid > 1 || retained.exchange.length > 8) {
        memset(&retained, 0, sizeof(retained)); return -EINVAL;
    }
    return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(cold_sleep_record, "coldslp", NULL, load, NULL, NULL);
void halow_deep_sleep_boot(void)
{
#if HAVE_COLD_TIMER
    uint32_t cause = 0;
    if (settings_load_subtree("coldslp") || !retained.magic) return;
    int rc = hwinfo_get_reset_cause(&cause);
    /* Consume only our own bookkeeping; credentials/config are untouched. */
    (void)settings_delete("coldslp/pending");
    if (rc || !(cause & (RESET_CLOCK | RESET_LOW_POWER_WAKE)) ||
        (cause & (RESET_POR | RESET_PIN | RESET_SOFTWARE | RESET_DEBUG))) return;
    int reason = 1; /* GRTC, unless the same latched IMU interrupt wins. */
#if defined(CONFIG_EZ_DEV54_IMU_WAKE)
    if (retained.mode) {
        const struct gpio_dt_spec irq = GPIO_DT_SPEC_GET(DT_ALIAS(imu0), irq_gpios);
        if (!gpio_pin_configure_dt(&irq, GPIO_INPUT) && gpio_pin_get_dt(&irq) > 0)
            reason = retained.mode == IMU_WAKE_MOTION ? 2 : 3;
    }
#endif
    uint64_t ticks = z_nrf_grtc_timer_startup_value_get();
    int64_t elapsed = ticks >= retained.ticks ?
        (ticks - retained.ticks) * 1000 / CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC : 0;
    halow_sleep_cold_woke(retained.seconds, retained.cycles, reason, elapsed);
    halow_sleep_exchange_restore(&retained.exchange);
#endif
}
int halow_deep_sleep_validate(uint32_t seconds)
{
    if (!HAVE_COLD_TIMER) return -ENOTSUP;
    if (seconds < 1 || seconds > 86400) return -EINVAL;
    if (hardware_config_pending()) return -EBUSY;
#if defined(CONFIG_EZ_DEV54_IMU_WAKE)
    struct imu_wake_config c = imu_wake_config_get();
    if (c.mode) {
        const struct gpio_dt_spec irq = GPIO_DT_SPEC_GET(DT_ALIAS(imu0), irq_gpios);
        if (!gpio_is_ready_dt(&irq) || (irq.dt_flags & GPIO_ACTIVE_LOW)) return -ENOTSUP;
    }
#endif
    return 0;
}
int halow_deep_sleep_enter(uint32_t seconds, uint32_t cycles)
{
#if HAVE_COLD_TIMER
    int rc = halow_deep_sleep_validate(seconds);
    if (rc) return rc;
    const struct device *uart = DEVICE_DT_GET(DT_NODELABEL(uart22));
    const struct device *spi = DEVICE_DT_GET(DT_BUS(RADIO));
    bool held = false, uart_suspended = false, spi_suspended = false, radio_touched = false;
    bool bluetooth_stopped = false;
#if defined(CONFIG_BT)
    if (bt_is_ready()) {
        rc = bt_disable();
        if (rc) return rc;
        bluetooth_stopped = true;
    }
#endif
    struct imu_wake_config config = {0};
#if defined(CONFIG_EZ_DEV54_IMU_WAKE)
    config = imu_wake_config_get();
    if (config.mode && (rc = board_imu_wake_system_off())) goto fail;
#endif
    /* Wait for the radar owner to leave its read loop. Other UART personalities
     * are driven by this same Wakaama thread; stop DMA before terminal shutdown. */
    if (hardware_mode_get() == HARDWARE_RADAR) {
        rc = radar_app_update_acquire();
        held = true;
        if (rc) goto fail;
    }
    if (device_is_ready(uart)) {
        (void)uart_rx_disable(uart);
        (void)uart_tx_abort(uart);
        rc = pm_device_action_run(uart, PM_DEVICE_ACTION_SUSPEND);
        if (rc && rc != -EALREADY) goto fail;
        uart_suspended = rc == 0;
    }
    /* No WNM call/backup: shutdown destroys live host MAC/authentication state. */
    radio_touched = true;
    rc = mmwlan_shutdown();
    if (rc != MMWLAN_SUCCESS) { rc = -EIO; goto fail; }
    rc = pm_device_action_run(spi, PM_DEVICE_ACTION_SUSPEND);
    if (rc && rc != -EALREADY) goto fail;
    spi_suspended = rc == 0;
    struct cold_record record = { .magic = 0x434f4c31, .seconds = seconds,
        .cycles = cycles, .mode = config.mode, .ticks = z_nrf_grtc_timer_read() };
    halow_sleep_exchange_save(&record.exchange);
    rc = settings_save_one("coldslp/pending", &record, sizeof(record));
    if (rc) goto fail;
    rc = hwinfo_clear_reset_cause();
    if (rc) goto fail;
    /* This API disables normal compare channels: NOTHING may sleep/yield after
     * success. Do not call sys_clock_disable(), which would destroy this wake. */
    rc = z_nrf_grtc_wakeup_prepare((uint64_t)seconds * 1000000);
    if (rc) {
        /* Late driver failure may have removed the kernel compare. Restore
         * its next tick before returning to an ordinary running system. */
        sys_clock_set_timeout(1, false);
        goto fail;
    }
    (void)irq_lock();
    /* Power-cycle both radio and UART peripheral. No retained radio association
     * can survive; normal boot reloads firmware and saved station credentials. */
    nrf_gpio_pin_clear(ABS_PIN(DT_NODELABEL(halow_power), enable_gpios));
    nrf_gpio_cfg_output(ABS_PIN(DT_NODELABEL(halow_power), enable_gpios));
    nrf_gpio_pin_clear(ABS_PIN(DT_PATH(zephyr_user), radar_power_gpios));
    nrf_gpio_cfg_output(ABS_PIN(DT_PATH(zephyr_user), radar_power_gpios));
    nrf_gpio_cfg_default(ABS_PIN(RADIO, resetn_gpios));
    nrf_gpio_cfg_default(ABS_PIN(RADIO, wakeup_gpios));
    nrf_gpio_cfg_default(ABS_PIN(DT_BUS(RADIO), cs_gpios));
    for (unsigned i = 0; i < ARRAY_SIZE(passive_pins); ++i) nrf_gpio_cfg_default(passive_pins[i]);
    nrf_gpio_cfg_default(NRF_GPIO_PIN_MAP(1, 11));
    nrf_gpio_cfg_default(NRF_GPIO_PIN_MAP(1, 12));
    /* Only GRTC + explicitly configured shared IMU wake, not stale button/RX
     * SENSE from normal drivers. Leave IMU INT1 SENSE active if enabled. */
    nrf_gpio_cfg_sense_set(ABS_PIN(DT_ALIAS(sw0), gpios), NRF_GPIO_PIN_NOSENSE);
    sys_poweroff();
    CODE_UNREACHABLE;
fail:
    (void)settings_delete("coldslp/pending");
    if (spi_suspended) (void)pm_device_action_run(spi, PM_DEVICE_ACTION_RESUME);
    if (uart_suspended) (void)pm_device_action_run(uart, PM_DEVICE_ACTION_RESUME);
    if (held) radar_app_update_hold(false);
#if defined(CONFIG_BT)
    if (bluetooth_stopped) (void)bt_enable(NULL);
#else
    (void)bluetooth_stopped;
#endif
    if (radio_touched) (void)halow_sta_reconnect();
    return rc;
#else
    (void)seconds; (void)cycles;
    return -ENOTSUP;
#endif
}
