/* SPDX-License-Identifier: Apache-2.0 */
#if defined(AP_MESH_UDP_POWER) && AP_MESH_UDP_POWER
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/socket.h>
#include <zephyr/logging/log.h>
#include "../../include/halow_power_test.h"
LOG_MODULE_REGISTER(ap_udp_power, LOG_LEVEL_INF);
int ap_udp_power_run(struct net_if *ap)
{
    struct net_in_addr ip,mask;
    if(net_addr_pton(AF_INET,EZ_PWR_AP_IP,&ip)<0 ||
       net_addr_pton(AF_INET,"255.255.255.0",&mask)<0 ||
       !net_if_ipv4_addr_add(ap,&ip,NET_ADDR_MANUAL,0) ||
       !net_if_ipv4_set_netmask_by_addr(ap,&ip,&mask)) {
        LOG_ERR("UDP static address setup failed"); return -EIO;
    }
    int fd=zsock_socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(fd<0) { LOG_ERR("UDP socket failed errno=%d",errno);return -errno; }
    struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(EZ_PWR_PORT)};
    local.sin_addr.s_addr=ip.s_addr;
    if(zsock_bind(fd,(struct sockaddr *)&local,sizeof(local))<0) {
        LOG_ERR("UDP bind failed errno=%d",errno);zsock_close(fd);return -EIO;
    }
    LOG_INF("UDP POWER READY: 64-byte validated RX; no application echo or periodic logs");
    struct zsock_pollfd pfd={.fd=fd,.events=ZSOCK_POLLIN};
    bool active=false;
    uint32_t session=0,unique=0,duplicates=0,bad=0;
    uint64_t seen=0;
    for(;;) {
        int ready=zsock_poll(&pfd,1,active?3000:-1);
        if(ready<0) { if(errno==EINTR) continue;LOG_ERR("UDP poll failed errno=%d",errno);break; }
        if(!ready && active) {
            LOG_INF("UDP POWER END unique=%u expected=%u bytes=%u dup=%u bad=%u",unique,EZ_PWR_PACKETS,unique*EZ_PWR_BYTES,duplicates,bad);
            active=false;continue;
        }
        if(!(pfd.revents&ZSOCK_POLLIN)) continue;
        uint8_t packet[EZ_PWR_BYTES+1];
        ssize_t n=zsock_recvfrom(fd,packet,sizeof(packet),0,NULL,NULL);
        if(n<0) continue;
        uint32_t incoming,seq;
        if(!ez_pwr_decode(packet,(size_t)n,&incoming,&seq)) { if(active) bad++;continue; }
        if(incoming!=session) {
            session=incoming;unique=duplicates=bad=0;seen=0;active=true;
            LOG_INF("UDP POWER START: expecting 60 packets; per-packet logging disabled");
        } else if(!active) continue;
        uint64_t bit=UINT64_C(1)<<(seq-1);
        if(seen&bit) duplicates++;
        else { seen|=bit;unique++; }
        if(unique==EZ_PWR_PACKETS) {
            LOG_INF("UDP POWER END unique=%u expected=%u bytes=%u dup=%u bad=%u",unique,EZ_PWR_PACKETS,unique*EZ_PWR_BYTES,duplicates,bad);
            active=false;
        }
    }
    zsock_close(fd);return -EIO;
}
#endif
