/* SPDX-License-Identifier: Apache-2.0 */
#include "geofence.h"
#include "geofence_geometry.h"
#include "device_event.h"
#include <stdio.h>
#include <math.h>
#include <string.h>

struct definition { uint16_t id; bool enabled; char name[32]; double lat, lon, radius; struct geofence_geometry geometry; };
struct fence { struct definition def; bool used; int state; double distance; int64_t timestamp; };
static struct fence fences[GEOFENCE_MAX_INSTANCES];
static lwm2m_list_t nodes[GEOFENCE_MAX_INSTANCES];
static geofence_save_fn persist;
static bool have_fix;
static double last_lat, last_lon;
static int64_t last_timestamp;
static const uint8_t magic[5] = {'E','Z','G','F',1};
_Static_assert(sizeof(double) == 8, "Geofence storage requires IEEE754 binary64");

static bool coordinates(double lat, double lon) {
    return isfinite(lat) && isfinite(lon) && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
}
static bool valid(const struct definition *d) {
    return d->id != UINT16_MAX && coordinates(d->lat, d->lon) &&
        isfinite(d->radius) && d->radius > 0 && d->radius <= 20000000 && geofence_geometry_valid(&d->geometry);
}
static int find(uint16_t id) {
    for (int i=0; i<GEOFENCE_MAX_INSTANCES; ++i) if (fences[i].used && fences[i].def.id==id) return i;
    return -1;
}
static void relink(void) {
    geofence_object.instanceList = NULL;
    for (int i=0; i<GEOFENCE_MAX_INSTANCES; ++i) {
        if (!fences[i].used) continue;
        nodes[i].id = fences[i].def.id;
        lwm2m_list_t **p = &geofence_object.instanceList;
        while (*p && (*p)->id < nodes[i].id) p = &(*p)->next;
        nodes[i].next = *p; *p = &nodes[i];
    }
}
void geofence_init(geofence_save_fn save) {
    memset(fences, 0, sizeof(fences));
    persist = save; have_fix = false; relink();
}
static void put_double(uint8_t *p, double value) {
    uint64_t bits; memcpy(&bits, &value, 8);
    for (int i=0; i<8; ++i) p[i] = (uint8_t)(bits >> (56-i*8));
}
static double get_double(const uint8_t *p) {
    uint64_t bits=0; double value;
    for (int i=0; i<8; ++i) bits = (bits<<8) | p[i];
    memcpy(&value, &bits, 8); return value;
}
/* Build a complete new snapshot before exposing any mutation. */
static int save_change(int slot, const struct definition *replacement) {
    static uint8_t record[GEOFENCE_RECORD_SIZE];
    memset(record,0,sizeof(record));
    memcpy(record, magic, sizeof(magic));
    size_t used=6;
    for (int i=0; i<GEOFENCE_MAX_INSTANCES; ++i) {
        const struct definition *d = i==slot ? replacement : fences[i].used ? &fences[i].def : NULL;
        if (!d) continue;
        uint8_t *p = record+used;
        p[0]=(uint8_t)(d->id>>8); p[1]=(uint8_t)d->id; p[2]=d->enabled;
        memcpy(p+3,d->name,32);
        put_double(p+35,d->lat); put_double(p+43,d->lon); put_double(p+51,d->radius);
        p[59]=d->geometry.shape; p[60]=d->geometry.count;
        for (int n=0;n<16;++n) { put_double(p+61+n*16,d->geometry.lat[n]); put_double(p+69+n*16,d->geometry.lon[n]); }
        ++record[5]; used+=317;
    }
    return persist ? persist(record, used) : -1;
}
int geofence_restore(const uint8_t *record, size_t length) {
    static struct fence restored[GEOFENCE_MAX_INSTANCES];
    memset(restored,0,sizeof(restored));
    if (!record || length<6 || memcmp(record,magic,5) || record[5]>GEOFENCE_MAX_INSTANCES ||
        length != 6+(size_t)record[5]*317) return -1;
    for (int i=0; i<record[5]; ++i) {
        const uint8_t *p=record+6+i*317;
        struct definition *d=&restored[i].def;
        d->id=((uint16_t)p[0]<<8)|p[1]; d->enabled=p[2]!=0;
        memcpy(d->name,p+3,32); d->lat=get_double(p+35); d->lon=get_double(p+43); d->radius=get_double(p+51);
        d->geometry.shape=p[59]; d->geometry.count=p[60];
        for (int n=0;n<16;++n) {d->geometry.lat[n]=get_double(p+61+n*16);d->geometry.lon[n]=get_double(p+69+n*16);}
        if (p[2]>1 || !memchr(d->name,0,32) || !valid(d)) return -1;
        for (int j=0; j<i; ++j) if (restored[j].def.id==d->id) return -1;
        restored[i].used=true; restored[i].state=-1; restored[i].distance=-1;
    }
    memcpy(fences,restored,sizeof(fences)); have_fix=false; relink(); return 0;
}
static void notify(lwm2m_context_t *ctx, uint16_t id, uint16_t resource) {
    if (!ctx) return;
    lwm2m_uri_t uri; LWM2M_URI_RESET(&uri);
    uri.objectId=GEOFENCE_OBJECT_ID; uri.instanceId=id; uri.resourceId=resource;
    lwm2m_resource_value_changed(ctx,&uri);
}
static void evaluate(struct fence *f) {
    f->state=-1; f->distance=-1; f->timestamp=0;
    if (!f->def.enabled || !have_fix) return;
    const double rad=0.017453292519943295;
    double a=sin((last_lat-f->def.lat)*rad/2), b=sin((last_lon-f->def.lon)*rad/2);
    double h=a*a+cos(f->def.lat*rad)*cos(last_lat*rad)*b*b;
    h=fmax(0,fmin(1,h));
    f->distance=6371008.8*2*atan2(sqrt(h),sqrt(1-h));
    f->state=f->def.geometry.shape ? geofence_geometry_contains(&f->def.geometry,last_lat,last_lon) : f->distance<=f->def.radius;
    if (f->def.geometry.shape) f->distance=-1;
    f->timestamp=last_timestamp;
}
void geofence_update(lwm2m_context_t *ctx, double lat, double lon, int64_t timestamp) {
    if (!coordinates(lat,lon) || timestamp<=0) return;
    have_fix=true; last_lat=lat; last_lon=lon; last_timestamp=timestamp;
    for (int i=0; i<GEOFENCE_MAX_INSTANCES; ++i) {
        struct fence *f=&fences[i]; if (!f->used) continue;
        int state=f->state; double distance=f->distance; int64_t time=f->timestamp;
        evaluate(f);
        if (state!=f->state) {
            notify(ctx,f->def.id,5);
            if (state>=0 && f->state>=0) {
                char payload[128];
                snprintf(payload,sizeof(payload),"{\"lat\":%.8f,\"lon\":%.8f}",lat,lon);
                const struct device_event_input event={
                    .category="geofence",.producer="geofence",.code=f->state ? 1 : 2,
                    .time_basis=DEVICE_EVENT_TIME_UTC,.timestamp=timestamp,.has_source=true,
                    .source_object=GEOFENCE_OBJECT_ID,.source_instance=f->def.id,.state=f->state,
                    .payload=payload,.payload_length=strlen(payload)};
                device_event_publish(ctx,&event);
            }
        }
        if (time!=f->timestamp) notify(ctx,f->def.id,6);
        if (distance!=f->distance) notify(ctx,f->def.id,7);
    }
}
static uint8_t discover(lwm2m_context_t *ctx, uint16_t id, int *count, lwm2m_data_t **data, lwm2m_object_t *object) {
    (void)ctx; (void)object;
    if (find(id)<0) return COAP_404_NOT_FOUND;
    if (!*count) {
        *data=lwm2m_data_new(11); if (!*data) return COAP_500_INTERNAL_SERVER_ERROR;
        *count=11; for (int i=0;i<11;++i) (*data)[i].id=i;
    }
    for (int i=0;i<*count;++i) {
        if ((*data)[i].id>10) return COAP_404_NOT_FOUND;
        if ((*data)[i].id>=9) {
            int n=fences[find(id)].def.geometry.count;
            lwm2m_data_t *children=n ? lwm2m_data_new(n) : NULL;
            if (n && !children) return COAP_500_INTERNAL_SERVER_ERROR;
            for (int j=0;j<n;++j) children[j].id=j;
            lwm2m_data_encode_instances(children,n,&(*data)[i]);
        }
    }
    return COAP_205_CONTENT;
}
static uint8_t read_fence(lwm2m_context_t *ctx, uint16_t id, int *count, lwm2m_data_t **data, lwm2m_object_t *object) {
    uint8_t rc=discover(ctx,id,count,data,object); if (rc!=COAP_205_CONTENT) return rc;
    struct fence *f=&fences[find(id)];
    for (int i=0;i<*count;++i) {
        lwm2m_data_t *d=&(*data)[i];
        switch (d->id) {
        case 0: lwm2m_data_encode_string(f->def.name,d); break;
        case 1: lwm2m_data_encode_bool(f->def.enabled,d); break;
        case 2: lwm2m_data_encode_float(f->def.lat,d); break;
        case 3: lwm2m_data_encode_float(f->def.lon,d); break;
        case 4: lwm2m_data_encode_float(f->def.radius,d); break;
        case 5: lwm2m_data_encode_int(f->state,d); break;
        case 6: lwm2m_data_encode_int(f->timestamp,d); break;
        case 7: lwm2m_data_encode_float(f->distance,d); break;
        case 8: lwm2m_data_encode_int(f->def.geometry.shape,d); break;
        case 9: case 10: {
            int n=f->def.geometry.count;
            lwm2m_data_t *children=d->value.asChildren.array;
            for (int j=0;j<n;++j) lwm2m_data_encode_float(d->id==9 ? f->def.geometry.lat[j] : f->def.geometry.lon[j],&children[j]);
            break;
        }
        }
    }
    return rc;
}
/* TLV has no scalar type tags: model-defined String arrives as Opaque. */
static bool utf8(const uint8_t *text, size_t size) {
    for (size_t i=0;i<size;) {
        uint32_t c=text[i++]; unsigned extra;
        if (c<0x80) continue;
        if (c>=0xc2 && c<=0xdf) {extra=1;c&=0x1f;}
        else if (c>=0xe0 && c<=0xef) {extra=2;c&=0x0f;}
        else if (c>=0xf0 && c<=0xf4) {extra=3;c&=7;}
        else return false;
        if (size-i<extra) return false;
        for (unsigned j=0;j<extra;++j) {
            uint8_t b=text[i++]; if ((b&0xc0)!=0x80) return false; c=(c<<6)|(b&0x3f);
        }
        if ((extra==2 && c<0x800) || (extra==3 && c<0x10000) ||
            (c>=0xd800 && c<=0xdfff) || c>0x10ffff) return false;
    }
    return true;
}
static uint8_t decode(struct definition *d, int count, lwm2m_data_t *data, bool complete) {
    unsigned seen=0;
    int point_counts[2]={-1,-1};
    if (count<=0 || !data) return COAP_400_BAD_REQUEST;
    for (int i=0;i<count;++i) {
        uint16_t id=data[i].id;
        if (id>10) return COAP_404_NOT_FOUND;
        if (id>=5 && id<=7) return COAP_405_METHOD_NOT_ALLOWED;
        if (seen & (1u<<id)) return COAP_400_BAD_REQUEST;
        seen|=1u<<id;
        if (id>=9) {
            if (data[i].type!=LWM2M_TYPE_MULTIPLE_RESOURCE || data[i].value.asChildren.count>16 ||
                (data[i].value.asChildren.count && !data[i].value.asChildren.array)) return COAP_400_BAD_REQUEST;
            int n=data[i].value.asChildren.count; point_counts[id-9]=n;
            double *values=id==9 ? d->geometry.lat : d->geometry.lon;
            memset(values,0,16*sizeof(double)); unsigned points=0;
            for (int j=0;j<n;++j) {
                lwm2m_data_t *point=&data[i].value.asChildren.array[j];
                if (point->id>=n || (points & (1u<<point->id)) || !lwm2m_data_decode_float(point,&values[point->id])) return COAP_400_BAD_REQUEST;
                points|=1u<<point->id;
            }
        } else if (id==8) {
            int64_t shape;
            if (!lwm2m_data_decode_int(&data[i],&shape) || shape<0 || shape>2) return COAP_400_BAD_REQUEST;
            d->geometry.shape=shape;
        } else if (id==0) {
            if ((data[i].type!=LWM2M_TYPE_STRING && data[i].type!=LWM2M_TYPE_OPAQUE) || data[i].value.asBuffer.length>31 ||
                (data[i].value.asBuffer.length && (!data[i].value.asBuffer.buffer ||
                 memchr(data[i].value.asBuffer.buffer,0,data[i].value.asBuffer.length) ||
                 !utf8(data[i].value.asBuffer.buffer,data[i].value.asBuffer.length)))) return COAP_400_BAD_REQUEST;
            memset(d->name,0,sizeof(d->name));
            if (data[i].value.asBuffer.length) memcpy(d->name,data[i].value.asBuffer.buffer,data[i].value.asBuffer.length);
        } else if (id==1) {
            if (!lwm2m_data_decode_bool(&data[i],&d->enabled)) return COAP_400_BAD_REQUEST;
        } else {
            double value;
            if (!lwm2m_data_decode_float(&data[i],&value) || !isfinite(value)) return COAP_400_BAD_REQUEST;
            if (id==2) d->lat=value; else if (id==3) d->lon=value; else d->radius=value;
        }
    }
    /* Vertex resources always travel together and replace whole coordinate arrays. */
    if ((point_counts[0]>=0 || point_counts[1]>=0) && point_counts[0]!=point_counts[1]) return COAP_400_BAD_REQUEST;
    if (point_counts[0]>=0) d->geometry.count=point_counts[0];
    if (complete && ((!d->geometry.shape && (seen & 28)!=28) ||
        (d->geometry.shape && (seen & 1536)!=1536))) return COAP_400_BAD_REQUEST;
    return valid(d) ? COAP_204_CHANGED : COAP_400_BAD_REQUEST;
}
static uint8_t write_fence(lwm2m_context_t *ctx, uint16_t id, int count, lwm2m_data_t *data,
                           lwm2m_object_t *object, lwm2m_write_type_t type) {
    (void)object;
    int slot=find(id); if (slot<0) return COAP_404_NOT_FOUND;
    bool complete=type==LWM2M_WRITE_REPLACE_INSTANCE;
    struct definition d=complete ? (struct definition){.id=id,.enabled=true,.radius=1} : fences[slot].def;
    uint8_t rc=decode(&d,count,data,complete); if (rc!=COAP_204_CHANGED) return rc;
    if (save_change(slot,&d)) return COAP_500_INTERNAL_SERVER_ERROR;
    fences[slot].def=d; evaluate(&fences[slot]);
    for (int r=0;r<11;++r) notify(ctx,id,r);
    return COAP_204_CHANGED;
}
static void membership_changed(lwm2m_context_t *ctx) {
    if (!ctx) return;
    lwm2m_uri_t uri; LWM2M_URI_RESET(&uri); uri.objectId=GEOFENCE_OBJECT_ID;
    lwm2m_resource_value_changed(ctx,&uri);
}
static uint8_t create(lwm2m_context_t *ctx, uint16_t id, int count, lwm2m_data_t *data, lwm2m_object_t *object) {
    (void)ctx; (void)object;
    if (id==UINT16_MAX) return COAP_400_BAD_REQUEST;
    if (find(id)>=0) return COAP_406_NOT_ACCEPTABLE;
    int slot=0; while (slot<GEOFENCE_MAX_INSTANCES && fences[slot].used) ++slot;
    if (slot==GEOFENCE_MAX_INSTANCES) return COAP_500_INTERNAL_SERVER_ERROR;
    struct definition d={.id=id,.enabled=true,.radius=1};
    uint8_t rc=decode(&d,count,data,true); if (rc!=COAP_204_CHANGED) return rc;
    if (save_change(slot,&d)) return COAP_500_INTERNAL_SERVER_ERROR;
    fences[slot].def=d; fences[slot].used=true; evaluate(&fences[slot]); relink(); membership_changed(ctx);
    return COAP_201_CREATED;
}
static uint8_t delete(lwm2m_context_t *ctx, uint16_t id, lwm2m_object_t *object) {
    (void)ctx; (void)object;
    int slot=find(id); if (slot<0) return COAP_404_NOT_FOUND;
    if (save_change(slot,NULL)) return COAP_500_INTERNAL_SERVER_ERROR;
    memset(&fences[slot],0,sizeof(fences[slot])); relink(); membership_changed(ctx); return COAP_202_DELETED;
}
lwm2m_object_t geofence_object={.objID=GEOFENCE_OBJECT_ID,.readFunc=read_fence,.discoverFunc=discover,
    .writeFunc=write_fence,.createFunc=create,.deleteFunc=delete};
