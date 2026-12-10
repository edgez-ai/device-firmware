/* Native harness for the actual nRF terminal backend, not a reimplementation. */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <assert.h>
#include <setjmp.h>
#include <sys/types.h>
#include "imu_wake.h"
#define CONFIG_NRF_GRTC_START_SYSCOUNTER 1
#define CONFIG_POWEROFF 1
#define CONFIG_EZ_DEV54_IMU_WAKE 1
#define CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC 1000000
#define ARRAY_SIZE(a) (sizeof(a)/sizeof(*(a)))
#define DT_NODELABEL(n) NODE_##n
#define NODE_morse_wifi 1
#define NODE_uart22 2
#define NODE_halow_power 3
#define DT_PATH(n) 4
#define DT_ALIAS(n) 5
#define DT_BUS(n) 6
#define DT_PROP(n,p) 0
#define DT_GPIO_CTLR(n,p) n
#define DT_GPIO_PIN(n,p) n
#define DT_GPIO_CTLR_BY_IDX(n,p,i) n
#define DT_GPIO_PIN_BY_IDX(n,p,i) i
#define DT_FOREACH_PROP_ELEM(n,p,fn) fn(n,p,0) fn(n,p,1)
#define NRF_GPIO_PIN_MAP(port,pin) ((port)*32+(pin))
#define GPIO_ACTIVE_LOW 1
#define GPIO_INPUT 2
#define GPIO_INT_LEVEL_ACTIVE 3
#define NRF_GPIO_PIN_NOSENSE 0
#define MMWLAN_SUCCESS 0
#define HARDWARE_RADAR 2
#define PM_DEVICE_ACTION_SUSPEND 1
#define PM_DEVICE_ACTION_RESUME 2
#define RESET_CLOCK 1
#define RESET_LOW_POWER_WAKE 2
#define RESET_POR 4
#define RESET_PIN 8
#define RESET_SOFTWARE 16
#define RESET_DEBUG 32
#define CODE_UNREACHABLE abort()
struct device { int id; };
static struct device devices[8];
#define DEVICE_DT_GET(n) (&devices[n])
struct gpio_dt_spec { int dt_flags; };
#define GPIO_DT_SPEC_GET(n,p) ((struct gpio_dt_spec){0})
typedef ssize_t (*settings_read_cb)(void *,void *,size_t);
#define SETTINGS_STATIC_HANDLER_DEFINE(a,b,c,d,e,f) static void *handler_ref __attribute__((unused)) = (void *)&d
struct halow_sleep_exchange {uint16_t mid;uint8_t length,valid,token[8];};
static void halow_sleep_exchange_save(struct halow_sleep_exchange *k) {memset(k,0,sizeof(*k));}
static void halow_sleep_exchange_restore(const struct halow_sleep_exchange *k) {(void)k;}
static jmp_buf off;
static bool pending, timer_armed, interrupts_off, rails_off, held, busy;
static int shutdown_rc, timer_rc, imu_rc, save_rc, pm_rc, reconnects, irq_level, pm_count, reset_rc;
static uint32_t cause;
static uint64_t ticks=1000000;
static unsigned char checkpoint[64];
static size_t checkpoint_size;
static int report_reason, report_cycles;
static int64_t report_elapsed;
static int hardware_mode_get(void) { return HARDWARE_RADAR; }
static bool hardware_config_pending(void) { return busy; }
static struct imu_wake_config cfg = {0,500,60};
struct imu_wake_config imu_wake_config_get(void) { return cfg; }
static bool gpio_is_ready_dt(const struct gpio_dt_spec *p) { (void)p; return true; }
static int gpio_pin_configure_dt(const struct gpio_dt_spec *p,int f) { (void)p;(void)f;return 0; }
static int gpio_pin_get_dt(const struct gpio_dt_spec *p) { (void)p;return irq_level; }
int board_imu_wake_system_off(void) { assert(cfg.mode);return imu_rc; }
static bool device_is_ready(const struct device *d) { (void)d;return true; }
static int uart_rx_disable(const struct device *d) {(void)d;return 0;}
static int uart_tx_abort(const struct device *d) {(void)d;return 0;}
static int pm_device_action_run(const struct device *d,int a) {(void)d;if(a==PM_DEVICE_ACTION_SUSPEND)++pm_count;return pm_rc;}
static int radar_app_update_acquire(void) {held=true;return 0;}
static void radar_app_update_hold(bool h) {held=h;}
static int mmwlan_shutdown(void) {assert(!timer_armed);return shutdown_rc;}
static int halow_sta_reconnect(void) {++reconnects;return 0;}
static uint64_t z_nrf_grtc_timer_read(void) {return ticks;}
static uint64_t z_nrf_grtc_timer_startup_value_get(void) {return ticks;}
static int hwinfo_get_reset_cause(uint32_t *p) {*p=cause;return reset_rc;}
static int hwinfo_clear_reset_cause(void) {return reset_rc;}
static int z_nrf_grtc_wakeup_prepare(uint64_t us) {assert(us==20000000 && pending && pm_count>=2);if(timer_rc)return timer_rc;timer_armed=true;return 0;}
static void sys_clock_set_timeout(int ticks_requested,bool idle) {assert(ticks_requested==1 && !idle);}
static unsigned irq_lock(void) {assert(timer_armed);interrupts_off=true;return 0;}
static void nrf_gpio_pin_clear(unsigned pin) {(void)pin;assert(timer_armed && interrupts_off);rails_off=true;}
static void nrf_gpio_cfg_output(unsigned pin) {(void)pin;}
static void nrf_gpio_cfg_default(unsigned pin) {(void)pin;}
static void nrf_gpio_cfg_sense_set(unsigned pin,int sense) {(void)pin;(void)sense;}
static void sys_poweroff(void) {assert(timer_armed && rails_off && interrupts_off && held);longjmp(off,1);}
static int settings_save_one(const char *name,const void *p,size_t n) {assert(!strcmp(name,"coldslp/pending") && n<=64);if(save_rc)return save_rc;memcpy(checkpoint,p,n);checkpoint_size=n;pending=true;return 0;}
static int settings_delete(const char *name) {assert(!strcmp(name,"coldslp/pending"));pending=false;return 0;}
static ssize_t read_checkpoint(void *arg,void *p,size_t n) {(void)arg;memcpy(p,checkpoint,n);return n;}
static int settings_load_subtree(const char *);
void halow_sleep_cold_woke(uint32_t seconds,uint32_t cycles,int reason,int64_t elapsed) {assert(seconds==20);report_reason=reason;report_cycles=cycles+1;report_elapsed=elapsed;}
