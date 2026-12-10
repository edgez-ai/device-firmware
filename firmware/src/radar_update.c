/* SPDX-License-Identifier: Apache-2.0 */
#include "radar_update.h"
#include "device_event.h"
#include <string.h>
static struct radar_update_status last;
static char uri[256];
static lwm2m_list_t instance={.id=0};
static const uint16_t resources[]={0,1,2,3,5,6,7,8,9,10,14,15};
void radar_update_init(void) {memset(&last,0,sizeof(last));uri[0]=0;radar_ota_init();radar_ota_snapshot(&last);}
bool radar_update_busy(void) {struct radar_update_status s;radar_ota_snapshot(&s);return s.busy || s.state!=0;}
static void changed(lwm2m_context_t *ctx,int rid) {
 if(!ctx)return;
 lwm2m_uri_t u;LWM2M_URI_RESET(&u);u.objectId=33629;u.instanceId=0;u.resourceId=rid;lwm2m_resource_value_changed(ctx,&u);
}
void radar_update_step(lwm2m_context_t *ctx) {
 struct radar_update_status s;radar_ota_snapshot(&s);
 if(s.state!=last.state)changed(ctx,3);
 if(s.result!=last.result)changed(ctx,5);
 if(strcmp(s.current,last.current))changed(ctx,15);
 if(strcmp(s.package,last.package))changed(ctx,7);
 if(s.state!=last.state || s.result!=last.result) {
  struct device_event_input e={.category="firmware",.producer="radar_ota",.code=(uint16_t)(s.result?100+s.result:1+s.state),
   .has_source=true,.source_object=33629,.source_instance=0,.state=s.state,.payload=s.recovery?"ROM recovery required":"IWRL6432",.time_basis=DEVICE_EVENT_TIME_UNKNOWN};
  e.payload_length=strlen(e.payload);device_event_publish(ctx,&e);
 }
 last=s;
}
static uint8_t discover(lwm2m_context_t *ctx,uint16_t id,int *n,lwm2m_data_t **data,lwm2m_object_t *obj) {
 (void)ctx;(void)obj;if(id)return COAP_404_NOT_FOUND;
 if(!*n) {*n=sizeof(resources)/sizeof(*resources);*data=lwm2m_data_new(*n);if(!*data)return COAP_500_INTERNAL_SERVER_ERROR;for(int i=0;i<*n;++i)(*data)[i].id=resources[i];}
 for(int i=0;i<*n;++i) {
  bool found=false;for(unsigned j=0;j<sizeof(resources)/sizeof(*resources);++j)if((*data)[i].id==resources[j])found=true;
  if(!found)return COAP_404_NOT_FOUND;
  if((*data)[i].id==8) {bool supported=radar_ota_supported();lwm2m_data_t *c=supported?lwm2m_data_new(1):NULL;if(supported&&!c)return COAP_500_INTERNAL_SERVER_ERROR;if(c){c->id=0;lwm2m_data_encode_int(3,c);}lwm2m_data_encode_instances(c,supported?1:0,*data+i);}
 }
 return COAP_205_CONTENT;
}
static uint8_t read_model(lwm2m_context_t *ctx,uint16_t id,int *n,lwm2m_data_t **data,lwm2m_object_t *obj) {
 if(!*n) {const uint16_t ids[]={1,3,5,6,7,8,9,14,15};*n=9;*data=lwm2m_data_new(9);if(!*data)return COAP_500_INTERNAL_SERVER_ERROR;for(int i=0;i<9;++i)(*data)[i].id=ids[i];}
 uint8_t rc=discover(ctx,id,n,data,obj);if(rc!=COAP_205_CONTENT)return rc;
 struct radar_update_status s;radar_ota_snapshot(&s);
 for(int i=0;i<*n;++i)switch((*data)[i].id) {
 case 1:lwm2m_data_encode_string(uri,*data+i);break;
 case 3:lwm2m_data_encode_int(s.state,*data+i);break;
 case 5:lwm2m_data_encode_int(s.result,*data+i);break;
 case 6:lwm2m_data_encode_string(s.package[0]?"IWRL6432 META_IMAGE1":"",*data+i);break;
 case 7:lwm2m_data_encode_string(s.package,*data+i);break;
 case 8:break;
 case 9:lwm2m_data_encode_int(0,*data+i);break;
 case 14:lwm2m_data_encode_string("uart.iwrl6432.meta_image1",*data+i);break;
 case 15:lwm2m_data_encode_string(s.current,*data+i);break;
 default:return COAP_405_METHOD_NOT_ALLOWED;
 }
 return COAP_205_CONTENT;
}
static bool valid_uri(const uint8_t *p,size_t n) {
 if(n<9 || n>255 || memcmp(p,"https://",8))return false;
 for(size_t i=0;i<n;++i)if(p[i]<=32 || p[i]>=127 || p[i]=='@' || p[i]=='#' || p[i]=='\\')return false;
 return true;
}
static uint8_t write_model(lwm2m_context_t *ctx,uint16_t id,int n,lwm2m_data_t *data,lwm2m_object_t *obj,lwm2m_write_type_t type) {
 (void)obj;(void)type;if(id)return COAP_404_NOT_FOUND;
 if(n!=1)return COAP_400_BAD_REQUEST;
 const lwm2m_data_t *d=data;
 if(d->id!=0 && d->id!=1)return COAP_405_METHOD_NOT_ALLOWED;
 if(d->type!=LWM2M_TYPE_STRING && d->type!=LWM2M_TYPE_OPAQUE)return COAP_400_BAD_REQUEST;
 size_t len=d->value.asBuffer.length;const uint8_t *p=d->value.asBuffer.buffer;
 bool reset=d->id==1?!len:(len==1 && p && !p[0]);
 if(reset) {if(radar_ota_cancel(true))return COAP_405_METHOD_NOT_ALLOWED;uri[0]=0;changed(ctx,1);radar_update_step(ctx);return COAP_204_CHANGED;}
 if(d->id==0)return COAP_405_METHOD_NOT_ALLOWED; /* Pull-only; no partial opaque buffering. */
 if(!p || !valid_uri(p,len))return COAP_400_BAD_REQUEST;
 if(radar_update_busy())return COAP_400_BAD_REQUEST;
 char next[256];memcpy(next,p,len);next[len]=0;
 int rc=radar_ota_start(next);if(rc)return rc==-16?COAP_400_BAD_REQUEST:COAP_503_SERVICE_UNAVAILABLE;
 memcpy(uri,next,len+1);changed(ctx,1);radar_update_step(ctx);return COAP_204_CHANGED;
}
static uint8_t execute(lwm2m_context_t *ctx,uint16_t id,uint16_t rid,uint8_t *p,int len,lwm2m_object_t *obj) {
 (void)obj;if(id)return COAP_404_NOT_FOUND;
 if(rid==10) {if(len)return COAP_400_BAD_REQUEST;if(radar_ota_cancel(false))return COAP_405_METHOD_NOT_ALLOWED;radar_update_step(ctx);return COAP_204_CHANGED;}
 if(rid!=2)return COAP_405_METHOD_NOT_ALLOWED;
 /* No linked components. AFU argument0 without value means this component. */
 if(len && !(len==1 && p && p[0]=='0'))return COAP_400_BAD_REQUEST;
 if(radar_ota_apply())return COAP_405_METHOD_NOT_ALLOWED;
 radar_update_step(ctx);return COAP_204_CHANGED;
}
lwm2m_object_t radar_update_object={.objID=33629,.instanceList=&instance,.readFunc=read_model,.writeFunc=write_model,.executeFunc=execute,.discoverFunc=discover};
