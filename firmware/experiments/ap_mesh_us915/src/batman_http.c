/* SPDX-License-Identifier: Apache-2.0
 * Isolated open-Mesh Internet bench. Routing/wire codecs are the existing
 * EdgeZ BATMAN_IV implementation; no private tunnel or fragmentation.
 * Reference: edge-device-esp32-internal v2 476dcdb, MTU 1400 and /16 transit.
 */
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <sys/time.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/net/net_core.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/ethernet.h>
#include <zephyr/net/net_pkt.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/dns_resolve.h>
#include "edgez_batman_adv_lite.h"
#include "edgez_mesh_data_frame.h"
#include "edgez_mesh_msdu.h"
#include "edgez_umac_mesh_runtime.h"
#include "batman_http.h"
#if AP_MESH_AP_RELAY
#include <zephyr/net/ethernet_bridge.h>
#endif
LOG_MODULE_REGISTER(batman_http, LOG_LEVEL_INF);
static edgez_batadv_lite_t bat;
static edgez_batadv_rx_result_t result;
static struct edgez_umac_mesh_runtime *mesh;
static struct net_if *iface, *ip_iface;
static uint8_t mac[6], outer[1600], raw[1664], packet[1536];
static uint16_t sequence;
static uint32_t mesh_sequence, token=0x200000;
static unsigned ogm_rx, data_rx, tx_ok, tx_error, input_ok, input_drop;
static atomic_t output_drop, ip_ready;
struct output { uint16_t len; uint8_t frame[1414]; };
K_MSGQ_DEFINE(output_queue, sizeof(struct output), 4, 4);
static struct output outgoing;
static struct net_in_addr local_ip;

static int eth_send(const struct device *dev, struct net_pkt *pkt)
{
    ARG_UNUSED(dev);
    struct output *q=k_malloc(sizeof(*q));
    if(!q) { atomic_inc(&output_drop);return -ENOMEM; }
    size_t n=net_pkt_get_len(pkt);
    int rc=-EMSGSIZE;
    if(n>=14 && n<=sizeof(q->frame)) {
        net_pkt_cursor_init(pkt);
        rc=net_pkt_read(pkt,q->frame,n);
        if(!rc) {q->len=n;rc=k_msgq_put(&output_queue,q,K_NO_WAIT);}
    }
    k_free(q);
    if(rc)atomic_inc(&output_drop);
    return rc;
}
static void eth_init(struct net_if *i)
{
    iface=i;
    static uint8_t initial[6]={0x52,0x37,0xcd,0xf3,0x5b,0xb7};
    net_if_set_link_addr(i,initial,6,NET_LINK_ETHERNET);
    ethernet_init(i);
    net_if_carrier_off(i);
}
#if AP_MESH_AP_RELAY
static enum ethernet_hw_caps relay_caps(const struct device *dev)
{ ARG_UNUSED(dev);return ETHERNET_PROMISC_MODE; }
static int relay_config(const struct device *dev,enum ethernet_config_type type,const struct ethernet_config *c)
{ ARG_UNUSED(dev);ARG_UNUSED(c);return type==ETHERNET_CONFIG_TYPE_PROMISC_MODE ? 0 : -ENOTSUP; }
#endif
static const struct ethernet_api api={.iface_api.init=eth_init,.send=eth_send,
#if AP_MESH_AP_RELAY
    .get_capabilities=relay_caps,.set_config=relay_config,
#endif
};
ETH_NET_DEVICE_INIT(mesh_bat,"mesh_bat",NULL,NULL,NULL,NULL,
                   CONFIG_ETH_INIT_PRIORITY,&api,1400);

