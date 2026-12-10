/* SPDX-License-Identifier: Apache-2.0
 * EdgeZ carrier LSM6DS3TR-C and switched 100k/100k battery divider.
 * IMU VDD/VDDIO are wired to 3.3 V: ODR=0 is power-down, not a rail cut.
 */
#include "sensors_hw.h"
#include "prov_motion.h"
#include "factory_data.h"
#if defined(CONFIG_EZ_DEV54_IMU_WAKE)
#include "imu_wake.h"
#include <zephyr/sys/atomic.h>
#endif
#include <hal/nrf_gpio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/kernel.h>
#include <zephyr/pm/device.h>
#include <zephyr/sys/byteorder.h>
#include <hal/nrf_saadc.h>

static const struct i2c_dt_spec imu = I2C_DT_SPEC_GET(DT_ALIAS(imu0));
static const struct adc_dt_spec battery = ADC_DT_SPEC_GET(DT_PATH(zephyr_user));
static const struct gpio_dt_spec battery_en =
	GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), battery_enable_gpios);
static const struct gpio_dt_spec battery_pin =
	GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), battery_input_gpios);
static const struct gpio_dt_spec imu_irq = GPIO_DT_SPEC_GET(DT_ALIAS(imu0), irq_gpios);
PINCTRL_DT_DEV_CONFIG_DECLARE(DT_NODELABEL(i2c30));
static const struct pinctrl_dev_config *const imu_pins =
	PINCTRL_DT_DEV_CONFIG_GET(DT_NODELABEL(i2c30));
static unsigned int observed_mask, hardware_mask;
static bool initialized;
#if defined(CONFIG_EZ_DEV54_PROV_MOTION_SLEEP)
static bool prov_orientation_event;
#endif
static volatile int last_imu_error, last_voltage_error;

int board_sensors_error(void) { return last_imu_error ? last_imu_error : last_voltage_error; }

static int pm_action(const struct device *dev, enum pm_device_action action)
{
	int rc = pm_device_action_run(dev, action);
	return rc == -EALREADY ? 0 : rc;
}
static int bus_start(void)
{
	if (!device_is_ready(imu.bus)) {
		int rc = device_init(imu.bus);
		if (rc) return rc;
	}
	return pm_action(imu.bus, PM_DEVICE_ACTION_RESUME);
}
static int bus_stop(void)
{
	int rc = device_is_ready(imu.bus) ? pm_action(imu.bus, PM_DEVICE_ACTION_SUSPEND) : 0;
	int pins = pinctrl_apply_state(imu_pins, PINCTRL_STATE_SLEEP);
	return rc ? rc : pins;
}
static int write_reg(uint8_t reg, uint8_t value)
{
	return i2c_reg_write_byte_dt(&imu, reg, value);
}
static int set_odr(unsigned int mask)
{
	/* Always attempt BOTH writes, including shutdown after a failed read. */
	int accel = write_reg(0x10, (mask & EZ_IMU_ACCEL) ? 0x10 : 0);
	int gyro = write_reg(0x11, (mask & EZ_IMU_GYRO) ? 0x12 : 0);
	if (!accel && !gyro) hardware_mask = mask;
	return accel ? accel : gyro;
}
static int configure_imu(void)
{
	uint8_t who;
	int rc = write_reg(0x01, 0); /* main register bank */
	if (!rc) rc = i2c_reg_read_byte_dt(&imu, 0x0f, &who);
	if (!rc && who != 0x6a) rc = -ENODEV;
	if (!rc) rc = write_reg(0x17, 0); /* reset optional posture filtering */
	if (!rc) rc = write_reg(0x12, 0x44); /* BDU + register auto-increment */
	if (!rc) rc = write_reg(0x0a, 0); /* FIFO bypass */
	if (!rc) rc = write_reg(0x0d, 0); /* INT1 off */
	if (!rc) rc = write_reg(0x0e, 0); /* INT2 off */
	if (!rc) rc = write_reg(0x19, 0); /* embedded functions off */
	if (!rc) rc = write_reg(0x58, 0); /* disable latched motion wake */
	if (!rc) rc = write_reg(0x5e, 0); /* MD1_CFG */
	if (!rc) rc = write_reg(0x5f, 0); /* MD2_CFG */
	if (!rc) rc = write_reg(0x15, 0x10); /* accel low-power mode */
	if (!rc) rc = write_reg(0x16, 0x80); /* gyro low-power mode */
	int off = set_odr(0);
	if (!rc) rc = off;
	initialized = rc == 0;
	return rc;
}

