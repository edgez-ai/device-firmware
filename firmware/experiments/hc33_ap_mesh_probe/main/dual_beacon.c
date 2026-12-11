/* SPDX-License-Identifier: Apache-2.0 */
#include "beacon_parser.h"
#include "raw_observe.h"
#include <string.h>
#include <stdatomic.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mmhalow.h"
#define FRAME_MAX 768
struct raw_frame {uint32_t time_ms;uint16_t size,original,freq,channel;int16_t rssi;uint8_t bw,bad,vif;uint8_t bytes[FRAME_MAX];};
static QueueHandle_t frames;
static atomic_uint drops;
static const char *tag="dual_beacon";
extern int mmwlan_hc33_monitor_start(void);
extern int mmwlan_hc33_monitor_detail(unsigned field);
/* Borrowed data from native driver context: copy into a bounded queue only. */
void mmwlan_hc33_raw_observe(const uint8_t *data,size_t n,uint16_t freq,uint8_t bw,
                            int16_t rssi,uint16_t channel,uint8_t vif,bool bad)
{
    if(!frames) return;
    /* Single native RX task owns staging; avoid a large driver-task stack frame. */
    static struct raw_frame f;
    f.time_ms=(uint32_t)(xTaskGetTickCount()*portTICK_PERIOD_MS);
    f.size=n<FRAME_MAX?n:FRAME_MAX;f.original=n;f.freq=freq;f.bw=bw;
    f.rssi=rssi;f.channel=channel;f.bad=bad;f.vif=vif;
    memcpy(f.bytes,data,f.size);
    if(xQueueSend(frames,&f,0)!=pdTRUE) atomic_fetch_add(&drops,1);
}
static void evidence(const struct raw_frame *f,const struct hc33_beacon *b,const char *role)
{
    uint8_t bytes[192];size_t n=f->size<sizeof(bytes)?f->size:sizeof(bytes);memcpy(bytes,f->bytes,n);
    /* Samples are target management headers/IEs only; redact all MAC fields. */
    if(b->kind==HC33_S1G_BEACON) memset(bytes+4,0,6);else memset(bytes+4,0,18);
    for(size_t p=0;p<n;p+=48) {
        char hex[97];size_t count=n-p<48?n-p:48;
        for(size_t i=0;i<count;i++) {static const char h[]="0123456789abcdef";hex[2*i]=h[bytes[p+i]>>4];hex[2*i+1]=h[bytes[p+i]&15];}
        hex[count*2]=0;ESP_LOGI(tag,"SAMPLE role=%s offset=%u hex=%s",role,(unsigned)p,hex);
    }
}
void app_main(void)
{
    ESP_LOGI(tag,"Passive dual Beacon observer; US 914.5 MHz / 1 MHz; no association or NVS erase");
    ESP_ERROR_CHECK(nvs_flash_init());ESP_ERROR_CHECK(esp_event_loop_create_default());ESP_ERROR_CHECK(esp_netif_init());
    frames=xQueueCreate(32,sizeof(struct raw_frame));if(!frames) {ESP_LOGE(tag,"RX queue allocation failed");return;}
    int rc=mmhalow_init(NULL);ESP_LOGI(tag,"Native init rc=%d",rc);if(rc)return;
    rc=mmwlan_hc33_monitor_start();ESP_LOGI(tag,"MONITOR start rc=%d firmware=%d vif=%d",rc,mmwlan_hc33_monitor_detail(0),mmwlan_hc33_monitor_detail(1));if(rc) {ESP_LOGE(tag,"Raw monitor unavailable; no negative Beacon conclusion is valid");return;}
    unsigned mpm[2][3]={{0}};
    unsigned total=0,bad=0,other_freq=0,malformed=0,ap=0,mesh=0,unknown=0,legacy=0,s1g=0,tim10=0;
    uint32_t start=xTaskGetTickCount()*portTICK_PERIOD_MS,next=0;
    while((uint32_t)(xTaskGetTickCount()*portTICK_PERIOD_MS-start)<180000) {
        struct raw_frame f;
        if(xQueueReceive(frames,&f,pdMS_TO_TICKS(200))==pdTRUE) {
            total++;
            if(f.bad) {bad++;continue;}
            if(f.freq!=9145 || f.bw!=1) {other_freq++;continue;}
            /* Passive evidence before infrastructure/Beacon filtering. Only
             * the two explicit bench senders' unprotected MPM headers/IEs. */
            static const uint8_t senders[2][6]={{0x50,0x37,0xcd,0xf3,0x5b,0xb6},{0x0e,0xbf,0x74,0,0x22,0xe1}};
            if(f.size==f.original && f.size>=26 && f.bytes[0]==0xd0 &&
               !(f.bytes[1]&0x40) && f.bytes[24]==15 && f.bytes[25]>=1 && f.bytes[25]<=3) {
                for(unsigned who=0;who<2;who++) if(!memcmp(f.bytes+10,senders[who],6)) {
                    unsigned action=f.bytes[25], count=++mpm[who][action-1];
                    if(count<=3) ESP_LOGI(tag,"MPM sender=%s action=%u seq=%u len=%u rssi=%d",
                        who?"JETSON":"NRF",action,(unsigned)((f.bytes[22]|f.bytes[23]<<8)>>4),f.size,f.rssi);
                    if(count==1) {struct hc33_beacon header={0};evidence(&f,&header,who?"MPM_JETSON":"MPM_NRF");}
                }
            }
            struct hc33_beacon b;int parsed=hc33_parse_beacon(f.bytes,f.size,&b);
            if(parsed<0 || f.size!=f.original) {
                malformed++;
                if(malformed<=2) {
                    ESP_LOGW(tag,"Malformed/truncated Beacon fc=%04x len=%u kind=%u IE_offset=%u",b.fc,f.original,b.kind,(unsigned)b.ie_offset);
                    if(b.ap_source||b.mesh_source)evidence(&f,&b,"MALFORMED_TARGET");
                }
                continue;
            }
            if(!parsed) {if(total<=3)ESP_LOGI(tag,"RAW non-Beacon fc=%04x len=%u channel=%u",b.fc,f.original,f.channel);continue;}
            if(b.kind==HC33_S1G_BEACON)s1g++;else legacy++;
            bool is_mesh=b.mesh_id||(!b.ap_id&&b.mesh_source);
            bool is_ap=!is_mesh&&(b.ap_source||b.ap_id);
            const char *role=is_mesh?"MESH":is_ap?"AP":"OTHER";
            unsigned sample=is_mesh?++mesh:is_ap?++ap:++unknown;
            if(is_ap&&b.tim&&b.dtim_period==10)tim10++;
            if((is_ap||is_mesh)&&sample<=40) {
                ESP_LOGI(tag,"BEACON role=%s kind=%s n=%u fc=%04x len=%u vif=%u rssi=%d time_ms=%lu",
                    role,b.kind==HC33_S1G_BEACON?"S1G":"LEGACY",sample,b.fc,f.original,f.vif,f.rssi,(unsigned long)f.time_ms);
                ESP_LOGI(tag,"IDENTITY AP_src=%u MESH_src=%u AP_id=%u MESH_id=%u",b.ap_source,b.mesh_source,b.ap_id,b.mesh_id);
                ESP_LOGI(tag,"DETAIL role=%s cssid=%u TIM=%u count=%u period=%u",
                    role,b.cssid_present,b.tim,b.dtim_count,b.dtim_period);
                if(sample<=2)evidence(&f,&b,role);
            }
        }
        uint32_t now=xTaskGetTickCount()*portTICK_PERIOD_MS;
        if(now>=next) {
            ESP_LOGI(tag,"COUNTS raw=%u AP=%u MESH=%u other=%u legacy=%u s1g=%u tim10=%u",total,ap,mesh,unknown,legacy,s1g,tim10);
            ESP_LOGI(tag,"MPM_COUNTS NRF=%u/%u/%u JETSON=%u/%u/%u",mpm[0][0],mpm[0][1],mpm[0][2],mpm[1][0],mpm[1][1],mpm[1][2]);
            ESP_LOGI(tag,"ERRORS crc=%u malformed=%u wrong_channel=%u queue_drop=%u",bad,malformed,other_freq,atomic_load(&drops));next=now+10000;
        }
    }
    ESP_LOGI(tag,"Capture window ended; passive receiver remains until restored");
}
