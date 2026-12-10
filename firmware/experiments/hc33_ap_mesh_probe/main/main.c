/* SPDX-License-Identifier: Apache-2.0 */
#include <string.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mmhalow.h"
#include "mmwlan.h"
#include "nvs_flash.h"
#if defined(HC33_STA_PING) && HC33_STA_PING
#include "ping/ping_sock.h"
#include "lwip/ip_addr.h"
static SemaphoreHandle_t ping_done;
static void ping_end(esp_ping_handle_t handle,void *arg)
{
    uint32_t sent=0,received=0;
    esp_ping_get_profile(handle,ESP_PING_PROF_REQUEST,&sent,sizeof(sent));
    esp_ping_get_profile(handle,ESP_PING_PROF_REPLY,&received,sizeof(received));
    ESP_LOGI("hc33_probe","IP PING sent=%lu received=%lu result=%s",
             (unsigned long)sent,(unsigned long)received,sent==8&&received==8?"PASS":"FAIL");
    xSemaphoreGive(ping_done);
}
static void ping_ap(esp_netif_t *netif)
{
    ping_done=xSemaphoreCreateBinary();if(!ping_done)return;
    esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG();
    IP_ADDR4(&cfg.target_addr,10,88,0,1);cfg.count=8;cfg.interval_ms=250;cfg.timeout_ms=1000;
    cfg.interface=esp_netif_get_netif_impl_index(netif);
    esp_ping_callbacks_t cb={.on_ping_end=ping_end};esp_ping_handle_t session=NULL;
    int rc=esp_ping_new_session(&cfg,&cb,&session);
    if(!rc)rc=esp_ping_start(session);
    if(rc || xSemaphoreTake(ping_done,pdMS_TO_TICKS(15000))!=pdTRUE)
        ESP_LOGE("hc33_probe","IP PING failed or timed out: %d",rc);
    if(session){esp_ping_stop(session);esp_ping_delete_session(session);}
    vSemaphoreDelete(ping_done);
}
#endif
static const char *tag = "hc33_probe";
static const char ap_name[] = "EZ-AP-MESH-TEST";
static SemaphoreHandle_t scanned, associated;
static bool found_ap;
/* Called only on received Beacons from the associated AP by the native
 * UMAC path. No AP configuration values or expected period enter this parser. */
