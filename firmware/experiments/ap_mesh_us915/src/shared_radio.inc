/* SPDX-License-Identifier: Apache-2.0
 * Included in a generated native SDK shim. AP remains the lifecycle owner.
 * Commands execute in native UMAC context; packet callbacks borrow data only.
 */
#include "shared_mesh.h"
#include "shared_policy.h"
extern int mmwlan_edgez_beacon_debug(unsigned int);
uint32_t ieee80211_crc32(const uint8_t *,size_t);
#include <stdatomic.h>
static uint16_t shared_vif = MMDRV_VIF_ID_INVALID;
static const struct shared_radio_hooks *shared_hooks;
static struct shared_radio_request *shared_request;
static struct { struct mmpkt *packet; uintptr_t token; } shared_pending[8];
static void shared_command(struct umac_data *umacd, const struct umac_evt *evt)
{
    struct shared_radio_request *r = shared_request;
    enum mmwlan_status rc = MMWLAN_INVALID_ARGUMENT;
    const struct mmwlan_s1g_channel *ch = umac_ap_get_specified_s1g_channel(umacd);
    switch (r->op) {
    case SHARED_VALIDATE:
        rc = ch && mmwlan_edgez_beacon_debug(0)==1 && umac_regdb_get_country_code(umacd) && !strcmp(umac_regdb_get_country_code(umacd), "US") ? MMWLAN_SUCCESS : MMWLAN_UNAVAILABLE;
        break;
    case SHARED_CHANNEL:
        rc = ch && r->channel && ch->centre_freq_hz == r->channel->operating_frequency_hz &&
             ch->bw_mhz == r->channel->operating_bw_mhz && r->channel->primary_bw_mhz == 1 &&
             r->channel->primary_1mhz_channel_index == 0 ? MMWLAN_SUCCESS : MMWLAN_CHANNEL_INVALID;
        /* Linux reapplies the shared channel after adding an interface. The
         * native AP cache predates the new firmware VIF: validate it above,
         * then explicitly reapply that same authorized channel. */
        if(rc==MMWLAN_SUCCESS)rc=mmdrv_set_channel(ch->centre_freq_hz,0,1,1,false);
        break;
    case SHARED_REMOVE:
        if (r->vif == shared_vif && shared_vif != MMDRV_VIF_ID_INVALID) {
            rc = mmwlan_edgez_remove_mesh_vif(shared_vif);
            if (rc == MMWLAN_SUCCESS) shared_vif = MMDRV_VIF_ID_INVALID;
        }
        break;
    case SHARED_BSS:
        if(r->interval!=mmwlan_edgez_ap_timing(1) || r->dtim!=mmwlan_edgez_ap_timing(0)) break;
        rc = mmdrv_cfg_bss(r->vif, r->interval, r->dtim,
             ieee80211_crc32((const uint8_t *)SHARED_MESH_ID,sizeof(SHARED_MESH_ID)-1));
#if defined(AP_MESH_FW_CONFIG) && AP_MESH_FW_CONFIG
        /* BSS updates can reconfigure target timers. Reapply the explicit
         * beaconless Mesh / beaconing AP contract after each such update. */
        if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_config_mesh(r->vif, false);
        if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_beacon_timer(r->vif, false);
        if (rc == MMWLAN_SUCCESS) {
            uint16_t ap_vif = umac_interface_get_vif_id(umacd, UMAC_INTERFACE_AP);
            rc = ap_vif != MMDRV_VIF_ID_INVALID ? mmwlan_edgez_beacon_timer(ap_vif, true) : MMWLAN_UNAVAILABLE;
        }
#endif
        break;
    case SHARED_PEER: {
        static const enum morse_sta_state states[] = {MORSE_STA_NOTEXIST, MORSE_STA_NONE,
            MORSE_STA_AUTHENTICATED, MORSE_STA_AUTHORIZED, MORSE_STA_AUTHORIZED};
        if ((unsigned)r->state < sizeof(states)/sizeof(states[0]))
            rc = mmdrv_update_sta_state(r->vif, r->aid, r->peer, states[r->state]);
        break;
    }
    case SHARED_TX: {
        const struct edgez_umac_tx_request *tx = r->tx;
        if (!tx || !tx->frame || tx->frame_length < 24 || tx->frame_length > SHARED_FRAME_MAX ||
            tx->hardware_encrypt || tx->bandwidth_mhz != 1) break;
        bool mgmt=tx->frame_type==EDGEZ_UMAC_TX_MANAGEMENT;
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
        if(!mgmt && (tx->frame_type!=EDGEZ_UMAC_TX_DATA || tx->tid>7 ||
            tx->frame_length<38 || (tx->frame[0]&0xfc)!=0x88 || (tx->frame[1]&3)!=3))break;
#else
        if(!mgmt)break;
#endif
        unsigned slot;
        MMOSAL_TASK_ENTER_CRITICAL();
        for (slot=0;slot<8 && shared_pending[slot].packet;slot++) {}
        MMOSAL_TASK_EXIT_CRITICAL();
        if (slot==8) { rc=MMWLAN_UNAVAILABLE; break; }
        struct mmpkt *p = mmdrv_alloc_mmpkt_for_tx(mgmt ? MMDRV_PKT_CLASS_MGMT : MMDRV_PKT_CLASS_DATA_TID0,0,tx->frame_length);
        if (!p) { rc=MMWLAN_NO_MEM; break; }
        struct mmpktview *v = mmpkt_open(p);mmpkt_append_data(v,tx->frame,tx->frame_length);mmpkt_close(&v);
        struct mmdrv_tx_metadata *m = mmdrv_get_tx_metadata(p);
        m->vif_id=r->vif;m->aid=tx->aid;m->tid=mgmt ? MMWLAN_MAX_QOS_TID : tx->tid;m->is_mgmt=mgmt;
        m->flags=MMDRV_TX_FLAG_IMMEDIATE_REPORT | (tx->no_ack ? MMDRV_TX_FLAG_NO_ACK : 0);
        memset(&m->rc_data,0,sizeof(m->rc_data));
        m->rc_data.rates[0].rate=tx->mcs;m->rc_data.rates[0].attempts=tx->attempts;
        m->rc_data.rates[0].bw=MMRC_BW_1MHZ;m->rc_data.rates[0].guard=MMRC_GUARD_LONG;
        m->rc_data.rates[0].ss=MMRC_SPATIAL_STREAM_1;
        for(unsigned i=1;i<MMRC_MAX_CHAIN_LENGTH;i++) m->rc_data.rates[i].rate=MMRC_MCS_UNUSED;
        MMOSAL_TASK_ENTER_CRITICAL();shared_pending[slot].packet=p;shared_pending[slot].token=tx->token;MMOSAL_TASK_EXIT_CRITICAL();
        rc=mmdrv_tx_frame(p,mgmt);
        if (rc) { bool release; MMOSAL_TASK_ENTER_CRITICAL();release=shared_pending[slot].packet==p;shared_pending[slot].packet=NULL;MMOSAL_TASK_EXIT_CRITICAL();if(release)mmpkt_release(p); }
        break;
    }
    }
    *evt->args.ap_start.status=rc;mmosal_semb_give(evt->args.ap_start.semb);
}
int mmwlan_shared_call(struct shared_radio_request *request)
{
    shared_request=request;
    enum mmwlan_status status=MMWLAN_ERROR;
    struct umac_data *umacd=umac_data_get_umacd();
    UMAC_QUEUE_EVT_AND_WAIT(shared_command,ap_start,&status);
    return status;
}
void mmwlan_shared_attach(uint16_t vif,const struct shared_radio_hooks *hooks)
{ shared_vif=vif; shared_hooks=hooks; }
bool mmwlan_shared_rx(struct mmpkt *p,uint16_t channel)
{
    if (!shared_hooks || !shared_hooks->rx) return false;
    struct mmdrv_rx_metadata *m=mmdrv_get_rx_metadata(p);
    bool owned=shared_owns_rx(shared_vif,m->vif_id);
    struct mmpktview *v=mmpkt_open(p);
    const uint8_t *data=mmpkt_get_data_start(v);size_t n=mmpkt_get_data_length(v);
    if (m->flags & (MMDRV_RX_FLAG_ERROR|MMDRV_RX_FLAG_CRC_ERROR)) n=0;
    if (m->flags & MMDRV_RX_FLAG_FCS_INCLUDED) n=n>4 ? n-4 : 0;
    /* Observe foreign beacons too; leave native AP packet ownership untouched. */
    bool beacon=n>=24 && (data[0]&0xfc)==0x80;
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
    /* Linux multicast Mesh data uses a three-address QoS header. Observe it
     * even if firmware marks the receiving VIF as broadcast/unknown. Do not
     * take native AP data: require group RA and Mesh-Control-present. */
    bool group_mesh=n>=32 && (data[0]&0xfc)==0x88 && !(data[1]&0x40) &&
        (data[4]&1) && (data[25]&1);
    if(group_mesh && m->vif_id==UINT8_MAX)owned=true;
#else
    bool group_mesh=false;
#endif
    if (n && (owned || beacon || group_mesh)) {
        struct edgez_umac_rx_frame f={.data=data,.length=n,.frequency_hz=(uint32_t)m->freq_100khz*100000U,
            .timestamp_ms=m->read_timestamp_ms,.rssi_dbm=m->rssi,.noise_dbm=m->noise_dbm,
            .driver_channel=channel,.bandwidth_mhz=m->bw_mhz,.vif_id=m->vif_id,
            .decrypted=(m->flags&MMDRV_RX_FLAG_DECRYPTED)!=0,.format=EDGEZ_UMAC_RX_RAW_80211};
        shared_hooks->rx(&f);
    }
    mmpkt_close(&v);
    if (owned) mmpkt_release(p);
    return owned;
}
bool mmwlan_shared_tx_status(struct mmpkt *p)
{
    uintptr_t token=0;bool owned=false;
    MMOSAL_TASK_ENTER_CRITICAL();
    for(unsigned i=0;i<8;i++) if(shared_pending[i].packet==p) {token=shared_pending[i].token;shared_pending[i].packet=NULL;owned=true;break;}
    MMOSAL_TASK_EXIT_CRITICAL();
    if (!owned) return false;
    struct mmdrv_tx_metadata *m=mmdrv_get_tx_metadata(p);struct mmpktview *v=mmpkt_open(p);
    struct edgez_umac_tx_status s={.token=token,.frame=mmpkt_get_data_start(v),.frame_length=mmpkt_get_data_length(v),
        .vif_id=m->vif_id,.attempts=m->attempts,.status_flags=(m->status_flags&MMDRV_TX_STATUS_FLAGS_FAIL_MASK)?EDGEZ_RF_TX_STATUS_FAILED:0};
    if (shared_hooks && shared_hooks->tx) shared_hooks->tx(&s);
    mmpkt_close(&v);mmpkt_release(p);return true;
}
void mmwlan_shared_restart(void) { if(shared_hooks && shared_hooks->restart) shared_hooks->restart(); }
