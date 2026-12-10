#include "liblwm2m.h"
#include "internals.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void *lwm2m_malloc(size_t n) { return malloc(n); }
void lwm2m_free(void *p) { free(p); }
char *lwm2m_strdup(const char *s) { return strdup(s); }
int lwm2m_strncmp(const char *a,const char *b,size_t n) { return strncmp(a,b,n); }
int lwm2m_strcasecmp(const char *a,const char *b) { return strcasecmp(a,b); }
time_t lwm2m_gettime(void) { return 100; }
int lwm2m_seed(void) { return 1; }
void lwm2m_printf(const char *fmt,...) { (void)fmt; }
void *lwm2m_connect_server(uint16_t id,void *data) { (void)id;return data; }
void lwm2m_close_connection(void *peer,void *data) { (void)peer;(void)data; }
bool lwm2m_session_is_equal(void *a,void *b,void *data) { (void)data;return a==b; }
uint8_t lwm2m_buffer_send(void *p,uint8_t *data,size_t n,void *u) { (void)p;(void)data;(void)n;(void)u;return COAP_NO_ERROR; }

#include "firmware_update.h"
#include "ota_manifest.h"
static int platform_state,platform_result,prepare_error,confirms,reboots,starts,cancels;
static int64_t now;
int fw_backend_init(void) {platform_state=FW_IDLE;platform_result=0;return 0;}
bool fw_backend_supported(void) {return true;}
int fw_backend_start(const char *u) {assert(!strncmp(u,"https://",8));++starts;platform_state=FW_DOWNLOADING;return 0;}
int fw_backend_poll(int *r) {*r=platform_result;return platform_state;}
void fw_backend_cancel(void) {++cancels;platform_state=FW_IDLE;platform_result=0;}
int fw_backend_prepare(void) {return prepare_error;}
void fw_backend_reboot(void) {++reboots;}
int fw_backend_confirm(void) {++confirms;return confirms==1 ? FW_SUCCESS : 0;}
int64_t fw_backend_now_ms(void) {return now;}
static lwm2m_context_t ctx;
static int resource(int rid) {
 lwm2m_data_t *d=lwm2m_data_new(1);d->id=rid;int n=1;
 assert(firmware_update_object.readFunc(&ctx,0,&n,&d,&firmware_update_object)==COAP_205_CONTENT);
 int value=d->value.asInteger;lwm2m_data_free(n,d);return value;
}
static int write_uri(const char *u) {
 lwm2m_data_t *d=lwm2m_data_new(1);d->id=1;lwm2m_data_encode_string(u,d);
 int rc=firmware_update_object.writeFunc(&ctx,0,1,d,&firmware_update_object,LWM2M_WRITE_REPLACE_RESOURCES);
 lwm2m_data_free(1,d);return rc;
}
static int update(void) {return firmware_update_object.executeFunc(&ctx,0,2,NULL,0,&firmware_update_object);}
static void put32(uint8_t *p,uint32_t value) {p[0]=value>>24;p[1]=value>>16;p[2]=value>>8;p[3]=value;}
int main(void) {
 firmware_update_init();assert(resource(3)==0 && resource(5)==0 && resource(9)==0);
 assert(update()==COAP_405_METHOD_NOT_ALLOWED && !reboots);
 assert(write_uri("http://example.com/fw")==COAP_400_BAD_REQUEST && resource(5)==9);
 assert(write_uri("no uri")==COAP_400_BAD_REQUEST && resource(5)==7);
 assert(write_uri("https://user@host/fw")==COAP_400_BAD_REQUEST && starts==0);
 assert(write_uri("https://host/fw#fragment")==COAP_400_BAD_REQUEST);
 const char *bad_uris[]={"https://host:abc/fw","https://host:65536/fw","https://host:0/fw","https://[bad]/fw","https://?query","https://host^bad/fw"};
 for(size_t i=0;i<sizeof(bad_uris)/sizeof(*bad_uris);++i)assert(write_uri(bad_uris[i])==COAP_400_BAD_REQUEST && resource(5)==7);
 char large[260];memset(large,'a',sizeof(large));memcpy(large,"https://",8);large[259]=0;
 assert(write_uri(large)==COAP_400_BAD_REQUEST);
 lwm2m_watcher_t watcher={.active=true};lwm2m_observed_t observed={.watcherList=&watcher};
 LWM2M_URI_RESET(&observed.uri);observed.uri.objectId=5;observed.uri.instanceId=0;ctx.observedList=&observed;
 assert(write_uri("https://example.com/firmware.ezota")==COAP_204_CHANGED && resource(3)==1 && resource(5)==0 && watcher.update);
 assert(write_uri("https://host/other")==COAP_503_SERVICE_UNAVAILABLE);
 assert(update()==COAP_405_METHOD_NOT_ALLOWED);
 platform_state=FW_IDLE;platform_result=FW_NO_SPACE;firmware_update_step(&ctx,false);
 assert(resource(3)==0 && resource(5)==FW_NO_SPACE && !firmware_update_busy());
 assert(write_uri("https://host/image")==COAP_204_CHANGED);
 platform_state=FW_IDLE;platform_result=FW_INTEGRITY;firmware_update_step(&ctx,false);
 assert(resource(3)==0 && resource(5)==FW_INTEGRITY && !reboots);
 assert(write_uri("HTTPS://[::1]:443/image")==COAP_204_CHANGED);
 assert(write_uri("")==COAP_204_CHANGED && cancels==1 && resource(3)==FW_IDLE && resource(5)==FW_INITIAL);
 assert(write_uri("")==COAP_204_CHANGED && firmware_update_busy());
 firmware_update_step(&ctx,false);assert(resource(3)==0 && resource(5)==0 && !firmware_update_busy());
 assert(write_uri("https://host/image")==COAP_204_CHANGED);
 platform_state=FW_DOWNLOADED;firmware_update_step(&ctx,false);assert(resource(3)==2);
 prepare_error=FW_FAILED;assert(update()==COAP_500_INTERNAL_SERVER_ERROR && resource(3)==2 && resource(5)==8 && !reboots);
 assert(write_uri("")==COAP_204_CHANGED);
 assert(write_uri("https://host/image")==COAP_204_CHANGED);
 platform_state=FW_DOWNLOADED;firmware_update_step(&ctx,false);prepare_error=0;
 assert(update()==COAP_204_CHANGED && resource(3)==3 && !reboots);
 assert(write_uri("")==COAP_405_METHOD_NOT_ALLOWED);
 now=1999;firmware_update_step(NULL,false);assert(!reboots);
 now=2000;firmware_update_step(NULL,false);assert(reboots==1 && resource(5)==FW_FAILED); /* Mock reboot returns; never report success. */
 firmware_update_init();now=0;firmware_update_step(&ctx,true);now=29999;firmware_update_step(&ctx,true);assert(!confirms);
 now=30000;firmware_update_step(&ctx,true);assert(confirms==1 && resource(5)==FW_SUCCESS);
 uint8_t header[224]={0};memcpy(header,"EZOTA1\r\n",8);put32(header+8,1);put32(header+12,1024);put32(header+16,2);
 memcpy(header+32,"project",7);memcpy(header+64,"EZ-DEV01",8);memcpy(header+96,"v2",2);
 struct ota_manifest manifest;
 assert(ota_manifest_parse(header,1024,1,"project","EZ-DEV01",&manifest)==0 && manifest.size==1024);
 assert(ota_manifest_parse(header,1023,1,"project","EZ-DEV01",&manifest)==FW_NO_SPACE);
 assert(ota_manifest_parse(header,1024,2,"project","EZ-DEV01",&manifest)==FW_INTEGRITY);
 assert(ota_manifest_parse(header,1024,1,"other","EZ-DEV01",&manifest)==FW_UNSUPPORTED_PACKAGE);
 header[20]=1;assert(ota_manifest_parse(header,1024,1,"project","EZ-DEV01",&manifest)==FW_UNSUPPORTED_PACKAGE);header[20]=0;
 memset(header+96,'x',32);assert(ota_manifest_parse(header,1024,1,"project","EZ-DEV01",&manifest)==FW_UNSUPPORTED_PACKAGE);
 puts("Object5 state/result, Observe, bad URI, interrupted/oversize/corrupt download, cancellation, delayed Execute and confirmation gates passed");
}
