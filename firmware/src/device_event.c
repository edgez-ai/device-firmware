/* SPDX-License-Identifier: Apache-2.0 */
#include "device_event.h"
#include <string.h>
struct event {
    int64_t sequence, timestamp;
    uint16_t code, object, instance;
    int32_t state;
    enum device_event_time_basis time_basis;
    bool has_source;
    char category[DEVICE_EVENT_TOKEN_MAX+1], producer[DEVICE_EVENT_TOKEN_MAX+1];
    char payload[DEVICE_EVENT_PAYLOAD_MAX+1];
};
static struct event events[DEVICE_EVENT_CAPACITY];
static lwm2m_list_t nodes[DEVICE_EVENT_CAPACITY];
static int64_t sequence;
static bool token(const char *text, size_t *length) {
    if (!text || text[0]<'a' || text[0]>'z') return false;
    for (size_t i=1;i<=DEVICE_EVENT_TOKEN_MAX;++i) {
        unsigned char c=text[i];
        if (!c) {*length=i;return true;}
        if (!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='_' || c=='.' || c=='-')) return false;
    }
    return false;
}
static bool utf8(const char *text, size_t size) {
    if (size && !text) return false;
    for (size_t i=0;i<size;) {
        uint32_t c=(unsigned char)text[i++]; unsigned extra;
        if (!c) return false;
        if (c<0x80) continue;
        if (c>=0xc2 && c<=0xdf) {extra=1;c&=0x1f;}
        else if (c>=0xe0 && c<=0xef) {extra=2;c&=0x0f;}
        else if (c>=0xf0 && c<=0xf4) {extra=3;c&=7;}
        else return false;
        if (size-i<extra) return false;
        for (unsigned j=0;j<extra;++j) {
            unsigned char b=text[i++];
            if ((b&0xc0)!=0x80) return false;
            c=(c<<6)|(b&0x3f);
        }
        if ((extra==2 && c<0x800) || (extra==3 && c<0x10000) ||
            (c>=0xd800 && c<=0xdfff) || c>0x10ffff) return false;
    }
    return true;
}
void device_event_init(void) {
    memset(events,0,sizeof(events)); sequence=0;
    for (int i=0;i<DEVICE_EVENT_CAPACITY;++i) {
        nodes[i].id=i; nodes[i].next=i+1<DEVICE_EVENT_CAPACITY ? &nodes[i+1] : NULL;
        events[i].object=events[i].instance=UINT16_MAX;
    }
    device_event_object.instanceList=nodes;
}
bool device_event_publish(lwm2m_context_t *ctx, const struct device_event_input *input) {
    size_t category_length, producer_length;
    if (!input || !input->code || !token(input->category,&category_length) ||
        !token(input->producer,&producer_length) || input->payload_length>DEVICE_EVENT_PAYLOAD_MAX ||
        !utf8(input->payload,input->payload_length) || sequence==INT64_MAX ||
        input->timestamp<0 || input->time_basis<DEVICE_EVENT_TIME_UNKNOWN || input->time_basis>DEVICE_EVENT_TIME_UPTIME ||
        (input->time_basis==DEVICE_EVENT_TIME_UNKNOWN && input->timestamp!=0) ||
        (input->time_basis==DEVICE_EVENT_TIME_UTC && input->timestamp==0) ||
        (input->has_source && (input->source_object==UINT16_MAX || input->source_instance==UINT16_MAX))) return false;
    /* Build a complete record first, including when callers reuse their buffers. */
    struct event next={.sequence=sequence+1,.timestamp=input->timestamp,.code=input->code,
        .state=input->state,.time_basis=input->time_basis,.has_source=input->has_source,
        .object=input->has_source ? input->source_object : UINT16_MAX,
        .instance=input->has_source ? input->source_instance : UINT16_MAX};
    memcpy(next.category,input->category,category_length);
    memcpy(next.producer,input->producer,producer_length);
    if (input->payload_length) memcpy(next.payload,input->payload,input->payload_length);
    int slot=sequence%DEVICE_EVENT_CAPACITY;
    events[slot]=next; ++sequence;
    if (ctx) for (int r=0;r<11;++r) {
        if (r==6) continue; /* Global eviction count changes only after capacity. */
        lwm2m_uri_t uri; LWM2M_URI_RESET(&uri);
        uri.objectId=DEVICE_EVENT_OBJECT_ID; uri.instanceId=slot; uri.resourceId=r;
        lwm2m_resource_value_changed(ctx,&uri);
    }
    if (ctx && sequence>DEVICE_EVENT_CAPACITY) for (int i=0;i<DEVICE_EVENT_CAPACITY;++i) {
        lwm2m_uri_t uri; LWM2M_URI_RESET(&uri);
        uri.objectId=DEVICE_EVENT_OBJECT_ID; uri.instanceId=i; uri.resourceId=6;
        lwm2m_resource_value_changed(ctx,&uri);
    }
    return true;
}
static uint8_t discover(lwm2m_context_t *ctx,uint16_t id,int *count,lwm2m_data_t **data,lwm2m_object_t *object) {
    (void)ctx; (void)object;
    if (id>=DEVICE_EVENT_CAPACITY) return COAP_404_NOT_FOUND;
    if (!*count) {
        *data=lwm2m_data_new(11); if (!*data) return COAP_500_INTERNAL_SERVER_ERROR;
        *count=11; for (int i=0;i<11;++i) (*data)[i].id=i;
    }
    for (int i=0;i<*count;++i) if ((*data)[i].id>10) return COAP_404_NOT_FOUND;
    return COAP_205_CONTENT;
}
static uint8_t read_event(lwm2m_context_t *ctx,uint16_t id,int *count,lwm2m_data_t **data,lwm2m_object_t *object) {
    uint8_t rc=discover(ctx,id,count,data,object); if (rc!=COAP_205_CONTENT) return rc;
    struct event *e=&events[id];
    for (int i=0;i<*count;++i) {
        lwm2m_data_t *d=&(*data)[i];
        switch (d->id) {
        case 0: lwm2m_data_encode_int(e->sequence,d);break;
        case 1: lwm2m_data_encode_int(e->code,d);break;
        case 2: lwm2m_data_encode_int(e->timestamp,d);break;
        case 3: lwm2m_data_encode_objlink(e->object,e->instance,d);break;
        case 4: lwm2m_data_encode_int(e->state,d);break;
        case 5: lwm2m_data_encode_string(e->payload,d);break;
        case 6: lwm2m_data_encode_int(sequence>DEVICE_EVENT_CAPACITY ? sequence-DEVICE_EVENT_CAPACITY : 0,d);break;
        case 7: lwm2m_data_encode_string(e->category,d);break;
        case 8: lwm2m_data_encode_string(e->producer,d);break;
        case 9: lwm2m_data_encode_int(e->time_basis,d);break;
        case 10: lwm2m_data_encode_bool(e->has_source,d);break;
        }
    }
    return rc;
}
lwm2m_object_t device_event_object={.objID=DEVICE_EVENT_OBJECT_ID,.readFunc=read_event,.discoverFunc=discover};
