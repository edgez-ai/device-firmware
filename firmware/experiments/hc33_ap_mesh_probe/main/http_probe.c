/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
void hc33_http_probe(esp_netif_t *netif)
{
    const char *paths[]={"/","/http://example.com/"};
    for(unsigned path=0;path<2;path++) {
        bool done=false;
        for(unsigned attempt=1;attempt<=5 && !done;attempt++) {
            struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM},*ai=NULL;
            int rc=getaddrinfo("example.com","80",&hints,&ai);
            ESP_LOGI("hc33_http","path=%s attempt=%u DNS_rc=%d",paths[path],attempt,rc);
            if(!rc && ai) {
                int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
                struct timeval timeout={.tv_sec=15};
                setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
                setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
                esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(netif,&ip);
                struct sockaddr_in local={.sin_family=AF_INET,.sin_addr.s_addr=ip.ip.addr};
                rc=bind(fd,(struct sockaddr *)&local,sizeof(local));
                if(!rc)rc=connect(fd,ai->ai_addr,ai->ai_addrlen);
                ESP_LOGI("hc33_http","source=" IPSTR " connect_rc=%d",IP2STR(&ip.ip),rc);
                if(!rc) {
                    char req[192];int len=snprintf(req,sizeof(req),"GET %s HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n",paths[path]);
                    int sent=0;
                    while(sent<len) {int n=send(fd,req+sent,len-sent,0);if(n<=0)break;sent+=n;}
                    static char body[4096];size_t used=0;int n=0;
                    while(used<sizeof(body)-1 && (n=recv(fd,body+used,sizeof(body)-1-used,0))>0)used+=n;
                    body[used]=0;int status=0;
                    if(sscanf(body,"HTTP/%*u.%*u %d",&status)==1) {
                        done=true;
                        ESP_LOGI("hc33_http","RESULT path=%s status=%d bytes=%u ExampleDomain=%d final_recv=%d",
                                 paths[path],status,(unsigned)used,strstr(body,"Example Domain")!=NULL,n);
                    } else ESP_LOGW("hc33_http","No valid HTTP response bytes=%u errno=%d",(unsigned)used,errno);
                }
                if(fd>=0)close(fd);
                freeaddrinfo(ai);
            }
            if(!done)vTaskDelay(pdMS_TO_TICKS(10000));
        }
        if(!done)ESP_LOGE("hc33_http","RESULT path=%s FAILED bounded attempts",paths[path]);
    }
}
