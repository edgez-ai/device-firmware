/* SPDX-License-Identifier: Apache-2.0 */
#include "radar_ota_port.h"
#include "radar_app.h"
#include "radar_link.h"
#include "hardware_config.h"
#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#define USER DT_PATH(zephyr_user)
static bool entered,activated;
static const struct gpio_dt_spec sop0=GPIO_DT_SPEC_GET_OR(USER,radar_ota_sop0_gpios,{0});
static const struct gpio_dt_spec sop1=GPIO_DT_SPEC_GET_OR(USER,radar_ota_sop1_gpios,{0});
static bool command_configured(void) {
 const char *cmd=CONFIG_EZ_RADAR_OTA_VERSION_COMMAND,*prefix=CONFIG_EZ_RADAR_OTA_VERSION_PREFIX;
 size_t n=strlen(cmd),m=strlen(prefix);
 if(!n || n>64 || !m || m>95)return false;
 for(size_t i=0;i<n;++i)if(cmd[i]<32 || cmd[i]>126)return false;
 for(size_t i=0;i<m;++i)if(prefix[i]<32 || prefix[i]>126)return false;
 return true;
}
static bool reserved(const struct gpio_dt_spec *s) {
 if(s->port==DEVICE_DT_GET(DT_NODELABEL(gpio1)))return s->pin>=4 && s->pin<=12;
 if(s->port==DEVICE_DT_GET(DT_NODELABEL(gpio2)))return s->pin==1 || s->pin==2 || s->pin==4;
 return false;
}
bool radar_ota_port_capable(void) {
 return hardware_mode_get()==HARDWARE_RADAR && sop0.port && !reserved(&sop0) && !(sop0.dt_flags & GPIO_ACTIVE_LOW) && gpio_is_ready_dt(&sop0) &&
 (sop1.port?(!reserved(&sop1) && !(sop1.dt_flags & GPIO_ACTIVE_LOW) && gpio_is_ready_dt(&sop1) && !(sop1.port==sop0.port && sop1.pin==sop0.pin)):IS_ENABLED(CONFIG_EZ_RADAR_OTA_SOP1_FIXED_LOW)) && command_configured();
}
static int straps(bool boot) {
 if(!radar_ota_port_capable())return -ENOTSUP;
 int rc=gpio_pin_configure_dt(&sop0,boot?GPIO_OUTPUT_INACTIVE:GPIO_OUTPUT_ACTIVE);
 if(!rc && sop1.port)rc=gpio_pin_configure_dt(&sop1,GPIO_OUTPUT_INACTIVE);
 return rc;
}
int radar_ota_port_recovery_boot(void) {
 radar_app_update_hold(true);
 return straps(true);
}
int radar_ota_port_enter(void) {
 if(!radar_ota_port_capable())return -ENOTSUP;
 int rc=radar_app_update_acquire();if(rc)return rc;
 entered=true;activated=false;
 rc=straps(true);
 if(!rc)rc=radar_link_bootloader_enter();
 return rc;
}
/* Read actual external application's version. Prefix is an explicit contract
 * with installed radar firmware, not a guessed host/SDK version. */
static int read_version(char out[32]) {
 const struct iwrl_port *p=radar_link_port();char line[128];size_t have=0;
 const char *cmd=CONFIG_EZ_RADAR_OTA_VERSION_COMMAND,*prefix=CONFIG_EZ_RADAR_OTA_VERSION_PREFIX;
 p->flush_rx(p->ctx);int rc=p->write(p->ctx,(const uint8_t *)cmd,strlen(cmd));if(rc)return rc;
 const uint8_t nl[]={'\r','\n'};if(p->write(p->ctx,nl,2))return -EIO;
 int64_t until=k_uptime_get()+10000;
 while(k_uptime_get()<until) {
  uint8_t c;rc=p->read(p->ctx,&c,1,200);if(rc<0)return rc;if(!rc)continue;
  if(c=='\r' || c=='\n') {
   line[have]=0;
   if(have>=strlen(prefix) && !memcmp(line,prefix,strlen(prefix))) {
    const char *v=line+strlen(prefix);while(*v==' ' || *v=='\t')++v;
    size_t n=strlen(v);while(n && (v[n-1]==' ' || v[n-1]=='\t'))--n;
    if(!n || n>31)return -EINVAL;
    for(size_t i=0;i<n;++i)if(v[i]<33 || v[i]>126)return -EINVAL;
    memcpy(out,v,n);out[n]=0;return 0;
   }
   have=0;
  } else if(c>=32 && c<127) {if(have==sizeof(line)-1)return -EOVERFLOW;line[have++]=(char)c;}
 }
 return -ETIMEDOUT;
}
int radar_ota_port_activate(char version[32]) {
 int rc=straps(false);if(rc)return rc;
 rc=radar_link_bootloader_exit();if(rc)return rc;
 activated=true;
 /* Version exchange is also a health check that the application answers. */
 return read_version(version);
}
void radar_ota_port_release(bool recovery) {
 radar_link_update_owner(false);
 if(recovery) { /* Never run normal protocol against a partial image. */
  (void)straps(true);radar_app_update_hold(true);
 } else {
  if(entered && !activated) {if(!straps(false))(void)radar_link_bootloader_exit();}
  radar_app_update_hold(false);
 }
 entered=false;activated=false;
}
