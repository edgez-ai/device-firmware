#include "radar_port_shim.h"
#include "radar_ota_port.h"
#include "radar_app.h"
#include "radar_link.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
struct device gpio0,gpio1,gpio2;
static int gpio_calls,enters,boots,commands,held,owner,sop0,sop1;
static int64_t now;
static const char *response="\r\nApplication Version: radar-v1.2.3\r\n";static size_t rx_at;
int64_t k_uptime_get(void) {now+=5;return now;}
enum hardware_mode hardware_mode_get(void) {
#ifdef WRONG_MODE
 return HARDWARE_GPS;
#else
 return HARDWARE_RADAR;
#endif
}
int gpio_is_ready_dt(const struct gpio_dt_spec *p) {return p->port!=NULL;}
int gpio_pin_configure_dt(const struct gpio_dt_spec *p,int flag) {++gpio_calls;if(p->pin==2)sop0=flag;else sop1=flag;return 0;}
void radar_app_update_hold(bool hold) {held=hold;}
int radar_app_update_acquire(void) {held=true;return 0;}
void radar_link_update_owner(bool active) {owner=active;}
int radar_link_bootloader_enter(void) {assert(held);owner=true;++enters;return 0;}
int radar_link_bootloader_exit(void) {assert(held);++boots;return 0;}
static int tx(void *v,const uint8_t *p,size_t n) {(void)v;assert(owner);++commands;if(n==7)assert(!memcmp(p,"version",n));else assert(n==2 && !memcmp(p,"\r\n",n));return 0;}
static int rx(void *v,uint8_t *p,size_t n,uint32_t timeout) {(void)v;(void)n;(void)timeout;if(!response[rx_at])return 0;*p=response[rx_at++];return 1;}
static void flush(void *v) {(void)v;rx_at=0;}
const struct iwrl_port *radar_link_port(void) {static const struct iwrl_port p={tx,rx,flush,NULL};return &p;}
int main(void) {
#if defined(MISSING_GPIO) || defined(RESERVED_GPIO) || defined(LOW_POLARITY) || defined(SAME_GPIO) || defined(NO_PREFIX) || defined(WRONG_MODE)
 assert(!radar_ota_port_capable());assert(radar_ota_port_enter()==-ENOTSUP);assert(!gpio_calls && !enters && !commands);
 assert(radar_ota_port_recovery_boot()==-ENOTSUP);assert(held && !gpio_calls);
#else
 assert(radar_ota_port_capable());assert(!radar_ota_port_enter());assert(held && enters==1 && !sop0 && !sop1);
 char version[32]={0};assert(!radar_ota_port_activate(version));assert(!strcmp(version,"radar-v1.2.3") && boots==1 && sop0==1);
 radar_ota_port_release(false);assert(!held && !owner && boots==1);
 assert(!radar_ota_port_enter());radar_ota_port_release(false);assert(boots==2 && !held && sop0==1);
 assert(!radar_ota_port_enter());radar_ota_port_release(true);assert(held && !owner && !sop0 && boots==2);
#endif
 puts("actual radar port gate/ownership/version/cleanup passed");return 0;
}
