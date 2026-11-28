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

#include "geofence.h"
#include "device_event.h"
#include "geofence_geometry.h"
#include "objects.h"
#include <math.h>

static uint8_t stored[GEOFENCE_RECORD_SIZE]; static size_t stored_size; static int failure,saves;
static int save(const uint8_t *p,size_t n) {++saves;if(failure)return -1;memcpy(stored,p,n);stored_size=n;return 0;}
static lwm2m_context_t ctx;
static uint8_t create_circle(int id,double lat,double lon,double radius) {
 lwm2m_data_t *d=lwm2m_data_new(3);
 for(int i=0;i<3;++i)d[i].id=i+2;
 lwm2m_data_encode_float(lat,d);lwm2m_data_encode_float(lon,d+1);lwm2m_data_encode_float(radius,d+2);
 lwm2m_uri_t uri;LWM2M_URI_RESET(&uri);uri.objectId=31030;uri.instanceId=id;
 uint8_t *buf=NULL;lwm2m_media_type_t fmt=LWM2M_CONTENT_TLV;
 int n=lwm2m_data_serialize(&uri,3,d,&fmt,&buf);assert(n>0);
 uint8_t rc=object_create(&ctx,&uri,fmt,buf,n);lwm2m_free(buf);lwm2m_data_free(3,d);return rc;
}
static lwm2m_data_t *read_instance(lwm2m_object_t *o,int id,int *n) {
 lwm2m_data_t *d=NULL;*n=0;assert(o->readFunc(&ctx,id,n,&d,o)==COAP_205_CONTENT);return d;
}
static double value(lwm2m_object_t *o,int id,int rid) {
 int n; lwm2m_data_t *d=read_instance(o,id,&n); double v;
 assert(rid<n && d[rid].id==rid);
 if(d[rid].type==LWM2M_TYPE_INTEGER)v=d[rid].value.asInteger;
 else if(d[rid].type==LWM2M_TYPE_BOOLEAN)v=d[rid].value.asBoolean;
 else {assert(d[rid].type==LWM2M_TYPE_FLOAT);v=d[rid].value.asFloat;}
 lwm2m_data_free(n,d);return v;
}
static uint8_t shape(int id,int type,int n,const double *lat,const double *lon,bool create) {
 lwm2m_data_t *d=lwm2m_data_new(3);d[0].id=8;lwm2m_data_encode_int(type,d);
 for(int axis=0;axis<2;++axis) {
  d[axis+1].id=9+axis;lwm2m_data_t *p=lwm2m_data_new(n);
  for(int i=0;i<n;++i) {p[i].id=n-i-1;lwm2m_data_encode_float((axis?lon:lat)[n-i-1],p+i);}
  lwm2m_data_encode_instances(p,n,d+axis+1);
 }
 lwm2m_uri_t uri;LWM2M_URI_RESET(&uri);uri.objectId=31030;uri.instanceId=id;
 lwm2m_media_type_t fmt=LWM2M_CONTENT_TLV;uint8_t *buf=NULL;
 int len=lwm2m_data_serialize(&uri,3,d,&fmt,&buf);assert(len>0);
 uint8_t rc=create?object_create(&ctx,&uri,fmt,buf,len):object_write(&ctx,&uri,fmt,buf,len,true);
 lwm2m_free(buf);lwm2m_data_free(3,d);return rc;
}
static void check_roundtrip(int id,lwm2m_media_type_t fmt) {
 int n; lwm2m_data_t *d=read_instance(&geofence_object,id,&n);
 lwm2m_uri_t uri;LWM2M_URI_RESET(&uri);uri.objectId=31030;uri.instanceId=id;
 uint8_t *buf=NULL;int len=lwm2m_data_serialize(&uri,n,d,&fmt,&buf);assert(len>0);
 lwm2m_data_t *parsed=NULL;int count=lwm2m_data_parse(&uri,buf,len,fmt,&parsed);assert(count==11);
 assert(parsed[9].type==LWM2M_TYPE_MULTIPLE_RESOURCE && parsed[9].value.asChildren.count==4);
 double f; assert(lwm2m_data_decode_float(parsed[9].value.asChildren.array+2,&f) && f==2);
 lwm2m_free(buf);lwm2m_data_free(count,parsed);lwm2m_data_free(n,d);
}
int main(void) {
 geofence_init(save);device_event_init();ctx.objectList=&geofence_object;geofence_object.next=&device_event_object;
 assert(!geofence_object.instanceList);
 assert(create_circle(9,0,0,100)==COAP_201_CREATED);
 assert(create_circle(1,10,10,100)==COAP_201_CREATED);
 assert(geofence_object.instanceList->id==1 && geofence_object.instanceList->next->id==9);
 assert(create_circle(9,0,0,100)==COAP_406_NOT_ACCEPTABLE);
 assert(create_circle(2,NAN,0,100)==COAP_400_BAD_REQUEST);
 assert(create_circle(2,91,0,100)==COAP_400_BAD_REQUEST);
 assert(create_circle(2,0,181,100)==COAP_400_BAD_REQUEST);
 assert(create_circle(2,0,0,0)==COAP_400_BAD_REQUEST);
 lwm2m_watcher_t watcher={.active=true};lwm2m_observed_t observed={.watcherList=&watcher};
 LWM2M_URI_RESET(&observed.uri);observed.uri.objectId=31031;ctx.observedList=&observed;
 geofence_update(&ctx,0,0,100);assert(value(&geofence_object,9,5)==1 && value(&geofence_object,1,5)==0);
 assert(value(&device_event_object,0,0)==0 && !watcher.update); /* Baseline is not an enter. */
 geofence_update(&ctx,0,0.01,101);assert(watcher.update && value(&device_event_object,0,1)==2);
 int count;lwm2m_data_t *ev=read_instance(&device_event_object,0,&count);
 assert(ev[3].type==LWM2M_TYPE_OBJECT_LINK && ev[3].value.asObjLink.objectId==31030 && ev[3].value.asObjLink.objectInstanceId==9);
 assert(ev[2].value.asInteger==101 && ev[4].value.asInteger==0);lwm2m_data_free(count,ev);
 watcher.update=false;geofence_update(&ctx,0,0.02,102);assert(!watcher.update);
 geofence_update(&ctx,0,0,103);assert(value(&device_event_object,1,1)==1);
 geofence_update(&ctx,NAN,0,104);assert(value(&geofence_object,9,6)==103);
 double lat[]={0,0,2,2},lon[]={0,2,2,0};
 assert(shape(3,2,4,lat,lon,true)==COAP_201_CREATED);
 geofence_update(&ctx,1,1,105);assert(value(&geofence_object,3,5)==1 && value(&geofence_object,3,7)==-1);
 geofence_update(&ctx,0,1,106);assert(value(&geofence_object,3,5)==1); /* Inclusive edge. */
 geofence_update(&ctx,3,1,107);assert(value(&geofence_object,3,5)==0);
 check_roundtrip(3,LWM2M_CONTENT_TLV);check_roundtrip(3,LWM2M_CONTENT_SENML_JSON);
 double crosslat[]={0,2,0,2},crosslon[]={0,2,2,0};
 assert(shape(3,2,4,crosslat,crosslon,false)==COAP_400_BAD_REQUEST);
 double line[]={0,1,2}, line2[]={0,1,2};assert(shape(4,2,3,line,line2,true)==COAP_400_BAD_REQUEST);
 assert(shape(4,2,2,lat,lon,true)==COAP_400_BAD_REQUEST);
 double duplicate[]={0,0,2,0};assert(shape(4,2,4,duplicate,lon,true)==COAP_400_BAD_REQUEST);
 double rectlat[]={-1,1},rectlon[]={179,-179};
 assert(shape(4,1,2,rectlat,rectlon,true)==COAP_201_CREATED);
 geofence_update(&ctx,0,180,108);assert(value(&geofence_object,4,5)==1);
 geofence_update(&ctx,0,0,109);assert(value(&geofence_object,4,5)==0);
 double plat[]={-1,-1,1,1},plon[]={179,-179,-179,179};
 assert(shape(5,2,4,plat,plon,true)==COAP_201_CREATED);
 geofence_update(&ctx,0,-180,110);assert(value(&geofence_object,5,5)==1);
 /* A single axis, mismatched counts and duplicate IDs cannot corrupt point pairing. */
 lwm2m_data_t axis={.id=9,.type=LWM2M_TYPE_MULTIPLE_RESOURCE};
 assert(geofence_object.writeFunc(&ctx,3,1,&axis,&geofence_object,LWM2M_WRITE_PARTIAL_UPDATE)==COAP_400_BAD_REQUEST);
 lwm2m_data_t pair[2]={{.id=9,.type=LWM2M_TYPE_MULTIPLE_RESOURCE},{.id=10,.type=LWM2M_TYPE_MULTIPLE_RESOURCE}};
 lwm2m_data_t children[3]={{.id=0},{.id=0},{.id=2}};
 for(int i=0;i<3;++i)lwm2m_data_encode_float(i,children+i);
 for(int i=0;i<2;++i) {pair[i].value.asChildren.count=3;pair[i].value.asChildren.array=children;}
 assert(geofence_object.writeFunc(&ctx,3,2,pair,&geofence_object,LWM2M_WRITE_PARTIAL_UPDATE)==COAP_400_BAD_REQUEST);
 /* Discover exposes the vertex dimensions to generic clients. */
 lwm2m_uri_t uri;LWM2M_URI_RESET(&uri);uri.objectId=31030;uri.instanceId=3;
 uint8_t *links=NULL;size_t length=0;
 assert(object_discover(&ctx,&uri,NULL,&links,&length)==COAP_205_CONTENT);
 char *text=calloc(length+1,1);memcpy(text,links,length);assert(strstr(text,"/31030/3/9>;dim=4"));free(text);free(links);
 /* A model String is opaque after TLV parsing; valid UTF-8 must survive. */
 lwm2m_data_t *name=lwm2m_data_new(1);name->id=0;lwm2m_data_encode_string("Home圈",name);
 uint8_t *name_buf=NULL;lwm2m_media_type_t name_fmt=LWM2M_CONTENT_TLV;
 int name_len=lwm2m_data_serialize(&uri,1,name,&name_fmt,&name_buf);assert(name_len>0);
 assert(object_write(&ctx,&uri,name_fmt,name_buf,name_len,true)==COAP_204_CHANGED);
 free(name_buf);lwm2m_data_free(1,name);
 int name_count;lwm2m_data_t *named=read_instance(&geofence_object,3,&name_count);
 assert(named[0].value.asBuffer.length==strlen("Home圈") && !memcmp(named[0].value.asBuffer.buffer,"Home圈",strlen("Home圈")));
 lwm2m_data_free(name_count,named);
 uint8_t invalid_utf8[]={0xc0,0xaf};lwm2m_data_t bad_name={.id=0,.type=LWM2M_TYPE_OPAQUE};
 bad_name.value.asBuffer.buffer=invalid_utf8;bad_name.value.asBuffer.length=2;
 assert(geofence_object.writeFunc(&ctx,3,1,&bad_name,&geofence_object,LWM2M_WRITE_PARTIAL_UPDATE)==COAP_400_BAD_REQUEST);
 /* Storage errors leave definitions and instance lists unchanged. */
 failure=1;assert(create_circle(6,0,0,1)==COAP_500_INTERNAL_SERVER_ERROR);
 assert(geofence_object.deleteFunc(&ctx,3,&geofence_object)==COAP_500_INTERNAL_SERVER_ERROR);
 lwm2m_data_t d={.id=4};lwm2m_data_encode_float(200,&d);
 assert(geofence_object.writeFunc(&ctx,9,1,&d,&geofence_object,LWM2M_WRITE_PARTIAL_UPDATE)==COAP_500_INTERNAL_SERVER_ERROR);
 assert(value(&geofence_object,9,4)==100);failure=0;
 /* Full replacement requires geometry; optional name/enabled reset to defaults. */
 assert(geofence_object.writeFunc(&ctx,9,1,&d,&geofence_object,LWM2M_WRITE_REPLACE_INSTANCE)==COAP_400_BAD_REQUEST);
 d.id=1;lwm2m_data_encode_bool(false,&d);
 assert(geofence_object.writeFunc(&ctx,9,1,&d,&geofence_object,LWM2M_WRITE_PARTIAL_UPDATE)==COAP_204_CHANGED);
 assert(value(&geofence_object,9,5)==-1);
 assert(geofence_object.deleteFunc(&ctx,1,&geofence_object)==COAP_202_DELETED);
 assert(geofence_object.instanceList->id==3);
 uint8_t snapshot[GEOFENCE_RECORD_SIZE];size_t snapshot_size=stored_size;memcpy(snapshot,stored,stored_size);
 geofence_init(save);assert(geofence_restore(snapshot,snapshot_size)==0);
 assert(value(&geofence_object,9,1)==0 && value(&geofence_object,3,8)==2 && value(&geofence_object,3,5)==-1);
 snapshot[0]^=1;assert(geofence_restore(snapshot,snapshot_size)!=0 && geofence_object.instanceList->id==3);snapshot[0]^=1;
 assert(geofence_restore(snapshot,snapshot_size-1)!=0);
 uint8_t corrupt[GEOFENCE_RECORD_SIZE];memcpy(corrupt,snapshot,snapshot_size);
 corrupt[6+317]=corrupt[6];corrupt[6+318]=corrupt[7]; /* Duplicate persisted instance ID. */
 assert(geofence_restore(corrupt,snapshot_size)!=0);
 memcpy(corrupt,snapshot,snapshot_size);corrupt[6+317+61]=0x7f;corrupt[6+317+62]=0xf8;
 assert(geofence_restore(corrupt,snapshot_size)!=0); /* Nonfinite polygon vertex. */
 lwm2m_watcher_t fence_watcher={.active=true};lwm2m_observed_t fence_observed={.watcherList=&fence_watcher};
 LWM2M_URI_RESET(&fence_observed.uri);fence_observed.uri.objectId=31030;ctx.observedList=&fence_observed;
 for(int i=100;i<104;++i)assert(create_circle(i,0,0,100)==COAP_201_CREATED);
 assert(create_circle(104,0,0,100)==COAP_500_INTERNAL_SERVER_ERROR);
 assert(fence_watcher.update);fence_watcher.update=false;
 assert(geofence_object.deleteFunc(&ctx,100,&geofence_object)==COAP_202_DELETED && fence_watcher.update);
 ctx.observedList=&observed;
 /* Generic events: independent namespaces, optional sources and copied payloads. */
 device_event_init();watcher.update=false;
 lwm2m_watcher_t category_watcher={.active=true};
 lwm2m_observed_t category_observed={.watcherList=&category_watcher,.next=&observed};
 LWM2M_URI_RESET(&category_observed.uri);category_observed.uri.objectId=31031;
 category_observed.uri.instanceId=0;category_observed.uri.resourceId=7;ctx.observedList=&category_observed;
 char payload[]="ready 温度";
 struct device_event_input input={.category="system",.producer="boot",.code=1,
   .time_basis=DEVICE_EVENT_TIME_UPTIME,.timestamp=0,.payload=payload,.payload_length=strlen(payload)};
 assert(device_event_publish(&ctx,&input) && watcher.update && category_watcher.update);
 payload[0]='X'; /* Publication owns a snapshot, not a pointer to producer memory. */
 ev=read_instance(&device_event_object,0,&count);
 assert(count==11 && ev[1].value.asInteger==1 && ev[9].value.asInteger==DEVICE_EVENT_TIME_UPTIME);
 assert(!ev[10].value.asBoolean && ev[3].value.asObjLink.objectId==UINT16_MAX);
 assert(ev[5].value.asBuffer.length==strlen("ready 温度") && !memcmp(ev[5].value.asBuffer.buffer,"ready 温度",strlen("ready 温度")));
 assert(ev[7].value.asBuffer.length==6 && !memcmp(ev[7].value.asBuffer.buffer,"system",6));
 lwm2m_data_free(count,ev);
 input.category="sensor";input.producer="temperature";input.code=1;input.time_basis=DEVICE_EVENT_TIME_UTC;
 input.timestamp=123456789;input.has_source=true;input.source_object=3303;input.source_instance=5;
 input.state=7;input.payload="{\"value\":23.5}";input.payload_length=strlen(input.payload);
 category_watcher.update=false;watcher.update=false;assert(device_event_publish(&ctx,&input) && watcher.update && !category_watcher.update);
 assert(value(&device_event_object,0,0)==1 && value(&device_event_object,1,0)==2);
 assert(value(&device_event_object,1,4)==7 && value(&device_event_object,1,10)==1);
 ev=read_instance(&device_event_object,1,&count);
 assert(ev[3].value.asObjLink.objectId==3303 && ev[3].value.asObjLink.objectInstanceId==5);
 /* Read/encode/decode real generic records through both enabled codecs. */
 for(int codec=0;codec<2;++codec) {
   lwm2m_uri_t event_uri;LWM2M_URI_RESET(&event_uri);event_uri.objectId=31031;event_uri.instanceId=1;
   lwm2m_media_type_t fmt=codec?LWM2M_CONTENT_SENML_JSON:LWM2M_CONTENT_TLV;
   uint8_t *buf=NULL;int length=lwm2m_data_serialize(&event_uri,count,ev,&fmt,&buf);assert(length>0);
   lwm2m_data_t *decoded=NULL;int n=lwm2m_data_parse(&event_uri,buf,length,fmt,&decoded);assert(n==11);
   int64_t code;assert(lwm2m_data_decode_int(decoded+1,&code) && code==1);
   assert(decoded[7].value.asBuffer.length==6 && !memcmp(decoded[7].value.asBuffer.buffer,"sensor",6));
   assert(decoded[8].value.asBuffer.length==11 && !memcmp(decoded[8].value.asBuffer.buffer,"temperature",11));
   bool has_source;assert(lwm2m_data_decode_bool(decoded+10,&has_source) && has_source);
   lwm2m_data_free(n,decoded);free(buf);
 }
 lwm2m_data_free(count,ev);
 input.category="power";input.producer="battery";input.code=42;input.time_basis=DEVICE_EVENT_TIME_UNKNOWN;
 input.timestamp=0;input.has_source=false;input.payload=NULL;input.payload_length=0;
 assert(device_event_publish(NULL,&input)); /* No connected context required. */
 assert(value(&device_event_object,2,1)==42 && value(&device_event_object,2,9)==0 && value(&device_event_object,2,10)==0);
 /* Invalid input cannot consume sequence numbers or trigger Observe. */
 watcher.update=false;
 assert(!device_event_publish(&ctx,NULL));
 struct device_event_input bad=input;bad.category=NULL;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.category="";assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.category="Bad category";assert(!device_event_publish(&ctx,&bad));
 char too_long_token[33];memset(too_long_token,'a',32);too_long_token[32]=0;
 bad=input;bad.producer=too_long_token;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.code=0;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.has_source=true;bad.source_object=UINT16_MAX;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.time_basis=DEVICE_EVENT_TIME_UTC;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.timestamp=1;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.timestamp=-1;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.time_basis=3;assert(!device_event_publish(&ctx,&bad));
 bad=input;bad.payload_length=1;assert(!device_event_publish(&ctx,&bad));
 char large_payload[128];memset(large_payload,'x',sizeof(large_payload));
 bad=input;bad.payload=large_payload;bad.payload_length=128;assert(!device_event_publish(&ctx,&bad));
 const char *invalid_text[]={"\xc0\xaf","\xed\xa0\x80","\xf4\x90\x80\x80","\xe4\xb8","a\0b"};
 const size_t invalid_size[]={2,3,4,2,3};
 for(size_t i=0;i<5;++i) {bad=input;bad.payload=invalid_text[i];bad.payload_length=invalid_size[i];assert(!device_event_publish(&ctx,&bad));}
 assert(!watcher.update && value(&device_event_object,3,0)==0);
 /* Maximum tokens/code and explicit-length, non-NUL-terminated text accepted. */
 char max_token[32];memset(max_token,'a',31);max_token[31]=0;
 input.category=max_token;input.producer=max_token;input.code=UINT16_MAX;
 input.payload=large_payload;input.payload_length=127;
 assert(device_event_publish(&ctx,&input) && value(&device_event_object,3,0)==4);
 /* Fixed slots and bounded eviction remain independent of event category. */
 device_event_init();input.category="system";input.producer="diagnostics";
 input.payload=NULL;input.payload_length=0;
 for(int i=1;i<=20;++i) {input.code=i;assert(device_event_publish(&ctx,&input));}
 assert(value(&device_event_object,0,0)==17 && value(&device_event_object,3,0)==20 && value(&device_event_object,4,0)==5);
 assert(value(&device_event_object,0,6)==4 && value(&device_event_object,0,1)==17);
 assert(!device_event_object.createFunc && !device_event_object.writeFunc && !device_event_object.deleteFunc);
 puts("Real Wakaama codecs/Observe, geofence CRUD/geometry/persistence and generic device event namespaces/sources/time/payload/retention passed");
 return 0;
}
