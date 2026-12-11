/* SPDX-License-Identifier: Apache-2.0
 * Explicit, bounded open-Mesh peer. No production service/provisioning/NVS writes.
 */
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "nvs_flash.h"
#include "edgez_rf_api.h"
#include "edgez_umac_mesh_runtime.h"
#include "edgez_diagnostics.h"
#include "shared_policy.h"
#include "beacon_parser.h"
#ifndef HC33_MESH_PEER_SECONDS
#define HC33_MESH_PEER_SECONDS 180
#endif
static const char *tag="hc33_mesh_peer";
static struct edgez_umac_mesh_runtime runtime;
static struct edgez_rf_backend_ops radio;
static uint8_t beacon[384];static size_t beacon_len;static bool enabled;
static unsigned ap_beacons,mesh_beacons,ap_tim10,jetson_beacons,s1g_beacons;
extern int hc33_mesh_discovery_rx(bool enable);
static atomic_uint tx_complete,tx_failed,restarts,dropped;
/* Driver callbacks borrow packets. Copy into a bounded queue so runtime peer
 * state, timers and radio commands are always owned by this application task. */
static struct edgez_umac observer;
static QueueHandle_t events;
struct peer_event {bool tx;struct edgez_umac_rx_frame rx;struct edgez_umac_tx_status status;uint8_t bytes[768];};
static void queue_rx(void *ctx,const struct edgez_umac_rx_frame *f)
{
    (void)ctx;struct peer_event e={0};
    if(f->length>sizeof(e.bytes) || (f->length&&!f->data)){atomic_fetch_add(&dropped,1);return;}
    e.rx=*f;if(f->length)memcpy(e.bytes,f->data,f->length);
    if(xQueueSend(events,&e,0)!=pdTRUE)atomic_fetch_add(&dropped,1);
}
static void queue_tx(void *ctx,const struct edgez_umac_tx_status *s)
{
    (void)ctx;struct peer_event e={.tx=true};
    if(s->frame_length>sizeof(e.bytes) || (s->frame_length&&!s->frame)){atomic_fetch_add(&dropped,1);return;}
    e.status=*s;if(s->frame_length)memcpy(e.bytes,s->frame,s->frame_length);
    if(xQueueSend(events,&e,0)!=pdTRUE)atomic_fetch_add(&dropped,1);
}

