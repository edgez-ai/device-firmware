/* SPDX-License-Identifier: Apache-2.0
 * Diagnostic open-Mesh backend sharing the native AP's radio lifetime/channel.
 * AP uses its hardware beacon queue. Mesh beacons use ordinary management TX.
 */
#if defined(AP_MESH_SHARED_DEBUG) && AP_MESH_SHARED_DEBUG
#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/net/net_if.h>
#include "edgez_umac_mesh_runtime.h"
#include "shared_mesh.h"
#include "shared_policy.h"
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
#include "batman_http.h"
#endif
#include "mmwlan.h"
#ifndef AP_MESH_RUN_SECONDS
#define AP_MESH_RUN_SECONDS 120
#endif
#if AP_MESH_RUN_SECONDS < 0 || AP_MESH_RUN_SECONDS > 3600
#error "Mesh bench duration must be 0 (continuous) or 1..3600 seconds"
#endif
LOG_MODULE_REGISTER(shared_mesh,LOG_LEVEL_DBG);
extern int mmwlan_edgez_beacon_debug(unsigned int);
extern int mmwlan_edgez_probe_mesh_vif(uint16_t *);
extern int mmwlan_edgez_probe_detail(unsigned int);
static struct edgez_umac_mesh_runtime runtime;
static uint8_t beacon[384];static size_t beacon_len;static bool beacon_enabled;
static atomic_t dropped,restarts;
static unsigned rx_count,tx_count,tx_failed,tx_queued,data_count,mpm_submits,mpm_completions;
struct mesh_event {void *fifo_reserved;bool tx;struct edgez_umac_rx_frame rx;
    struct edgez_umac_tx_status status;uint8_t bytes[SHARED_FRAME_MAX];};
