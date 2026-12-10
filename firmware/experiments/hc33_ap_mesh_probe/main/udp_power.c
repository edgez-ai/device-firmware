/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <string.h>
#include <sys/time.h>
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "udp_power.h"
#include "../../include/halow_power_test.h"
static const char *tag="hc33_power";
int hc33_power_init(void)
{
    esp_netif_t *netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if(!netif) { ESP_LOGE(tag,"HaLow interface missing");return -1; }
    esp_err_t rc=esp_netif_dhcpc_stop(netif);
    if(rc!=ESP_OK && rc!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
        ESP_LOGE(tag,"DHCP stop failed: %s",esp_err_to_name(rc));return -1;
    }
    esp_netif_ip_info_t info={0};
    if(esp_netif_str_to_ip4(EZ_PWR_STA_IP,&info.ip)!=ESP_OK ||
       esp_netif_str_to_ip4("255.255.255.0",&info.netmask)!=ESP_OK ||
       esp_netif_set_ip_info(netif,&info)!=ESP_OK) {
        ESP_LOGE(tag,"Static IPv4 setup failed");return -1;
    }
    ESP_LOGI(tag,"Local static IPv4 ready; no gateway or Internet route configured");
    return 0;
}
static void run_power_test(void)
{
    int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(fd<0) { ESP_LOGE(tag,"UDP socket failed errno=%d",errno);return; }
    struct sockaddr_in local={.sin_family=AF_INET};
    inet_pton(AF_INET,EZ_PWR_STA_IP,&local.sin_addr);
    if(bind(fd,(struct sockaddr *)&local,sizeof(local))<0) {
        ESP_LOGE(tag,"UDP bind failed errno=%d",errno);close(fd);return;
    }
    struct sockaddr_in remote={.sin_family=AF_INET,.sin_port=htons(EZ_PWR_PORT)};
    inet_pton(AF_INET,EZ_PWR_AP_IP,&remote.sin_addr);
    uint32_t session=esp_random();if(!session) session=1;
    ESP_LOGI(tag,"POWER BASELINE: quiet 10 seconds, then 60 x 64-byte UDP packets at 1 Hz");
    vTaskDelay(pdMS_TO_TICKS(10000));
    unsigned queued=0,failed=0;
    TickType_t next=xTaskGetTickCount();
    int64_t start=esp_timer_get_time();
    ESP_LOGI(tag,"POWER TX START: 1 Hz for 60 seconds; AP reception must be checked separately");
    for(uint32_t seq=1;seq<=EZ_PWR_PACKETS;seq++) {
        uint8_t packet[EZ_PWR_BYTES];ez_pwr_encode(packet,session,seq);
        int n=sendto(fd,packet,sizeof(packet),0,(struct sockaddr *)&remote,sizeof(remote));
        if(n==sizeof(packet)) queued++;
        else { failed++;ESP_LOGE(tag,"UDP send failed seq=%lu errno=%d",(unsigned long)seq,errno); }
        vTaskDelayUntil(&next,pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(tag,"POWER TX END queued=%u failed=%u payload_bytes=%u elapsed_ms=%lu; idle now",
      queued,failed,queued*EZ_PWR_BYTES,(unsigned long)((esp_timer_get_time()-start)/1000));
    close(fd);
}
void hc33_power_command_loop(void)
{
    if(!uart_is_driver_installed(UART_NUM_0) &&
       uart_driver_install(UART_NUM_0,512,0,0,NULL,0)!=ESP_OK) {
        ESP_LOGE(tag,"UART command input setup failed");return;
    }
    ESP_LOGI(tag,"POWER READY: send power followed by newline; no automatic traffic");
    char command[24];size_t used=0;
    for(;;) {
        uint8_t ch;
        if(uart_read_bytes(UART_NUM_0,&ch,1,portMAX_DELAY)!=1) continue;
        if(ch=='\r') continue;
        if(ch=='\n') {
            command[used]=0;
            if(!strcmp(command,"power")) run_power_test();
            used=0;
        } else if(used+1<sizeof(command)) command[used++]=(char)ch;
        else used=0;
    }
}