int board_sensors_init(void)
{
	if (!gpio_is_ready_dt(&battery_en) || !gpio_is_ready_dt(&battery_pin) ||
	    !gpio_is_ready_dt(&imu_irq)) return -ENODEV;
	int rc = gpio_pin_configure_dt(&battery_en, GPIO_OUTPUT_INACTIVE);
	if (!rc) rc = gpio_pin_configure_dt(&battery_pin, GPIO_DISCONNECTED);
	if (!rc) rc = gpio_pin_configure_dt(&imu_irq, GPIO_DISCONNECTED);
	if (rc) return rc;
	/* No ADC init/sample at boot. Clear inherited IMU ODR once, then park I2C.
	 * No worker, FIFO drain or periodic interrupt is enabled while unobserved. */
	rc = bus_start();
#if defined(CONFIG_EZ_DEV54_PROV_MOTION_SLEEP)
	/* Preserve the latched hardware cause before standby initialization clears
	 * the 6D routing/latch. Gyro motion alone must never authorize BLE. */
	uint8_t source = 0;
	if (!rc) rc = i2c_reg_read_byte_dt(&imu, 0x1d, &source);
	prov_orientation_event = !rc && (source & 0x40);
#endif
	if (!rc) rc = configure_imu();
	int stop = bus_stop();
	last_imu_error = rc ? rc : stop;
	return last_imu_error;
}
int board_imu_observe(unsigned int mask)
{
	if (mask & ~(EZ_IMU_ACCEL | EZ_IMU_GYRO)) return -EINVAL;
	observed_mask = mask;
	int rc = bus_start();
	if (!rc && !initialized) rc = configure_imu();
	if (!rc) rc = set_odr(mask);
	if (rc && device_is_ready(imu.bus)) (void)set_odr(0);
	int stop = bus_stop();
	last_imu_error = rc ? rc : stop;
	return last_imu_error;
}
int board_imu_read(unsigned int sensor, double axes[3])
{
	if (!axes || (sensor != EZ_IMU_ACCEL && sensor != EZ_IMU_GYRO)) return -EINVAL;
	uint8_t raw[6], status;
	int rc = bus_start();
	if (!rc && !initialized) rc = configure_imu();
	unsigned int wanted = observed_mask | sensor;
	if (!rc && wanted != hardware_mask) {
		rc = set_odr(wanted);
		/* Discard an old ready flag/sample after changing ODR. */
		if (!rc) rc = i2c_burst_read_dt(&imu, sensor == EZ_IMU_ACCEL ? 0x28 : 0x22, raw, sizeof(raw));
	}
	int64_t deadline = k_uptime_get() + 300;
	uint8_t ready_bit = sensor == EZ_IMU_ACCEL ? 1 : 2;
	while (!rc) {
		rc = i2c_reg_read_byte_dt(&imu, 0x1e, &status);
		if (rc || (status & ready_bit)) break;
		if (k_uptime_get() >= deadline) { rc = -ETIMEDOUT; break; }
		k_msleep(2);
	}
	if (!rc) rc = i2c_burst_read_dt(&imu, sensor == EZ_IMU_ACCEL ? 0x28 : 0x22, raw, sizeof(raw));
	if (!rc) {
		double scale = sensor == EZ_IMU_ACCEL ? 0.00059820565 : 0.00007635815;
		for (int i = 0; i < 3; ++i) axes[i] = (int16_t)sys_get_le16(&raw[2*i]) * scale;
	}
	/* Standalone Read powers both engines down; Observe retains only its ODRs.
	 * I2C is suspended between transfers even while IMU observation is active. */
	int off = device_is_ready(imu.bus) ? set_odr(rc ? 0 : observed_mask) : 0;
	int stop = bus_stop();
	if (!rc) rc = off ? off : stop;
	last_imu_error = rc;
	return rc;
}
int board_voltage_read(double *volts)
{
	if (!volts) return -EINVAL;
	int rc = 0;
	if (!adc_is_ready_dt(&battery)) rc = device_init(battery.dev);
	if (!rc) rc = pm_action(battery.dev, PM_DEVICE_ACTION_RESUME);
	if (!rc) {
		struct adc_channel_cfg cfg = battery.channel_cfg;
		cfg.acquisition_time = ADC_ACQ_TIME(ADC_ACQ_TIME_MICROSECONDS, 40);
		rc = adc_channel_setup(battery.dev, &cfg);
	}
	if (!rc) rc = gpio_pin_set_dt(&battery_en, 1);
	if (!rc) {
		int16_t raw = 0;
		struct adc_sequence sequence = {0};
		rc = adc_sequence_init_dt(&battery, &sequence);
		if (!rc) {
			sequence.buffer = &raw; sequence.buffer_size = sizeof(raw);
			sequence.calibrate = true;
			/* Calibrate/discard first, then allow the actual ADC reference and
			 * switched divider to settle before the measurement conversion. */
			rc = adc_read_dt(&battery, &sequence);
			sequence.calibrate = false;
			if (!rc) {
				nrf_saadc_enable(NRF_SAADC);
				k_msleep(100);
				rc = adc_read_dt(&battery, &sequence);
			}
		}
		int32_t mv = raw;
		if (!rc) rc = adc_raw_to_millivolts_dt(&battery, &mv);
		if (!rc && mv < 0) rc = -ERANGE;
		if (!rc) {
			/* R26=R29=100k. Optional factory/board calibration is separate
			 * from the physical divider ratio and defaults to unity. */
			int64_t corrected_mv = ((int64_t)mv * 2 * CONFIG_EZ_DEV54_VOLTAGE_SCALE_PPM + 500000) / 1000000;
			*volts = corrected_mv / 1000.0;
		}
	}
	/* Own the SAADC exclusively. nrfx also disables it on completion; enforce
	 * this on error exits too. Each subsequent nrfx conversion enables it. */
	if (device_is_ready(battery.dev)) {
		nrf_saadc_disable(NRF_SAADC);
		nrf_saadc_disable(NRF_SAADC);
	}
	int power = gpio_pin_set_dt(&battery_en, 0);
	int pin = gpio_pin_configure_dt(&battery_pin, GPIO_DISCONNECTED);
	int stop = device_is_ready(battery.dev) ? pm_action(battery.dev, PM_DEVICE_ACTION_SUSPEND) : 0;
	if (!rc) rc = power ? power : (pin ? pin : stop);
	last_voltage_error = rc;
	return rc;
}