static int radio_ethernet(const uint8_t destination[6],const uint8_t *eth,size_t n)
{
    const struct edgez_umac_peer *peer=edgez_umac_peer_find(&mesh->umac,destination);
    if(!peer || peer->state!=EDGEZ_UMAC_PEER_AUTHORIZED)return -ENOTCONN;
    struct edgez_mesh_data_header h={.sequence_number=sequence++ & 0xfff,.tid=0,
        .mesh_control={.address_extension=EDGEZ_MESH_AE_ADDR5_ADDR6,
                       .ttl=31,.sequence_number=mesh_sequence++}};
    memcpy(h.receiver,destination,6);memcpy(h.transmitter,mac,6);
    /* A3 is the receiving Mesh STA, not the proxied Ethernet DA.
     * A multicast A3 with a unicast RA is not locally delivered by mac80211.
     * AE=2 below retains the original Ethernet DA/SA for BATMAN. */
    memcpy(h.destination,destination,6);memcpy(h.source,mac,6);
    memcpy(h.mesh_control.address5,eth,6);memcpy(h.mesh_control.address6,eth+6,6);
    size_t len=0;
    int rc=edgez_mesh_data_frame_encode(raw,sizeof(raw),&h,eth,n,&len);
    if(!rc) {
        const struct edgez_umac_tx_request t={.token=token++,.frame=raw,.frame_length=len,
            .frame_type=EDGEZ_UMAC_TX_DATA,.aid=peer->aid,.tid=0,.mcs=0,.attempts=3,
            .bandwidth_mhz=1,.immediate_status=true};
        rc=edgez_umac_transmit(&mesh->umac,&t);
    }
    if(rc)tx_error++;else tx_ok++;
    return rc;
}
static void bat_send(const uint8_t *next,const uint8_t *payload,size_t n)
{
    if(n+14>sizeof(outer))return;
    memset(outer,255,6);if(next)memcpy(outer,next,6);
    memcpy(outer+6,mac,6);outer[12]=0x43;outer[13]=5;memcpy(outer+14,payload,n);
    if(next) { (void)radio_ethernet(next,outer,n+14);return; }
    /* Replicated broadcasts use the existing AE=2 data codec, just like v2.
     * Only established, authorized direct peers receive data. */
    for(unsigned i=0;i<EDGEZ_UMAC_MAX_PEERS;i++) {
        const struct edgez_umac_peer *p=&mesh->umac.peers[i];
        if(p->in_use && p->state==EDGEZ_UMAC_PEER_AUTHORIZED)
            (void)radio_ethernet(p->mac_addr,outer,n+14);
    }
}
static void input(const uint8_t *eth,size_t n)
{
    if(n<14 || n>1414 || !atomic_get(&ip_ready))return;
    struct net_pkt *p=net_pkt_rx_alloc_with_buffer(iface,n,AF_UNSPEC,0,K_NO_WAIT);
    if(!p) {input_drop++;return;}
    if(net_pkt_write(p,eth,n)) {net_pkt_unref(p);input_drop++;return;}
    net_pkt_cursor_init(p);
    if(net_recv_data(iface,p)<0) {net_pkt_unref(p);input_drop++;}
    else input_ok++;
}
#if AP_MESH_AP_RELAY
static void find_bridge(struct eth_bridge_iface_context *ctx,void *arg)
{ *(struct net_if **)arg=ctx->iface; }
#endif
void batman_http_init(struct edgez_umac_mesh_runtime *r,const uint8_t self[6])
{
    mesh=r;memcpy(mac,self,6);
    net_if_set_link_addr(iface,mac,6,NET_LINK_ETHERNET);
    ip_iface=iface;
#if AP_MESH_AP_RELAY
    extern struct net_if *shared_ap_iface(void);
    net_eth_bridge_foreach(find_bridge,&ip_iface);
    if(ip_iface==iface || !ip_iface) {LOG_ERR("Bridge interface missing");mesh=NULL;return;}
    net_if_set_link_addr(ip_iface,mac,6,NET_LINK_ETHERNET);
    int a=eth_bridge_iface_add(ip_iface,shared_ap_iface());
    int b=a ? -ECANCELED : eth_bridge_iface_add(ip_iface,iface);
    LOG_INF("AP relay bridge AP_add=%d BATMAN_add=%d bridge_if=%d",a,b,net_if_get_by_iface(ip_iface));
    if(a||b) {mesh=NULL;return;}
#endif
    edgez_batadv_lite_init(&bat,mac,1,1000,k_uptime_get_32());
    edgez_batadv_lite_set_connected(&bat,true,k_uptime_get_32());
    LOG_INF("bench BATMAN_IV compat=15 MTU=1400 gateway=10.84.0.1/16; no NVS writes");
}
bool batman_http_raw_receive(const struct edgez_umac_rx_frame *r)
{
    const uint8_t *p=r->data;
    if(r->length<32 || p[0]!=0x88 || (p[1]&0x41) || !(p[4]&1) || !(p[25]&1))return false;
    struct edgez_mesh_msdu msdu;
    if(edgez_mesh_msdu_decode(&msdu,p+4,p+16,p+26,r->length-26))return false;
    struct edgez_mesh_rx_data f={.mesh_control=msdu.mesh_control,
        .payload=p+26+6+6*msdu.mesh_control.address_extension,
        .payload_length=r->length-26-6-6*msdu.mesh_control.address_extension};
    memcpy(f.receiver,p+4,6);memcpy(f.transmitter,p+10,6);
    memcpy(f.destination,p+4,6);memcpy(f.source,p+16,6);
    (void)batman_http_receive(&f);
    return true;
}
int batman_http_receive(const struct edgez_mesh_rx_data *f)
{
    /* The runtime already decoded Mesh Control; f->payload begins at LLC. */
    if(!mesh || f->payload_length<8 || memcmp(f->payload,"\xaa\xaa\x03\x00\x00\x00\x43\x05",8))return -ENOTSUP;
    const struct edgez_umac_peer *peer=edgez_umac_peer_find(&mesh->umac,f->transmitter);
    if(!peer || peer->state!=EDGEZ_UMAC_PEER_AUTHORIZED)return -EACCES;
    const uint8_t *source=f->source;
    if(f->mesh_control.address_extension==EDGEZ_MESH_AE_ADDR5)source=f->mesh_control.address5;
    else if(f->mesh_control.address_extension==EDGEZ_MESH_AE_ADDR5_ADDR6)source=f->mesh_control.address6;
    edgez_batadv_lite_receive_into(&bat,source,f->payload+8,f->payload_length-8,
                                  k_uptime_get_32(),&result);
    if(!result.valid)return -EINVAL;
    if(result.packet_type==EDGEZ_BATADV_IV_OGM)ogm_rx++;else data_rx++;
    if(result.forward_ready)bat_send(result.forward_directed?result.forward_next_hop:NULL,
                                     result.forward,result.forward_len);
    if(result.deliver_ready)input(result.deliver,result.deliver_len);
    return 0;
}
void batman_http_tick(void)
{
    if(!mesh)return;
    uint32_t now=k_uptime_get_32();uint8_t ogm[EDGEZ_BATADV_OGM_LEN];
    if(edgez_batadv_lite_build_periodic_ogm(&bat,now,ogm))bat_send(NULL,ogm,sizeof(ogm));
    edgez_batadv_lite_expire(&bat,now);
    uint8_t gateway[6];bool gateway_ok=edgez_batadv_lite_selected_gateway(&bat,now,gateway);
    if(gateway_ok && !atomic_get(&ip_ready)) {
        /* Same deterministic host suffix as the tested v2 implementation.
         * This bench has exactly one gateway: Jetson's isolated 10.84/16. */
        uint8_t hi=mac[4],lo=mac[5];if((!hi&&!lo)||(hi==255&&lo==255))lo^=1;
        if(!hi&&lo==1)lo^=1;
        char address[24];snprintf(address,sizeof(address),"10.84.%u.%u",hi,lo);
        struct net_in_addr mask,gw;
        net_addr_pton(AF_INET,address,&local_ip);
        net_addr_pton(AF_INET,"255.255.0.0",&mask);net_addr_pton(AF_INET,"10.84.0.1",&gw);
        if(!net_if_ipv4_addr_add(ip_iface,&local_ip,NET_ADDR_MANUAL,0))return;
        net_if_ipv4_set_netmask_by_addr(ip_iface,&local_ip,&mask);net_if_ipv4_set_gw(ip_iface,&gw);
        const char *servers[]={"10.84.0.1",NULL};
        int rc=dns_resolve_reconfigure(dns_resolve_get_default(),servers,NULL,DNS_SOURCE_MANUAL);
        net_if_set_default(ip_iface);net_if_carrier_on(iface);(void)net_if_up(iface);
        net_if_carrier_on(ip_iface);int up=net_if_up(ip_iface);
        LOG_INF("gateway advertised %02x:%02x:%02x:%02x:%02x:%02x IP=%s/16 DNS_rc=%d iface_up=%d",
                gateway[0],gateway[1],gateway[2],gateway[3],gateway[4],gateway[5],address,rc,up);
        if(!rc && (up==0 || up==-EALREADY))atomic_set(&ip_ready,1);
    } else if(!gateway_ok && atomic_get(&ip_ready)) {
        atomic_clear(&ip_ready);net_if_carrier_off(iface);LOG_WRN("gateway advertisement expired");
    }
    for(unsigned i=0;i<2 && !k_msgq_get(&output_queue,&outgoing,K_NO_WAIT);i++) {
        size_t n=0;uint8_t next[6];bool ok;
        if(outgoing.frame[0]&1) {
            ok=edgez_batadv_lite_build_broadcast(&bat,outgoing.frame,outgoing.len,packet,&n);
            if(ok)bat_send(NULL,packet,n);
        } else {
            /* Route via gateway originator, as in the reference Internet port. */
            ok=gateway_ok && edgez_batadv_lite_build_unicast(&bat,gateway,outgoing.frame,
                                                          outgoing.len,now,packet,&n,next);
            if(ok)bat_send(next,packet,n);
        }
        if(!ok)atomic_inc(&output_drop);
    }
    static uint32_t last;
    if(now-last>=10000) {
        LOG_INF("BATMAN ogm_rx=%u data_rx=%u tx=%u tx_error=%u",ogm_rx,data_rx,tx_ok,tx_error);
        LOG_INF("BATMAN IP_rx=%u input_drop=%u output_drop=%d ready=%d",
                input_ok,input_drop,(int)atomic_get(&output_drop),(int)atomic_get(&ip_ready));
        last=now;
    }
}
#if !AP_MESH_AP_RELAY
static void http_thread(void *a,void *b,void *c)
{
    ARG_UNUSED(a);ARG_UNUSED(b);ARG_UNUSED(c);
    for(unsigned attempt=1;attempt<=10;attempt++) {
        while(!atomic_get(&ip_ready))k_sleep(K_SECONDS(1));
        struct zsock_addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM},*ai=NULL;
        int rc=zsock_getaddrinfo("example.com","80",&hints,&ai);
        LOG_INF("HTTP attempt=%u DNS_rc=%d",attempt,rc);
        if(!rc && ai) {
            int fd=zsock_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
            struct timeval timeout={.tv_sec=15};
            zsock_setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
            zsock_setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
            struct net_sockaddr_in local={.sin_family=AF_INET,.sin_addr=local_ip};
            rc=zsock_bind(fd,(struct net_sockaddr *)&local,sizeof(local));
            if(!rc)rc=zsock_connect(fd,ai->ai_addr,ai->ai_addrlen);
            LOG_INF("HTTP source=10.84.%u.%u connect_rc=%d errno=%d",mac[4],mac[5],rc,errno);
            const char req[]="GET / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n";
            if(!rc) {
                size_t sent=0;while(sent<sizeof(req)-1) {
                    int n=zsock_send(fd,req+sent,sizeof(req)-1-sent,0);if(n<=0)break;sent+=n;
                }
                static char body[4096];size_t used=0;int n=0;
                while(used<sizeof(body)-1 && (n=zsock_recv(fd,body+used,sizeof(body)-1-used,0))>0)used+=n;
                body[used]=0;
                bool status=!strncmp(body,"HTTP/1.1 200",12)||!strncmp(body,"HTTP/1.0 200",12);
                bool marker=strstr(body,"Example Domain")!=NULL;
                LOG_INF("HTTP example.com bytes=%u status200=%d ExampleDomain=%d final_recv=%d",(unsigned)used,status,marker,n);
                if(status&&marker) {zsock_close(fd);zsock_freeaddrinfo(ai);return;}
            }
            if(fd>=0)zsock_close(fd);
            zsock_freeaddrinfo(ai);
        }
        k_sleep(K_SECONDS(30));
    }
    LOG_ERR("HTTP bounded test exhausted; inspect BATMAN/ARP/DNS counters");
}
K_THREAD_DEFINE(http_test,4096,http_thread,NULL,NULL,NULL,8,0,5000);
#endif
#endif