K_MEM_SLAB_DEFINE(mesh_events,sizeof(struct mesh_event),4,4);
K_FIFO_DEFINE(mesh_queue);
static void receive(const struct edgez_umac_rx_frame *f)
{
    struct mesh_event *e;
    if(f->length>SHARED_FRAME_MAX || k_mem_slab_alloc(&mesh_events,(void **)&e,K_NO_WAIT)) {atomic_inc(&dropped);return;}
    e->tx=false;e->rx=*f;memcpy(e->bytes,f->data,f->length);e->rx.data=e->bytes;k_fifo_put(&mesh_queue,e);
}
static void completion(const struct edgez_umac_tx_status *s)
{
    struct mesh_event *e;
    if(s->frame_length>SHARED_FRAME_MAX || k_mem_slab_alloc(&mesh_events,(void **)&e,K_NO_WAIT)) {atomic_inc(&dropped);return;}
    e->tx=true;e->status=*s;memcpy(e->bytes,s->frame,s->frame_length);e->status.frame=e->bytes;k_fifo_put(&mesh_queue,e);
}
static void restarted(void) {atomic_inc(&restarts);}
static const struct shared_radio_hooks hooks={receive,completion,restarted};
static int prepare(void *ctx) {(void)ctx;struct shared_radio_request r={.op=SHARED_VALIDATE};return mmwlan_shared_call(&r);}
static void release(void *ctx) {(void)ctx;}
static int radio_start(void *ctx,const char country[3],struct edgez_umac_radio_info *info)
{
    (void)ctx;if(strcmp(country,"US"))return -EINVAL;
    extern int mmwlan_edgez_mesh_mac(uint8_t mac[6]);
    memset(info,0,sizeof(*info));int rc=mmwlan_edgez_mesh_mac(info->mac_addr);
    LOG_INF("stage=radio reuse AP lifecycle country=US rc=%d",rc);return rc;
}
static void radio_stop(void *ctx) {(void)ctx;LOG_INF("stage=radio Mesh detached; AP lifecycle retained");}
static int add(void *ctx,const uint8_t mac[6],uint16_t *vif)
{
    (void)ctx;extern int mmwlan_edgez_mesh_mac(uint8_t mac[6]);
    uint8_t expected[6];int rc=mmwlan_edgez_mesh_mac(expected);
    if(rc || memcmp(mac,expected,sizeof(expected)))return rc ? rc : -EINVAL;
    rc=mmwlan_edgez_probe_mesh_vif(vif);
    LOG_INF("stage=interface rc=%d vif=%u type=MESH ap_vif=%d placeholder_released=%d fw=%d",rc,*vif,
      mmwlan_edgez_probe_detail(1),mmwlan_edgez_probe_detail(3),mmwlan_edgez_probe_detail(4));
    if(!rc) { mmwlan_shared_attach(*vif,&hooks); }
    return rc;
}
static int remove_if(void *ctx,uint16_t vif)
{
    (void)ctx;struct shared_radio_request r={.op=SHARED_REMOVE,.vif=vif};int rc=mmwlan_shared_call(&r);
    /* Stop callbacks into runtime even on teardown failure, but retain the
     * actual driver owner so an error is not represented as a removed VIF. */
    mmwlan_shared_attach(rc ? vif : UINT16_MAX,NULL);
    LOG_INF("stage=remove vif=%u rc=%d",vif,rc);return rc;
}
static int channel(void *ctx,const struct edgez_umac_channel *c)
{
    (void)ctx;struct shared_radio_request r={.op=SHARED_CHANNEL,.channel=c};int rc=mmwlan_shared_call(&r);
    LOG_INF("stage=channel inherited freq=%u bw=%u rc=%d",c->operating_frequency_hz,c->operating_bw_mhz,rc);return rc;
}
static int bss(void *ctx,uint16_t vif,uint16_t interval,uint8_t dtim,uint32_t cssid)
{
    (void)ctx;struct shared_radio_request r={.op=SHARED_BSS,.vif=vif,.interval=interval,.dtim=dtim,.cssid=cssid};
    int rc=mmwlan_shared_call(&r);LOG_INF("stage=bss vif=%u interval=%u dtim=%u rc=%d",vif,interval,dtim,rc);return rc;
}
static int template(void *ctx,uint16_t vif,const struct edgez_rf_beacon_template *b)
{
    (void)ctx;(void)vif;if(!b){beacon_len=0;return 0;}
    if(b->frame_length>sizeof(beacon) || b->frame_length<36)return -EINVAL;
    memcpy(beacon,b->frame,b->frame_length);beacon_len=b->frame_length;
    if(!shared_debug_beacon(beacon,beacon_len)) return -EINVAL;
    LOG_INF("stage=beacon template=%u bytes software mgmt TX; open auth=0 forwarding=0",(unsigned)beacon_len);return 0;
}
static int beaconing(void *ctx,uint16_t vif,bool enable)
{(void)ctx;(void)vif;beacon_enabled=enable;LOG_INF("stage=beacon software scheduler=%d AP hardware owner=%d",enable,mmwlan_edgez_beacon_debug(1));return 0;}
static int peer(void *ctx,uint16_t vif,uint16_t aid,const uint8_t mac[6],enum edgez_umac_peer_state state)
{
    (void)ctx;struct shared_radio_request r={.op=SHARED_PEER,.vif=vif,.aid=aid,.peer=mac,.state=state};
    int rc=mmwlan_shared_call(&r);LOG_INF("stage=peer aid=%u state=%u rc=%d",aid,state,rc);return rc;
}
static int key(void *ctx,uint16_t v,uint16_t a,const struct edgez_umac_key *k,uint8_t *index)
{(void)ctx;(void)v;(void)a;(void)k;(void)index;return -ENOTSUP;}
static int unkey(void *ctx,uint16_t v,uint16_t a,uint8_t index,bool pairwise)
{(void)ctx;(void)v;(void)a;(void)index;(void)pairwise;return -ENOTSUP;}
static int transmit(void *ctx,uint16_t vif,const struct edgez_umac_tx_request *t)
{
    (void)ctx;struct shared_radio_request r={.op=SHARED_TX,.vif=vif,.tx=t};int rc=mmwlan_shared_call(&r);
    if(t->frame_length>=26 && t->frame[0]==0xd0 && t->frame[24]==15 && mpm_submits++<16)
        LOG_INF("stage=mpm_submit action=%u seq=%u len=%u rc=%d",t->frame[25],
            (unsigned)((t->frame[22]|t->frame[23]<<8)>>4),(unsigned)t->frame_length,rc);
    if(!rc) { tx_queued++; }
    if(tx_queued<=3 || rc)LOG_INF("stage=mgmt_tx vif=%u fc=%02x%02x len=%u queued_rc=%d",vif,t->frame[1],t->frame[0],(unsigned)t->frame_length,rc);
    return rc;
}
static const struct edgez_rf_backend_ops ops={.abi_version=EDGEZ_RF_BACKEND_ABI_VERSION,.size=sizeof(ops),.name="native-shared-AP-debug",
    .prepare=prepare,.release=release,.radio_start=radio_start,.radio_stop=radio_stop,.add_mesh_interface=add,
    .remove_interface=remove_if,.set_channel=channel,.configure_bss=bss,.set_beacon_template=template,.set_beaconing=beaconing,
    .set_peer_state=peer,.install_key=key,.disable_key=unkey,.transmit=transmit};