#if defined(CONFIG_EZ_DEV54_PROV_MOTION_SLEEP)
static int gyro_sample(int32_t mdps[3], int64_t deadline)
{
    uint8_t ready = 0, raw[6];
    int rc;
    do {
        rc = i2c_reg_read_byte_dt(&imu, 0x1e, &ready);
        if (rc) return rc;
        if (k_uptime_get() >= deadline) return -ETIMEDOUT;
        if (!(ready & 2)) k_msleep(2);
    } while (!(ready & 2));
    rc = i2c_burst_read_dt(&imu, 0x22, raw, sizeof(raw));
    if (!rc) for (unsigned i = 0; i < 3; ++i)
        mdps[i] = (int16_t)sys_get_le16(raw + 2*i) * 35 / 4; /* +/-250 dps, 8.75 mdps/LSB */
    return rc;
}
int board_prov_motion_verify(void)
{
    if (!prov_orientation_event) return 0;
    prov_orientation_event = false;
    if (observed_mask) return -EBUSY;
    int rc = bus_start();
    if (!rc) rc = configure_imu();
    /* Validation uses only the gyroscope; the accelerometer/6D engine stops
     * during this bounded check. It is restored by the subsequent sleep arm. */
    if (!rc) rc = write_reg(0x11, 0x20); /* gyro 26 Hz, +/-250 dps, low-power mode */
    uint8_t old[6];
    if (!rc) rc = i2c_burst_read_dt(&imu, 0x22, old, sizeof(old));
    struct prov_motion motion;
    prov_motion_init(&motion, k_uptime_get_32());
    uint16_t threshold = ez_factory_gyro_threshold_dps();
    bool accepted = false;
    int64_t deadline = k_uptime_get() + PROV_MOTION_WINDOW_MS;
    while (!rc && k_uptime_get() < deadline) {
        int32_t mdps[3];
        rc = gyro_sample(mdps, deadline);
        if (!rc) accepted = prov_motion_sample(&motion, k_uptime_get_32(), mdps, threshold);
        if (accepted) break;
    }
    /* Always attempt to stop both engines, including every error/timeout. */
    int restore = device_is_ready(imu.bus) ? configure_imu() : 0;
    int stop = bus_stop();
    if (rc == -ETIMEDOUT) rc = 0;
    last_imu_error = rc ? rc : restore ? restore : stop;
    return last_imu_error ? last_imu_error : accepted ? 1 : 0;
}
int board_prov_motion_arm(void)
{
    if (observed_mask) return -EBUSY;
    int rc = bus_start();
    if (!rc) rc = configure_imu();
    /* Sleeping stage: accelerometer-only latched 6D orientation interrupt. */
    if (!rc) rc = write_reg(0x17, 0x01); /* LPF2 feeds 6D */
    if (!rc) rc = write_reg(0x10, 0x20); /* accel 26 Hz, +/-2 g, gyro off */
    if (!rc) rc = write_reg(0x58, 0x81);
    uint8_t angle = ez_factory_pose_angle_deg();
    uint8_t setting = angle == 80 ? 0 : angle == 70 ? 1 : angle == 60 ? 2 : 3;
    if (!rc) rc = write_reg(0x59, setting << 5);
    if (!rc) rc = write_reg(0x5e, 0x04); /* 6D on INT1 */
    /* Clear the initial classification only after it has had time to latch. */
    if (!rc) k_msleep(200);
    uint8_t source;
    if (!rc) rc = i2c_reg_read_byte_dt(&imu, 0x1d, &source);
    if (rc && device_is_ready(imu.bus)) (void)set_odr(0);
    int stop = bus_stop();
    if (!rc) rc = gpio_pin_configure_dt(&imu_irq, GPIO_INPUT);
    last_imu_error = rc ? rc : stop;
    return last_imu_error;
}
void board_prov_motion_sense(void)
{
    uint32_t pin = NRF_GPIO_PIN_MAP(DT_PROP(DT_GPIO_CTLR(DT_ALIAS(imu0), irq_gpios), port),
                                    DT_GPIO_PIN(DT_ALIAS(imu0), irq_gpios));
    nrf_gpio_cfg_sense_set(pin, NRF_GPIO_PIN_SENSE_HIGH);
}
#endif

