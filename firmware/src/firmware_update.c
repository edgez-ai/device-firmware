/* SPDX-License-Identifier: Apache-2.0 */
#include "firmware_update.h"
#include <string.h>
static int state, result;
static char package_uri[256];
static bool cancel_pending;
static int64_t reboot_at, healthy_since=-1;
static lwm2m_list_t instance={.id=0};
static void changed(lwm2m_context_t *ctx,int rid) {
    if (!ctx) return;
    lwm2m_uri_t uri;LWM2M_URI_RESET(&uri);uri.objectId=5;uri.instanceId=0;uri.resourceId=rid;
    lwm2m_resource_value_changed(ctx,&uri);
}
void firmware_update_init(void) {
    state=FW_IDLE;result=fw_backend_init();package_uri[0]=0;cancel_pending=false;
    reboot_at=0;healthy_since=-1;
}
bool firmware_update_busy(void) { return state!=FW_IDLE || cancel_pending; }
void firmware_update_step(lwm2m_context_t *ctx,bool registered) {
    int previous=state, old_result=result, r=FW_INITIAL;
    int platform=fw_backend_poll(&r);
    if (state==FW_IDLE && r==FW_FAILED && !cancel_pending) result=r;
    if (cancel_pending && platform==FW_IDLE) cancel_pending=false;
    if (state==FW_DOWNLOADING) {
        if (platform==FW_DOWNLOADED && !cancel_pending) state=FW_DOWNLOADED;
        else if (platform==FW_IDLE) {state=FW_IDLE;result=cancel_pending ? FW_INITIAL : r;cancel_pending=false;}
    }
    if (state==FW_UPDATING && fw_backend_now_ms()>=reboot_at) {
        reboot_at=INT64_MAX;fw_backend_reboot();
        /* A reboot backend returning is a failure, never a completed update. */
        state=FW_IDLE;result=FW_FAILED;
    }
    if (registered && state==FW_IDLE) {
        if (healthy_since<0) healthy_since=fw_backend_now_ms();
        if (fw_backend_now_ms()-healthy_since>=30000) {
            int confirmed=fw_backend_confirm();
            if (confirmed!=FW_INITIAL) result=confirmed;
        }
    } else healthy_since=-1;
    if (previous!=state) changed(ctx,3);
    if (old_result!=result) changed(ctx,5);
}
static uint8_t discover(lwm2m_context_t *ctx,uint16_t id,int *count,lwm2m_data_t **data,lwm2m_object_t *obj) {
    (void)ctx;(void)obj;
    if (id) return COAP_404_NOT_FOUND;
    static const uint16_t ids[]={0,1,2,3,5,8,9};
    if (!*count) {
        *data=lwm2m_data_new(7);if (!*data) return COAP_500_INTERNAL_SERVER_ERROR;
        *count=7;for (int i=0;i<7;++i)(*data)[i].id=ids[i];
    }
    for (int i=0;i<*count;++i) {
        uint16_t rid=(*data)[i].id;
        if (rid!=0 && rid!=1 && rid!=2 && rid!=3 && rid!=5 && rid!=8 && rid!=9) return COAP_404_NOT_FOUND;
        if (rid==8) {
            int n=fw_backend_supported()?1:0;
            lwm2m_data_t *child=n?lwm2m_data_new(1):NULL;
            if (n && !child) return COAP_500_INTERNAL_SERVER_ERROR;
            if (n) {child->id=0;lwm2m_data_encode_int(3,child);} /* HTTPS */
            lwm2m_data_encode_instances(child,n,&(*data)[i]);
        }
    }
    return COAP_205_CONTENT;
}
static uint8_t read_fw(lwm2m_context_t *ctx,uint16_t id,int *count,lwm2m_data_t **data,lwm2m_object_t *obj) {
    if (!*count) {
        if (id) return COAP_404_NOT_FOUND;
        *data=lwm2m_data_new(5);if (!*data) return COAP_500_INTERNAL_SERVER_ERROR;
        const int ids[]={1,3,5,8,9};*count=5;for(int i=0;i<5;++i)(*data)[i].id=ids[i];
    }
    uint8_t rc=discover(ctx,id,count,data,obj);if (rc!=COAP_205_CONTENT) return rc;
    for(int i=0;i<*count;++i) switch((*data)[i].id) {
    case 0:case 2:return COAP_405_METHOD_NOT_ALLOWED;
    case 1:lwm2m_data_encode_string(package_uri,&(*data)[i]);break;
    case 3:lwm2m_data_encode_int(state,&(*data)[i]);break;
    case 5:lwm2m_data_encode_int(result,&(*data)[i]);break;
    case 9:lwm2m_data_encode_int(0,&(*data)[i]);break; /* Pull only. */
    }
    return rc;
}
static int uri_error(const uint8_t *p,size_t n) {
    if (n>255 || !p || n<9) return FW_INVALID_URI;
    for(size_t i=0;i<n;++i) if(p[i]<=32 || p[i]>=127 || p[i]=='#' || p[i]=='@' || p[i]=='\\') return FW_INVALID_URI;
    const char scheme[]="https://";
    for(size_t i=0;i<8;++i) {
        unsigned c=p[i];if(c>='A' && c<='Z')c+='a'-'A';
        if(c!=(unsigned)scheme[i])return memchr(p,':',n)?FW_UNSUPPORTED_PROTOCOL:FW_INVALID_URI;
    }
    size_t end=8;while(end<n && p[end]!='/' && p[end]!='?')++end;
    size_t at=8;
    if(at==end)return FW_INVALID_URI;
    if(p[at]=='[') {
        ++at;size_t begin=at;bool colon=false;
        while(at<end && p[at]!=']') {
            unsigned c=p[at++];if(c==':')colon=true;
            else if(!((c>='0' && c<='9')||(c>='a' && c<='f')||(c>='A' && c<='F')||c=='.'))return FW_INVALID_URI;
        }
        if(at==begin || at==end || !colon)return FW_INVALID_URI;
        ++at;
    } else {
        size_t begin=at;
        while(at<end && p[at]!=':') {
            unsigned c=p[at++];
            if(!((c>='0' && c<='9')||(c>='a' && c<='z')||(c>='A' && c<='Z')||c=='.'||c=='-'))return FW_INVALID_URI;
        }
        if(at==begin)return FW_INVALID_URI;
    }
    if(at<end) {
        if(p[at++]!=':' || at==end)return FW_INVALID_URI;
        unsigned port=0;size_t digits=0;
        while(at<end) {
            unsigned c=p[at++];if(c<'0'||c>'9'||++digits>5)return FW_INVALID_URI;
            port=port*10+c-'0';
        }
        if(!port || port>65535)return FW_INVALID_URI;
    }
    return 0;
}
static uint8_t write_fw(lwm2m_context_t *ctx,uint16_t id,int count,lwm2m_data_t *data,lwm2m_object_t *obj,lwm2m_write_type_t type) {
    (void)obj;(void)type;
    if(id) return COAP_404_NOT_FOUND;
    if(count!=1 || !data) return COAP_400_BAD_REQUEST;
    uint16_t rid=data->id;
    if(rid!=0 && rid!=1) return rid==2 || rid==3 || rid==5 || rid==8 || rid==9 ? COAP_405_METHOD_NOT_ALLOWED : COAP_404_NOT_FOUND;
    if(data->type!=LWM2M_TYPE_STRING && data->type!=LWM2M_TYPE_OPAQUE) return COAP_400_BAD_REQUEST;
    size_t n=data->value.asBuffer.length;const uint8_t *p=data->value.asBuffer.buffer;
    bool reset=(rid==1 && !n)||(rid==0 && n==1 && p && !p[0]);
    if(state==FW_UPDATING) return COAP_405_METHOD_NOT_ALLOWED;
    if(reset) {
        fw_backend_cancel();package_uri[0]=0;result=FW_INITIAL;
        cancel_pending=cancel_pending || state==FW_DOWNLOADING;state=FW_IDLE;
        changed(ctx,1);changed(ctx,3);changed(ctx,5);return COAP_204_CHANGED;
    }
    if(rid==0) return COAP_405_METHOD_NOT_ALLOWED; /* Push intentionally unsupported. */
    if(state!=FW_IDLE || cancel_pending) return COAP_503_SERVICE_UNAVAILABLE;
    int error=uri_error(p,n);
    if(error) {result=error;changed(ctx,5);return COAP_400_BAD_REQUEST;}
    memcpy(package_uri,p,n);memcpy(package_uri,"https://",8);package_uri[n]=0;result=FW_INITIAL;
    error=fw_backend_start(package_uri);
    if(error) {state=FW_IDLE;result=error;}else state=FW_DOWNLOADING;
    changed(ctx,1);changed(ctx,3);changed(ctx,5);
    return COAP_204_CHANGED; /* Download errors are reported in standard Result. */
}
static uint8_t execute_fw(lwm2m_context_t *ctx,uint16_t id,uint16_t rid,uint8_t *args,int length,lwm2m_object_t *obj) {
    (void)args;(void)obj;
    if(id || (rid!=0 && rid!=1 && rid!=2 && rid!=3 && rid!=5 && rid!=8 && rid!=9)) return COAP_404_NOT_FOUND;
    if(rid!=2) return COAP_405_METHOD_NOT_ALLOWED;
    if(length) return COAP_400_BAD_REQUEST;
    if(state!=FW_DOWNLOADED || cancel_pending) return COAP_405_METHOD_NOT_ALLOWED;
    result=FW_INITIAL;int error=fw_backend_prepare();
    if(error) {state=FW_DOWNLOADED;result=error;changed(ctx,3);changed(ctx,5);return COAP_500_INTERNAL_SERVER_ERROR;}
    state=FW_UPDATING;reboot_at=fw_backend_now_ms()+2000;
    changed(ctx,3);changed(ctx,5);return COAP_204_CHANGED;
}
lwm2m_object_t firmware_update_object={.objID=5,.instanceList=&instance,.readFunc=read_fw,
    .discoverFunc=discover,.writeFunc=write_fw,.executeFunc=execute_fw};