static int data(void *ctx,const struct edgez_umac_rx_frame *r,const struct edgez_mesh_rx_data *f)
{
    (void)ctx;(void)r;data_count++;
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
    return batman_http_receive(f);
#else
    (void)f;return -ENOTSUP;
#endif
}
int shared_mesh_run(void)
{
    struct edgez_umac_mesh_runtime_config cfg={.radio=&ops,.country_code="US",
        .channel={914500000,1,1,0},.mesh_id=SHARED_MESH_ID,
        .beacon_interval_tu=100,.dtim_period=10,.mcs=0,.attempts=1,.secure=false,.events={.data=data}};
    /* sizeof("EZ-MESH-TEST")-1; no production identity or key is used. */
    cfg.mesh_id_length=sizeof(SHARED_MESH_ID)-1;
    extern int mmwlan_edgez_mesh_mac(uint8_t mac[6]);
    int rc=mmwlan_edgez_mesh_mac(cfg.local_mac);if(rc)return rc;
    rc=edgez_umac_mesh_runtime_init(&runtime,&cfg);LOG_INF("stage=runtime_init rc=%d bytes=%u",rc,(unsigned)sizeof(runtime));
    if(!rc)rc=edgez_umac_mesh_runtime_start(&runtime);
    LOG_INF("stage=runtime_start rc=%d running=%d last_driver=%d",rc,runtime.running,runtime.umac.last_driver_status);
    if(rc)return rc;
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
    batman_http_init(&runtime,cfg.local_mac);
#endif
    LOG_WRN("DIAGNOSTIC open Mesh, no secure keys or forwarding; peer state requires actual MPM exchange");
    LOG_INF("stage=window seconds=%u continuous=%u",(unsigned)AP_MESH_RUN_SECONDS,AP_MESH_RUN_SECONDS==0);
    int64_t end=AP_MESH_RUN_SECONDS ? k_uptime_get()+AP_MESH_RUN_SECONDS*1000LL : 0,next=0,summary=0;unsigned seq=0;
    while((!end || k_uptime_get()<end) && !atomic_get(&restarts)) {
        int64_t now=k_uptime_get();struct mesh_event *e=k_fifo_get(&mesh_queue,K_MSEC(20));
        if(e) {
            if(e->tx){tx_count++;if(e->status.status_flags&EDGEZ_RF_TX_STATUS_FAILED)tx_failed++;
                if(tx_count<=3)LOG_INF("stage=tx_status token=%u flags=%u attempts=%u",(unsigned)e->status.token,e->status.status_flags,e->status.attempts);
                if(e->status.frame_length>=26 && e->bytes[0]==0xd0 && e->bytes[24]==15 && mpm_completions++<16)
                    LOG_INF("stage=mpm_done action=%u seq=%u flags=%u tries=%u",e->bytes[25],
                        (unsigned)((e->bytes[22]|e->bytes[23]<<8)>>4),e->status.status_flags,e->status.attempts);
                edgez_umac_dispatch_tx_status(&runtime.umac,&e->status);
            } else {rx_count++;
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
                if(!batman_http_raw_receive(&e->rx))
#endif
                edgez_umac_dispatch_rx_frame(&runtime.umac,&e->rx);
            }
            k_mem_slab_free(&mesh_events,e);
        }
        edgez_umac_mesh_runtime_tick(&runtime,(uint32_t)now);
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
        batman_http_tick();
#endif
        if(beacon_enabled && now>=next) {
            beacon[22]=(uint8_t)(seq<<4);beacon[23]=(uint8_t)(seq>>4);seq++;
            const struct edgez_umac_tx_request tx={.token=0x10000+seq,.frame=beacon,.frame_length=beacon_len,
                .frame_type=EDGEZ_UMAC_TX_MANAGEMENT,.mcs=0,.attempts=1,.bandwidth_mhz=1,.no_ack=true,.immediate_status=true};
            (void)edgez_umac_transmit(&runtime.umac,&tx);next=now+103;
        }
        if(now>=summary) {
            unsigned neighbors=0,established=0;
            for(unsigned i=0;i<EDGEZ_MESH_CANDIDATE_CAPACITY;i++)neighbors+=runtime.candidates.entries[i].valid;
            for(unsigned i=0;i<EDGEZ_UMAC_MAX_PEERS;i++)established+=runtime.peering_manager.slots[i].in_use &&
                runtime.peering_manager.slots[i].peering.state==EDGEZ_PEERING_ESTABLISHED;
            LOG_INF("stage=mesh neighbors=%u allocated=%u established=%u rx=%u data=%u",
                neighbors,(unsigned)edgez_umac_peer_count(&runtime.umac),established,rx_count,data_count);
            LOG_INF("stage=tx queued=%u complete=%u failed=%u dropped=%d",
                tx_queued,tx_count,tx_failed,(int)atomic_get(&dropped));
            LOG_INF("stage=AP enabled=%d vif=%d queued=%d restarts=%d",
                mmwlan_edgez_beacon_debug(0),mmwlan_edgez_beacon_debug(1),
                mmwlan_edgez_beacon_debug(2),(int)atomic_get(&restarts));
            extern unsigned mmwlan_edgez_ap_rx_detail(unsigned field);
            LOG_INF("stage=RX AP_owned=%u AP_redirected=%u",mmwlan_edgez_ap_rx_detail(0),mmwlan_edgez_ap_rx_detail(1));
            extern struct net_if *shared_ap_iface(void);
            struct net_if *apif=shared_ap_iface();
            static const uint8_t test_sta[6]={2,0,0x45,0xa4,0x5a,0x2c};
            struct mmwlan_ap_sta_status sta={0};int sta_rc=mmwlan_ap_get_sta_status(test_sta,&sta);
            LOG_INF("stage=IP up=%d carrier=%d dormant=%d STA_rc=%d state=%u",net_if_is_up(apif),net_if_is_carrier_ok(apif),net_if_is_dormant(apif),sta_rc,sta.state);
            LOG_DBG("peering transitions=%u operation_failures=%u; forwarding unavailable",runtime.peering_manager.transitions,runtime.peering_manager.operation_failures);
            summary=now+10000;
        }
    }
    LOG_INF("stage=stop configured window complete or radio restart detected");
    rc=edgez_umac_mesh_runtime_stop(&runtime);
    struct mesh_event *pending;while((pending=k_fifo_get(&mesh_queue,K_NO_WAIT)))k_mem_slab_free(&mesh_events,pending);
    LOG_INF("stage=stop rc=%d AP_enabled=%d",rc,mmwlan_edgez_beacon_debug(0));return rc;
}
#endif /* AP_MESH_SHARED_DEBUG */
