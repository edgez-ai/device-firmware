/* SPDX-License-Identifier: Apache-2.0 */
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mmhalow.h"
#include "mmwlan.h"
#include "nvs_flash.h"
#if HC33_STA_UART
#include "driver/uart.h"
#include "sta_credentials.h"
static struct sta_credentials credentials;
static bool receive_credentials(void)
{
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0,512,0,0,NULL,0));
    char line[224]; size_t used=0;
    puts("HC33_STA_CONFIG_READY"); fflush(stdout);
    TickType_t deadline=xTaskGetTickCount()+pdMS_TO_TICKS(90000);
    while((int32_t)(deadline-xTaskGetTickCount())>0) {
        char c;
        if(uart_read_bytes(UART_NUM_0,&c,1,pdMS_TO_TICKS(100))!=1) continue;
        if(c=='\n') {
            line[used]=0;
            bool ok=sta_credentials_parse(line,&credentials);
            memset(line,0,sizeof(line));
            puts(ok?"HC33_STA_CONFIG_ACCEPTED":"HC33_STA_CONFIG_REJECTED");
            return ok;
        }
        if(used+1>=sizeof(line)) { memset(line,0,sizeof(line));return false; }
        line[used++]=c;
    }
    memset(line,0,sizeof(line));return false;
}
#endif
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
    #if HC33_STA_UART
    esp_netif_ip_info_t info={0};
    for(unsigned i=0;i<300;i++) {
        if(esp_netif_get_ip_info(netif,&info)==ESP_OK && info.ip.addr && info.gw.addr) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if(!info.ip.addr || !info.gw.addr) { ESP_LOGE("hc33_probe","DHCP timed out");vSemaphoreDelete(ping_done);return; }
    ESP_LOGI("hc33_probe","DHCP PASS");
    cfg.target_addr.type=IPADDR_TYPE_V4;cfg.target_addr.u_addr.ip4.addr=info.gw.addr;
#else
#if HC33_STA_HTTP
    IP_ADDR4(&cfg.target_addr,10,84,0,1);
#else
    IP_ADDR4(&cfg.target_addr,10,88,0,1);
#endif
#endif
    cfg.count=8;cfg.interval_ms=250;cfg.timeout_ms=1000;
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
#if HC33_STA_UART
#define ap_name credentials.ssid
#define ap_name_len credentials.ssid_len
#else
static const char ap_name[] = "EZ-AP-MESH-TEST";
#define ap_name_len (sizeof(ap_name)-1)
#endif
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
    if (entry->ssid_len == ap_name_len &&
        !memcmp(entry->ssid, ap_name, ap_name_len)) {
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
#if HC33_STA_UART
    if(!receive_credentials()) { ESP_LOGE(tag,"No valid temporary configuration");return; }
#endif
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
    #if !HC33_STA_UART
    int dhcp=esp_netif_dhcpc_stop(netif);
    if(dhcp!=ESP_OK && dhcp!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED){ESP_LOGE(tag,"DHCP stop failed: %d",dhcp);return;}
    esp_netif_ip_info_t ip={0};IP4_ADDR(&ip.ip,10,88,0,2);IP4_ADDR(&ip.gw,10,88,0,1);IP4_ADDR(&ip.netmask,255,255,255,0);
#if HC33_STA_HTTP
    IP4_ADDR(&ip.ip,10,84,0,2);IP4_ADDR(&ip.gw,10,84,0,1);IP4_ADDR(&ip.netmask,255,255,0,0);
#endif
    ESP_ERROR_CHECK(esp_netif_set_ip_info(netif,&ip));
#if HC33_STA_HTTP
    esp_netif_dns_info_t dns={0};dns.ip.type=ESP_IPADDR_TYPE_V4;IP4_ADDR(&dns.ip.u_addr.ip4,10,84,0,1);
    ESP_ERROR_CHECK(esp_netif_set_dns_info(netif,ESP_NETIF_DNS_MAIN,&dns));
    ESP_LOGI(tag,"HTTP test static IP=10.84.0.2/16 gateway/DNS=10.84.0.1 over native STA only");
#endif
    #endif
#endif
#if HC33_STA_UART || HC33_STA_HTTP
    /* A 30 ms wildcard dwell can miss DTIM10 full S1G Beacons. This bench
     * is explicitly US channel 25 (914.5 MHz / 1 MHz), like both Mesh peers. */
    uint8_t channel=25;
    struct mmwlan_scan_config internal_scan=MMWLAN_SCAN_CONFIG_INIT;
    internal_scan.dwell_time_ms=1500;
    internal_scan.selected_channels=&channel;
    internal_scan.selected_channels_len=1;
    internal_scan.selective_scan_attempts=3;
    rc=mmwlan_set_scan_config(&internal_scan);
    if(rc) { ESP_LOGE(tag,"Scan configuration failed: %d",rc);return; }
    for(unsigned attempt=0;attempt<3 && !found_ap;attempt++) {
        struct mmwlan_scan_req req=MMWLAN_SCAN_REQ_INIT;
        req.scan_rx_cb=scan_rx;req.scan_complete_cb=scan_done;
        req.args.dwell_time_ms=1500;
        req.args.selected_channels=&channel;req.args.selected_channels_len=1;
        req.args.ssid_len=ap_name_len;memcpy(req.args.ssid,ap_name,ap_name_len);
        ESP_LOGI(tag,"Targeted scan attempt=%u channel=25 dwell=1500 ms",attempt+1);
        rc=mmwlan_scan_request(&req);
        if(rc || xSemaphoreTake(scanned,pdMS_TO_TICKS(10000))!=pdTRUE) {
            ESP_LOGE(tag,"Scan failed or timed out: %d",rc);return;
        }
    }
#else
    struct mmhalow_scan_args args = { .complete_cb=scan_done, .rx_cb=scan_rx };
    rc = mmhalow_scan(&args);
    if (rc || xSemaphoreTake(scanned,pdMS_TO_TICKS(20000)) != pdTRUE) {
        ESP_LOGE(tag,"Scan failed or timed out: %d",rc); return;
    }
#endif
    if (!found_ap) { ESP_LOGW(tag,"Target AP not observed; no association attempted"); return; }
    mmhalow_wifi_config_t conf = { .sta=MMWLAN_STA_ARGS_INIT };
    memcpy(conf.sta.ssid, ap_name, ap_name_len);
    conf.sta.ssid_len=ap_name_len; conf.sta.security_type=MMWLAN_OPEN;
#if HC33_STA_UART
    if(credentials.password[0]) {
        conf.sta.security_type=MMWLAN_SAE;
        memcpy(conf.sta.passphrase,credentials.password,sizeof(credentials.password));
    }
#endif
    rc=mmhalow_set_config(WIFI_IF_STA,&conf);
#if HC33_STA_UART
    memset(&credentials,0,sizeof(credentials));
    memset(conf.sta.passphrase,0,sizeof(conf.sta.passphrase));
#endif
    if (!rc) rc=mmhalow_connect(sta_status);
    if (rc || xSemaphoreTake(associated,pdMS_TO_TICKS(30000)) != pdTRUE) {
        ESP_LOGE(tag,"AP association failed/timed out: %d",rc);
        mmwlan_sta_disable(); return;
    }
#if HC33_STA_HTTP
    const uint8_t expected[6]={0x52,0x37,0xcd,0xf3,0x5b,0xb6};
    uint8_t bssid[6]={0},mac[6]={0};
    if(mmwlan_get_bssid(bssid) || mmwlan_get_mac_addr(mac))return;
    ESP_LOGI(tag,"STA MAC=%02x:%02x:%02x:%02x:%02x:%02x BSSID=%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],bssid[0],bssid[1],bssid[2],bssid[3],bssid[4],bssid[5]);
    if(memcmp(bssid,expected,6)) {ESP_LOGE(tag,"Unexpected AP BSSID; no HTTP attempted");mmwlan_sta_disable();return;}
#endif
    ESP_LOGI(tag,"AP ASSOCIATION PASS; DHCP/IP traffic and Mesh peering are separate checks");
#if defined(HC33_STA_PING) && HC33_STA_PING
    ping_ap(netif);
#if HC33_STA_HTTP
    extern void hc33_http_probe(esp_netif_t *);
    hc33_http_probe(netif);
#endif
#endif
}