static void diagnostic(void *ctx,enum edgez_diagnostic_level level,const char *component,const char *message)
{
    (void)ctx;
    /* Periodic counters cover discovery. Do not block the radio/application
     * queues on two UART log lines for every S1G/legacy Beacon. */
    if(!strcmp(component,"tx") && strstr(message,"subtype=8 "))return;
    if(!strcmp(component,"rx")) {
        const char *fc_text=strstr(message,"fc=0x");
        if(fc_text) {
            unsigned long fc=strtoul(fc_text+5,NULL,16);
            if((fc&0xfcU)==0x80U || (fc&0xffU)==0x1cU)return;
        }
        if(strstr(message,"beacon peer="))return;
    }
    ESP_LOGI(tag,"core[%s] %s",component,message);(void)level;
}
static int set_template(void *ctx,uint16_t vif,const struct edgez_rf_beacon_template *frame)
{
    (void)ctx;(void)vif;if(!frame){beacon_len=0;return 0;}
    if(frame->frame_length>sizeof(beacon))return -1;
    memcpy(beacon,frame->frame,frame->frame_length);beacon_len=frame->frame_length;
    return shared_debug_beacon(beacon,beacon_len)?0:-1;
}
static int set_beaconing(void *ctx,uint16_t vif,bool start)
{(void)ctx;(void)vif;enabled=start;return 0;}
static void status(void *ctx,const struct edgez_umac_tx_status *s)
{(void)ctx;atomic_fetch_add(&tx_complete,1);if(s->status_flags&EDGEZ_RF_TX_STATUS_FAILED)atomic_fetch_add(&tx_failed,1);}
static void restart(void *ctx){(void)ctx;atomic_fetch_add(&restarts,1);}
static int unsupported(void *ctx,const struct edgez_umac_rx_frame *f)
{
    (void)ctx;static unsigned logged;
    if(logged++<6 && f->length>=2)ESP_LOGI(tag,"unsupported RX fc=%02x%02x bytes=%u vif=%u",f->data[1],f->data[0],(unsigned)f->length,f->vif_id);
    return 0;
}
void app_main(void)
{
    ESP_LOGI(tag,"DIAGNOSTIC open Mesh US914.5/1MHz ID=EZ-MESH-TEST; no keys or forwarding");
    ESP_ERROR_CHECK(nvs_flash_init()); /* Preserve existing device data. */
    edgez_diagnostics_set_sink(diagnostic,NULL);edgez_diagnostics_set_level(EDGEZ_DIAGNOSTIC_DEBUG);
    int rc=edgez_rf_platform_init();if(rc){ESP_LOGE(tag,"platform rc=%d",rc);return;}
    radio=*edgez_rf_driver_ops();radio.name="HC33 source open-Mesh peer";
    radio.set_beacon_template=set_template;radio.set_beaconing=set_beaconing;
    struct edgez_umac_mesh_runtime_config cfg={.radio=&radio,.country_code="US",
        .channel={914500000,1,1,0},.mesh_id=SHARED_MESH_ID,.mesh_id_length=sizeof(SHARED_MESH_ID)-1,
        .beacon_interval_tu=100,.dtim_period=10,.mcs=0,.attempts=2,.secure=false,
        .events={.unsupported=unsupported,.tx_status=status,.hardware_restart_required=restart}};
    events=xQueueCreate(64,sizeof(struct peer_event));if(!events){ESP_LOGE(tag,"event queue allocation failed");return;}
    static const struct edgez_umac_event_ops observer_ops={.rx_frame=queue_rx,.tx_status=queue_tx,.hardware_restart_required=restart};
    rc=edgez_umac_mesh_runtime_init(&runtime,&cfg);
    if(!rc)rc=edgez_umac_attach_observer(&observer,&observer_ops,NULL);
    if(!rc)rc=edgez_rf_bind_umac(&observer);
    if(!rc)rc=edgez_umac_mesh_runtime_start(&runtime);
    ESP_LOGI(tag,"runtime_start rc=%d running=%d vif=%u last_driver=%d",rc,runtime.running,runtime.umac.vif_id,runtime.umac.last_driver_status);
    if(rc){edgez_rf_unbind_umac();edgez_umac_detach_observer(&observer);vQueueDelete(events);return;}
#if defined(HC33_MESH_DISCOVERY_RX) && HC33_MESH_DISCOVERY_RX
    rc=hc33_mesh_discovery_rx(true);
    ESP_LOGI(tag,"same-channel discovery receive filter rc=%d; no scan job/hop/probe",rc);
    if(rc) {edgez_umac_mesh_runtime_stop(&runtime);edgez_rf_unbind_umac();edgez_umac_detach_observer(&observer);vQueueDelete(events);return;}
#endif
    uint32_t start=xTaskGetTickCount()*portTICK_PERIOD_MS,next=0,summary=0,sequence=0;
    ESP_LOGI(tag,"window seconds=%u initial_ms=%lu",(unsigned)HC33_MESH_PEER_SECONDS,(unsigned long)start);
    while(!atomic_load(&restarts)) {
        uint32_t now=xTaskGetTickCount()*portTICK_PERIOD_MS;
#if HC33_MESH_PEER_SECONDS > 0
        if((uint32_t)(now-start)>=HC33_MESH_PEER_SECONDS*1000U)break;
#endif
        struct peer_event e;
        if(xQueueReceive(events,&e,pdMS_TO_TICKS(20))==pdTRUE) {
            if(e.tx){e.status.frame=e.bytes;edgez_umac_dispatch_tx_status(&runtime.umac,&e.status);}
            else {
                e.rx.data=e.bytes;
                struct hc33_beacon b;
                if(e.rx.frequency_hz==914500000 && e.rx.bandwidth_mhz==1 && hc33_parse_beacon(e.rx.data,e.rx.length,&b)==1) {
                    if(b.ap_source && (b.ap_id||b.cssid_present)){ap_beacons++;ap_tim10+=b.tim&&b.dtim_period==10;}
                    if(b.mesh_source&&b.mesh_id)mesh_beacons++;
                    if(b.kind==HC33_S1G_BEACON)s1g_beacons++;
                    static const uint8_t jetson[6]={0x0e,0xbf,0x74,0,0x22,0xe1};
                    if(b.mesh_id && !memcmp(b.source,jetson,6))jetson_beacons++;
                }
                edgez_umac_dispatch_rx_frame(&runtime.umac,&e.rx);
            }
        }
        edgez_umac_mesh_runtime_tick(&runtime,now);
        if(enabled && (int32_t)(now-next)>=0) {
            ++sequence;beacon[22]=(uint8_t)(sequence<<4);beacon[23]=(uint8_t)(sequence>>4);
            struct edgez_umac_tx_request tx={.token=0x20000+sequence,.frame=beacon,.frame_length=beacon_len,
                .frame_type=EDGEZ_UMAC_TX_MANAGEMENT,.mcs=0,.attempts=1,.bandwidth_mhz=1,.no_ack=true,.immediate_status=true};
            rc=edgez_umac_transmit(&runtime.umac,&tx);if(rc)ESP_LOGW(tag,"Beacon submit rc=%d",rc);next=now+103;
        }
        if((int32_t)(now-summary)>=0) {
            unsigned candidates=0,established=0;
            for(unsigned i=0;i<EDGEZ_MESH_CANDIDATE_CAPACITY;i++)candidates+=runtime.candidates.entries[i].valid;
            for(unsigned i=0;i<EDGEZ_UMAC_MAX_PEERS;i++)established+=runtime.peering_manager.slots[i].in_use && runtime.peering_manager.slots[i].peering.state==EDGEZ_PEERING_ESTABLISHED;
            ESP_LOGI(tag,"Mesh candidates=%u allocated=%u established=%u transitions=%u failures=%u",candidates,(unsigned)edgez_umac_peer_count(&runtime.umac),established,runtime.peering_manager.transitions,runtime.peering_manager.operation_failures);
            ESP_LOGI(tag,"AIR AP=%u AP_TIM10=%u MESH=%u",ap_beacons,ap_tim10,mesh_beacons);
            ESP_LOGI(tag,"DISCOVERY S1G=%u JETSON_MESH=%u",s1g_beacons,jetson_beacons);
            ESP_LOGI(tag,"TX complete=%u failed=%u restarts=%u queue_drop=%u",atomic_load(&tx_complete),atomic_load(&tx_failed),atomic_load(&restarts),atomic_load(&dropped));summary=now+10000;
        }

    }
#if defined(HC33_MESH_DISCOVERY_RX) && HC33_MESH_DISCOVERY_RX
    ESP_LOGI(tag,"discovery receive filter stop rc=%d",hc33_mesh_discovery_rx(false));
#endif
    rc=edgez_umac_mesh_runtime_stop(&runtime);edgez_rf_unbind_umac();
    edgez_umac_detach_observer(&observer);vQueueDelete(events);
    ESP_LOGI(tag,"configured stop rc=%d",rc);
}
