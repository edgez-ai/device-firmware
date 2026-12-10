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


#include "radar_update.h"
#include "device_event.h"
static struct radar_update_status backend;
static int events;
void radar_ota_init(void) {memset(&backend,0,sizeof(backend));}
void radar_ota_snapshot(struct radar_update_status *s) {*s=backend;}
bool radar_ota_supported(void) {return true;}
int radar_ota_start(const char *u) {assert(!strncmp(u,"https://",8));if(backend.busy)return -16;backend.state=1;backend.busy=true;backend.result=0;return 0;}
int radar_ota_apply(void) {if(backend.state!=2 || backend.busy)return -16;backend.state=3;backend.busy=true;return 0;}
int radar_ota_cancel(bool reset) {if(backend.state==3)return -16;backend.state=0;backend.result=reset?0:10;backend.package[0]=0;return 0;}
bool device_event_publish(lwm2m_context_t *ctx,const struct device_event_input *e) {(void)ctx;assert(e->source_object==33629 && e->source_instance==0);++events;return true;}
static lwm2m_context_t ctx;
static int resource(int rid) {
 lwm2m_data_t *d=lwm2m_data_new(1);d->id=rid;int n=1;
 assert(radar_update_object.readFunc(&ctx,0,&n,&d,&radar_update_object)==COAP_205_CONTENT);
 int v=d->value.asInteger;lwm2m_data_free(n,d);return v;
}
static void text(int rid,const char *want) {
 lwm2m_data_t *d=lwm2m_data_new(1);d->id=rid;int n=1;
 assert(radar_update_object.readFunc(&ctx,0,&n,&d,&radar_update_object)==COAP_205_CONTENT);
 assert(d->type==LWM2M_TYPE_STRING && d->value.asBuffer.length==strlen(want) && !memcmp(d->value.asBuffer.buffer,want,strlen(want)));
 uint8_t *wire=NULL;lwm2m_media_type_t format=LWM2M_CONTENT_TLV;
 assert(lwm2m_data_serialize(NULL,n,d,&format,&wire)>0);lwm2m_free(wire);lwm2m_data_free(n,d);
}
static int write_uri(const char *u) {
 lwm2m_data_t *d=lwm2m_data_new(1);d->id=1;lwm2m_data_encode_string(u,d);
 int rc=radar_update_object.writeFunc(&ctx,0,1,d,&radar_update_object,LWM2M_WRITE_REPLACE_RESOURCES);lwm2m_data_free(1,d);return rc;
}
static int execute(int id) {return radar_update_object.executeFunc(&ctx,0,id,NULL,0,&radar_update_object);}
int main(void) {
 radar_update_init();assert(radar_update_object.objID==33629 && resource(3)==0 && resource(5)==0);
 text(14,"uart.iwrl6432.meta_image1");text(15,"");assert(execute(2)==COAP_405_METHOD_NOT_ALLOWED);
 assert(write_uri("http://host/fw")==COAP_400_BAD_REQUEST);assert(write_uri("https://user@host/fw")==COAP_400_BAD_REQUEST);
 lwm2m_watcher_t watcher={.active=true};lwm2m_observed_t observed={.watcherList=&watcher};
 LWM2M_URI_RESET(&observed.uri);observed.uri.objectId=33629;observed.uri.instanceId=0;ctx.observedList=&observed;
 assert(write_uri("https://host/radar.pkg")==COAP_204_CHANGED && resource(3)==1 && watcher.update && events==1);
 assert(execute(2)==COAP_405_METHOD_NOT_ALLOWED);
 assert(write_uri("")==COAP_204_CHANGED && resource(3)==0 && resource(5)==0 && radar_update_busy());
 backend.busy=false;assert(write_uri("https://host/radar.pkg")==COAP_204_CHANGED);
 backend.state=2;backend.busy=false;strcpy(backend.package,"radar-v1");watcher.update=false;radar_update_step(&ctx);assert(watcher.update);text(7,"radar-v1");
 assert(execute(2)==COAP_204_CHANGED && resource(3)==3);assert(execute(10)==COAP_405_METHOD_NOT_ALLOWED);
 backend.state=0;backend.result=1;backend.busy=false;strcpy(backend.current,"radar-v1");radar_update_step(&ctx);assert(resource(5)==1);text(15,"radar-v1");
 observed.uri.resourceId=15;watcher.update=false;
 backend.result=8;strcpy(backend.current,"actual-fallback");radar_update_step(&ctx);
 assert(watcher.update && resource(5)==8);text(15,"actual-fallback");
 assert(execute(10)==COAP_204_CHANGED && resource(5)==10);
 assert(write_uri("")==COAP_204_CHANGED && resource(5)==0);
 int n=1;lwm2m_data_t *d=lwm2m_data_new(1);d->id=3;assert(radar_update_object.readFunc(&ctx,1,&n,&d,&radar_update_object)==COAP_404_NOT_FOUND);lwm2m_data_free(n,d);
 ctx.observedList=NULL;puts("external radar AFU model/TLV/Observe/state/cancel passed");return 0;
}