#if defined(CONFIG_EZ_DEV54_IMU_WAKE)
static atomic_t wake_armed, wake_fired;
static struct gpio_callback wake_callback;
static bool wake_callback_added;
static void (*wake_notify)(void);
static void notify_wake(struct k_work *work)
{
    (void)work;
    if (wake_notify) wake_notify();
}
K_WORK_DEFINE(imu_notify_work, notify_wake);
static void record_wake(void)
{
    if (atomic_cas(&wake_armed, 1, 0)) {
        atomic_set(&wake_fired, 1);
        (void)k_work_submit(&imu_notify_work);
    }
}
static void imu_interrupt(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
    (void)port; (void)cb;
    if (pins & BIT(imu_irq.pin)) record_wake();
}
bool board_imu_wake_fired(void) { return atomic_get(&wake_fired) != 0; }
int board_imu_wake_disarm(void)
{
    atomic_clear(&wake_armed);
    int irq = gpio_pin_interrupt_configure_dt(&imu_irq, GPIO_INT_DISABLE);
    int rc = bus_start();
    if (!rc) rc = configure_imu();
    int stop = bus_stop();
    int pin = gpio_pin_configure_dt(&imu_irq, GPIO_DISCONNECTED);
    atomic_clear(&wake_fired);
    last_imu_error = rc ? rc : irq ? irq : stop ? stop : pin;
    return last_imu_error;
}
int board_imu_wake_system_off(void)
{
    if (!atomic_get(&wake_armed) || board_imu_wake_fired()) return -EAGAIN;
    /* This board's latched INT1 is physically active high, as in the
     * existing motion provisioning SENSE path. Reject changed wiring. */
    if (imu_irq.dt_flags & GPIO_ACTIVE_LOW) return -ENOTSUP;
    int rc = gpio_pin_interrupt_configure_dt(&imu_irq, GPIO_INT_LEVEL_ACTIVE);
    int level = rc ? rc : gpio_pin_get_dt(&imu_irq);
    return level < 0 ? level : level ? -EAGAIN : 0;
}
int board_imu_wake_arm(const struct imu_wake_config *config, void (*notify)(void))
{
    if (!imu_wake_config_valid(config) || !notify || config->mode == IMU_WAKE_DISABLED) return -EINVAL;
    if (observed_mask) return -EBUSY;
    atomic_clear(&wake_armed); atomic_clear(&wake_fired);
    wake_notify = notify;
    int rc = bus_start();
    if (!rc) rc = configure_imu();
    if (!rc) rc = write_reg(0x10, 0x20); /* 26 Hz low-power, +/-2 g, gyro off */
    if (!rc) rc = write_reg(0x58, 0x81); /* latched basic interrupts */
    if (config->mode == IMU_WAKE_MOTION) {
        /* Threshold is rounded up in 31.25 mg steps (2 g / 64). */
        uint8_t threshold = DIV_ROUND_UP((uint32_t)config->motion_mg*64, 2000U);
        if (!rc) rc = write_reg(0x5b, threshold);
        if (!rc) rc = write_reg(0x5c, 0); /* one slope-filter sample */
        if (!rc) rc = write_reg(0x5e, 0x20);
    } else {
        uint8_t angle = config->angle_deg;
        uint8_t setting = angle == 80 ? 0 : angle == 70 ? 1 : angle == 60 ? 2 : 3;
        if (!rc) rc = write_reg(0x17, 0x01); /* LPF2 feeds 6D */
        if (!rc) rc = write_reg(0x59, setting << 5);
        if (!rc) rc = write_reg(0x5e, 0x04);
    }
    if (!rc) k_msleep(200); /* settle/clear the initial classification */
    uint8_t source;
    if (!rc) rc = i2c_reg_read_byte_dt(&imu, config->mode == IMU_WAKE_MOTION ? 0x1b : 0x1d, &source);
    int stop = bus_stop();
    if (!rc) rc = stop;
    if (!rc) rc = gpio_pin_configure_dt(&imu_irq, GPIO_INPUT);
    if (!rc && !wake_callback_added) {
        gpio_init_callback(&wake_callback, imu_interrupt, BIT(imu_irq.pin));
        rc = gpio_add_callback(imu_irq.port, &wake_callback);
        if (!rc) wake_callback_added = true;
    }
    if (!rc) {
        atomic_set(&wake_armed, 1);
        rc = gpio_pin_interrupt_configure_dt(&imu_irq, GPIO_INT_EDGE_TO_ACTIVE);
        /* Cover an event in the narrow latch-clear/IRQ-enable race. */
        if (!rc) {
            int level = gpio_pin_get_dt(&imu_irq);
            if (level < 0) rc = level;
            else if (level) record_wake();
        }
    }
    if (rc) { (void)board_imu_wake_disarm(); last_imu_error = rc; }
    return rc;
}
#endif