void mmwlan_hc33_observe_beacon_ies(const uint8_t *ies, uint32_t ies_len)
{
    static unsigned samples;
    static uint32_t previous_ms;
    if (samples >= 40) return;
    uint32_t now_ms = (uint32_t)(xTaskGetTickCount()*portTICK_PERIOD_MS);
    uint32_t delta_ms = previous_ms ? now_ms-previous_ms : 0;
    previous_ms = now_ms;
    ++samples;
    for (size_t off=0; ies && off+2 <= ies_len;) {
        size_t len=ies[off+1];
        if (len > ies_len-off-2) break;
        if (ies[off] == 5 && len >= 2) {
            ESP_LOGI(tag,"RX Beacon: sample=%u DTIM_count=%u DTIM_period=%u delta_ms=%lu",
              samples,ies[off+2],ies[off+3],(unsigned long)delta_ms);
            return;
        }
        off += len+2;
    }
    ESP_LOGI(tag,"RX Beacon: sample=%u IE_bytes=%lu no_TIM",samples,(unsigned long)ies_len);
}
static void scan_done(enum mmwlan_scan_state state, void *ctx)
{
    ESP_LOGI(tag, "Scan completed state=%d", state);
    xSemaphoreGive(scanned);
}
static void scan_rx(const struct mmwlan_scan_result *entry, void *ctx)
{
    if (entry->ssid_len == sizeof(ap_name)-1 &&
        !memcmp(entry->ssid, ap_name, sizeof(ap_name)-1)) {
        found_ap = true;
        ESP_LOGI(tag, "Target AP found: RSSI=%d bandwidth=%u MHz", entry->rssi, entry->op_bw_mhz);
        ESP_LOGI(tag, "Air scan beacon interval=%u TU", entry->beacon_interval);
        bool tim_seen = false;
        for (size_t off=0; entry->ies && off+2 <= entry->ies_len;) {
            size_t len=entry->ies[off+1];
            if (len > entry->ies_len-off-2) {
                ESP_LOGW(tag,"Truncated IE; no further TIM parsing"); break;
            }
            /* IEEE/S1G TIM starts with DTIM count and period after IE header. */
            if (entry->ies[off] == 5 && len >= 2) {
                ESP_LOGI(tag,"Air TIM: DTIM count=%u period=%u",
                  entry->ies[off+2],entry->ies[off+3]);
                tim_seen = true;
            }
            off += len+2;
        }
        if (!tim_seen) ESP_LOGI(tag,"Scan frame has no TIM IE; DTIM air confirmation unavailable");
    }
    /* Native STA scan can filter mesh beacons: absence is not mesh failure. */
}
static void sta_status(enum mmwlan_sta_state state)
{
    ESP_LOGI(tag, "STA association state=%d", state);
    if (state == MMWLAN_STA_CONNECTED) xSemaphoreGive(associated);
}
void app_main(void)
{
    ESP_LOGI(tag, "HC33 AP probe; US915; Bluetooth disabled; no provisioning/NVS writes");
    ESP_ERROR_CHECK(nvs_flash_init()); /* Never erase persisted data on errors. */
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_init());
    scanned = xSemaphoreCreateBinary(); associated = xSemaphoreCreateBinary();
    if (!scanned || !associated) return;
    int rc = mmhalow_init(NULL);
    ESP_LOGI(tag, "Native HaLow init result=%d", rc);
    if (rc) return;
#if defined(HC33_STA_PING) && HC33_STA_PING
    esp_netif_t *netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if(!netif){ESP_LOGE(tag,"HaLow netif missing");return;}
    int dhcp=esp_netif_dhcpc_stop(netif);
    if(dhcp!=ESP_OK && dhcp!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED){ESP_LOGE(tag,"DHCP stop failed: %d",dhcp);return;}
    esp_netif_ip_info_t ip={0};IP4_ADDR(&ip.ip,10,88,0,2);IP4_ADDR(&ip.gw,10,88,0,1);IP4_ADDR(&ip.netmask,255,255,255,0);
    ESP_ERROR_CHECK(esp_netif_set_ip_info(netif,&ip));
#endif
    struct mmhalow_scan_args args = { .complete_cb=scan_done, .rx_cb=scan_rx };
    rc = mmhalow_scan(&args);
    if (rc || xSemaphoreTake(scanned,pdMS_TO_TICKS(20000)) != pdTRUE) {
        ESP_LOGE(tag,"Scan failed or timed out: %d",rc); return;
    }
    if (!found_ap) { ESP_LOGW(tag,"Target AP not observed; no association attempted"); return; }
    mmhalow_wifi_config_t conf = { .sta=MMWLAN_STA_ARGS_INIT };
    memcpy(conf.sta.ssid, ap_name, sizeof(ap_name)-1);
    conf.sta.ssid_len=sizeof(ap_name)-1; conf.sta.security_type=MMWLAN_OPEN;
    rc=mmhalow_set_config(WIFI_IF_STA,&conf);
    if (!rc) rc=mmhalow_connect(sta_status);
    if (rc || xSemaphoreTake(associated,pdMS_TO_TICKS(30000)) != pdTRUE) {
        ESP_LOGE(tag,"AP association failed/timed out: %d",rc);
        mmwlan_sta_disable(); return;
    }
    ESP_LOGI(tag,"AP ASSOCIATION PASS; DHCP/IP traffic and Mesh peering are separate checks");
#if defined(HC33_STA_PING) && HC33_STA_PING
    ping_ap(netif);
#endif
}
