/* Actual ESP Execute/step source is inserted before main by the Python harness. */
#include "liblwm2m.h"
#include "dev01_sleep_request.h"
#include <assert.h>
#include <errno.h>
#include <setjmp.h>
#include <stdlib.h>
#define RESOURCE_COUNT 13
#define DEEP_SLEEP_RESOURCE 12
#define RESPONSE_GRACE_MS 2000
#define DRAIN_LIMIT_MS 10000
#define DEV01_BUTTON_GPIO 0
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_STATE -2
#define ESP_PM_NO_LIGHT_SLEEP 0
#define MMWLAN_SUCCESS 0
#define MMWLAN_ERROR 1
#define MMWLAN_SET_WNM_SLEEP_ENABLED_ARGS_INIT {0}
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_ERROR_CHECK(x) assert((x)==ESP_OK)
typedef int esp_err_t;
typedef int esp_netif_t;
struct mmwlan_set_wnm_sleep_enabled_args {bool wnm_sleep_enabled,chip_powerdown_enabled;};
enum mmwlan_status { STATUS_OK=0 };
static enum {IDLE,PENDING,SLEEPING,WAKING} state;
static bool cold_sleep,cold_wake,ota_busy,ready=true,pressed;
static int64_t duration_s=7,requested_s,deadline,drain_deadline,accepted_until,entry_ms,exit_ms,slept_ms,now;
static int last_result,wake_reason,cycles,awake_lock;
static struct dev01_sleep_request request,accepted;
static int shutdowns,wnm_calls,sleeps,reconnects,shutdown_error,park_error,sleep_error;
static bool radio_owned,responded,deep_pending;
static int released_holds,wake_resets;
static const unsigned held_pins[]={1,2,3};
#define ESP_SLEEP_WAKEUP_ALL 0
static void gpio_deep_sleep_hold_dis(void) {}
static int gpio_hold_dis(unsigned pin) {assert(pin>=1 && pin<=3);++released_holds;return 0;}
static int rtc_gpio_hold_dis(int pin) {(void)pin;return 0;}
static int rtc_gpio_deinit(int pin) {(void)pin;return 0;}
static int esp_sleep_disable_wakeup_source(int source) {assert(source==0);++wake_resets;return 0;}
static jmp_buf asleep;
static bool firmware_update_busy(void) {return ota_busy;}
static int64_t now_ms(void) {return now;}
static bool rtc_gpio_is_valid_gpio(int pin) {(void)pin;return ready;}
static int gpio_get_level(int pin) {(void)pin;return !pressed;}
static void changed(lwm2m_context_t *c,int r) {(void)c;(void)r;}
static void finished(lwm2m_context_t *c,int result) {(void)c;state=IDLE;last_result=result;}
static esp_err_t esp_pm_lock_create(int a,int b,const char *c,int *p) {(void)a;(void)b;(void)c;*p=1;return 0;}
static int esp_pm_lock_acquire(int p) {(void)p;return 0;}
static int esp_pm_lock_release(int p) {(void)p;return 0;}
static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *p) {(void)p;static int n;return &n;}
static int gate_ip(void *p) {(void)p;return 0;}
static int ungate_ip(void *p) {(void)p;return 0;}
static int esp_netif_tcpip_exec(int(*fn)(void *),void *p) {return fn(p);}
static bool dev01_power_save_requested(void) {return true;}
static int dev01_set_radio_power_save(bool enabled) {(void)enabled;return 0;}
static int dev01_radio_acquire(void) {assert(!radio_owned);radio_owned=true;return 0;}
static void dev01_radio_release(void) {assert(radio_owned);radio_owned=false;}
static enum mmwlan_status mmwlan_shutdown(void) {assert(responded && now>=deadline && radio_owned);++shutdowns;return shutdown_error;}
static enum mmwlan_status mmwlan_set_wnm_sleep_enabled_ext(const struct mmwlan_set_wnm_sleep_enabled_args *a) {(void)a;++wnm_calls;return 0;}
static int park_radio(void) {return park_error;}
static void dev01_power_restore_wake(void) {}
static void dev01_sleep_reconnect(void) {++reconnects;}
static int mcu_sleep(void) {assert(cold_wake && radio_owned && responded && requested_s==7);++sleeps;if(sleep_error)return sleep_error;longjmp(asleep,1);}
/* INSERT_ACTUAL_FUNCTIONS */
int main(void) {
 lwm2m_context_t ctx={.state=STATE_READY};
 assert(execute_sleep(&ctx,0,12,(void *)"x",1,NULL)==COAP_400_BAD_REQUEST);
 ready=false;assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_503_SERVICE_UNAVAILABLE);ready=true;
 pressed=true;assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_503_SERVICE_UNAVAILABLE);pressed=false;
 ota_busy=true;assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_503_SERVICE_UNAVAILABLE);ota_busy=false;
 assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_204_CHANGED && !shutdowns && !sleeps);
 responded=true;dev01_sleep_step(&ctx,true);assert(!shutdowns);
 now=deadline;ctx.transactionList=(void *)1;dev01_sleep_step(&ctx,true);assert(!shutdowns);
 ctx.transactionList=NULL;shutdown_error=1;dev01_sleep_step(&ctx,true);
 assert(state==IDLE && last_result<0 && !cold_wake && !radio_owned && reconnects==1 && !wnm_calls);
 shutdown_error=0;park_error=-1;
 assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_204_CHANGED);now=deadline;dev01_sleep_step(&ctx,true);
 assert(state==IDLE && !sleeps && !cold_wake && reconnects==2);
 park_error=0;sleep_error=-1;
 assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_204_CHANGED);now=deadline;dev01_sleep_step(&ctx,true);
 assert(state==IDLE && sleeps==1 && !cold_wake && !radio_owned && reconnects==3);
 sleep_error=0;
 assert(execute_sleep(&ctx,0,12,NULL,0,NULL)==COAP_204_CHANGED);now=deadline;
 if(!setjmp(asleep)) {dev01_sleep_step(&ctx,true);abort();}
 assert(cold_wake && !wnm_calls && requested_s==7 && released_holds==9 && wake_resets==3);
 return 0;
}
