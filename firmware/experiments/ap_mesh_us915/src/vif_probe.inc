/* SPDX-License-Identifier: Apache-2.0 */
#include "umac/interface/umac_interface.h"
#include "umac/interface/umac_interface_data.h"
#include "umac/ap/umac_ap_data.h"
#include <stdatomic.h>
extern volatile int mmwlan_edgez_add_if_fwret;
static _Atomic uint16_t probe_vif = MMDRV_VIF_ID_INVALID;
static int probe_details[5];
static unsigned probe_action;
static uint32_t probe_rx;
#if defined(AP_MESH_RX_ROUTING) && AP_MESH_RX_ROUTING
#include "shared_policy.h"
static atomic_uint ap_rx_seen,ap_rx_redirected,ap_probe_seen;
unsigned mmwlan_edgez_ap_rx_detail(unsigned field)
{ return field==0 ? atomic_load(&ap_rx_seen) : atomic_load(&ap_rx_redirected); }
void mmwlan_edgez_route_ap_rx(struct mmpkt *packet)
{
    if(probe_vif==MMDRV_VIF_ID_INVALID)return;
    struct umac_data *umacd=umac_data_get_umacd();
    uint16_t ap_vif=umac_interface_get_vif_id(umacd,UMAC_INTERFACE_AP);
    if(ap_vif>=UINT8_MAX)return;
    struct mmdrv_rx_metadata *m=mmdrv_get_rx_metadata(packet);
    if(m->flags&(MMDRV_RX_FLAG_ERROR|MMDRV_RX_FLAG_CRC_ERROR))return;
    /* A real STA interface retains its own traffic. Only native AP, Mesh or
     * unassigned broadcast metadata can enter this AP ownership decision. */
    if(m->vif_id!=ap_vif && m->vif_id!=probe_vif && m->vif_id!=UINT8_MAX)return;
    const struct umac_ap_data *ap=umac_data_get_ap(umacd);
    if(!ap || !ap->config.ssid_len)return;
    struct mmpktview *v=mmpkt_open(packet);size_t n=mmpkt_get_data_length(v);
    if(m->flags&MMDRV_RX_FLAG_FCS_INCLUDED)n=n>=4?n-4:0;
    const uint8_t *bytes=mmpkt_get_data_start(v);
    enum shared_ap_rx_owner owner=shared_ap_rx_owner(bytes,n,ap->config.bssid,ap->config.ssid,ap->config.ssid_len);
    if(n>=24 && (bytes[0]&0xfc)==0x40) {
        unsigned probes=atomic_fetch_add(&ap_probe_seen,1)+1;
        if(probes<=12)MMLOG_INF("Probe RX #%u vif=%u fc=%02x%02x bytes=%u freq=%u owner=%u\n",
            probes,m->vif_id,bytes[1],bytes[0],(unsigned)n,m->freq_100khz,owner);
    }
    if(owner!=SHARED_NOT_AP) {
        unsigned seen=atomic_fetch_add(&ap_rx_seen,1)+1;uint8_t old=m->vif_id;
        if(old!=ap_vif) {m->vif_id=ap_vif;atomic_fetch_add(&ap_rx_redirected,1);}
        if(seen<=8)MMLOG_INF("AP RX owner=%u fc=%02x%02x firmware_vif=%u AP_vif=%u redirected=%u\n",
            owner,bytes[1],bytes[0],old,ap_vif,old!=ap_vif);
    }
    mmpkt_close(&v);
}
#endif
#if defined(AP_MESH_FW_CONFIG) && AP_MESH_FW_CONFIG
extern int mmwlan_edgez_config_mesh(uint16_t vif, bool stop);
extern int mmwlan_edgez_beacon_timer(uint16_t vif, bool enabled);
extern int mmwlan_edgez_set_bssid(uint16_t vif, const uint8_t bssid[6]);
#endif
/* Reuse the released radio address. Native AP derives its BSSID by toggling
 * only the device MAC's local bit; do not invent another low-byte address. */
int mmwlan_edgez_mesh_mac(uint8_t mac[6])
{
    return umac_interface_get_device_mac_addr(umac_data_get_umacd(), mac);
}
/* A raw driver Mesh VIF must not fall through to native STA/AP dispatch.
 * It has its own owner; it is deliberately not registered as a fake STA. */
bool mmwlan_edgez_probe_rx(struct mmpkt *packet)
{
    if (probe_vif == MMDRV_VIF_ID_INVALID ||
        mmdrv_get_rx_metadata(packet)->vif_id != probe_vif) return false;
    probe_rx++;
    mmpkt_release(packet);
    return true;
}
unsigned mmwlan_edgez_probe_rx_count(void) { return probe_rx; }
static enum mmwlan_status probe_add_mesh(void)
{
    uint8_t mac[6];
    enum mmwlan_status rc = mmwlan_edgez_mesh_mac(mac);
    if (rc == MMWLAN_SUCCESS) {
        uint16_t added = MMDRV_VIF_ID_INVALID;
        rc = mmdrv_add_if(&added, mac, MMDRV_INTERFACE_TYPE_MESH);
        if (rc == MMWLAN_SUCCESS) {
            if (added >= UINT8_MAX || added == probe_details[1]) {
                MMLOG_ERR("Invalid Mesh VIF %u beside AP VIF %u\n", added, probe_details[1]);
                rc = MMWLAN_ERROR;
            } else {
                probe_vif = added;
            }
        }
    }
    probe_details[4] = mmwlan_edgez_add_if_fwret;
#if defined(AP_MESH_FW_CONFIG) && AP_MESH_FW_CONFIG
    if (rc == MMWLAN_SUCCESS) {
        struct morse_caps caps;
        rc = mmdrv_get_capabilities(probe_vif, &caps);
        MMLOG_INF("Mesh per-VIF capabilities vif=%u rc=%u\n", (unsigned)probe_vif, rc);
        if (rc == MMWLAN_SUCCESS) rc = mmdrv_set_chip_power_save_enabled(probe_vif, false);
        if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_set_bssid(probe_vif, mac);
        if (rc == MMWLAN_SUCCESS) {
            uint32_t ieee80211_crc32(const uint8_t *, size_t);
            /* Match the AP timing; this SDK's host beacon interval is global. */
            rc = mmdrv_cfg_bss(probe_vif, 100, 10,
                ieee80211_crc32((const uint8_t *)"EZ-MESH-TEST", sizeof("EZ-MESH-TEST")-1));
            MMLOG_INF("Mesh BSS before firmware START vif=%u rc=%u\n", (unsigned)probe_vif, rc);
        }
        if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_config_mesh(probe_vif, false);
        if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_beacon_timer(probe_vif, false);
        if (rc == MMWLAN_SUCCESS && probe_details[1] != MMDRV_VIF_ID_INVALID) {
            uint8_t ap_mac[6];
            rc = mmwlan_ap_get_bssid(ap_mac);
            if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_set_bssid(probe_details[1], ap_mac);
            if (rc == MMWLAN_SUCCESS) rc = mmwlan_edgez_beacon_timer(probe_details[1], true);
        }
        if (rc != MMWLAN_SUCCESS) {
            enum mmwlan_status cleanup = mmdrv_rm_if(probe_vif);
            MMLOG_ERR("Mesh initialization failed %u; VIF removal=%u\n", rc, cleanup);
            if (cleanup == MMWLAN_SUCCESS) probe_vif = MMDRV_VIF_ID_INVALID;
        }
    }
#endif
    return rc;
}
int mmwlan_edgez_remove_mesh_vif(uint16_t vif)
{
    if (vif != probe_vif || vif == MMDRV_VIF_ID_INVALID) return MMWLAN_INVALID_ARGUMENT;
#if defined(AP_MESH_FW_CONFIG) && AP_MESH_FW_CONFIG
    int stopped = mmwlan_edgez_config_mesh(vif, true);
    if (stopped != MMWLAN_SUCCESS) return stopped;
#endif
    enum mmwlan_status rc = mmdrv_rm_if(vif);
    if (rc == MMWLAN_SUCCESS) probe_vif = MMDRV_VIF_ID_INVALID;
    return rc;
}
static void probe_event(struct umac_data *umacd, const struct umac_evt *evt)
{
    struct umac_interface_vif_data *sta = umac_data_get_interface_vif(umacd, MMWLAN_VIF_STA);
    probe_details[0] = sta->vif_id;
    probe_details[1] = umac_interface_get_vif_id(umacd, UMAC_INTERFACE_AP);
    probe_details[2] = sta->active_interface_types;
    enum mmwlan_status rc = MMWLAN_SUCCESS;
    if (probe_action == 5) {
        /* Pre-AP handoff: keep the boot owner's host role until AP is active,
         * so the native SDK never deinitializes/reboots the shared radio. */
        if (probe_details[1] != MMDRV_VIF_ID_INVALID ||
            sta->active_interface_types != UMAC_INTERFACE_NONE ||
            sta->vif_id == MMDRV_VIF_ID_INVALID || probe_vif != MMDRV_VIF_ID_INVALID) {
            rc = MMWLAN_UNAVAILABLE;
            goto done;
        }
        rc = mmdrv_rm_if(sta->vif_id);
        if (rc != MMWLAN_SUCCESS) goto done;
        rc = probe_add_mesh();
        if (rc == MMWLAN_SUCCESS) {
            /* AP init uses this temporary handle to disable chip PS. RX is
             * already owned by the independent Mesh dispatcher. */
            sta->vif_id = probe_vif;
            probe_details[3] = 1;
        } else {
            enum mmwlan_status restored = mmdrv_add_if(&sta->vif_id, sta->mac_addr, MMDRV_INTERFACE_TYPE_STA);
            MMLOG_ERR("Pre-AP Mesh add failed %u; STA restoration=%u\n", rc, restored);
            if (restored != MMWLAN_SUCCESS) sta->vif_id = MMDRV_VIF_ID_INVALID;
        }
        goto done;
    }
    if (probe_action == 6) {
        if (probe_details[1] == MMDRV_VIF_ID_INVALID || probe_vif == MMDRV_VIF_ID_INVALID ||
            sta->vif_id != probe_vif || sta->active_interface_types != UMAC_INTERFACE_NONE) {
            rc = MMWLAN_UNAVAILABLE;
            goto done;
        }
        /* Remove only the temporary host alias, never remove the live Mesh
         * firmware interface. AP now owns native radio lifetime. */
        sta->vif_id = MMDRV_VIF_ID_INVALID;
        sta->active_interface_types = 0;
        goto done;
    }
    if (probe_action == 0 && probe_vif != MMDRV_VIF_ID_INVALID) {
        rc = probe_details[1] != MMDRV_VIF_ID_INVALID && sta->active_interface_types == 0 ?
             MMWLAN_SUCCESS : MMWLAN_UNAVAILABLE;
        goto done;
    }
    if (probe_action <= 1) {
        /* Never release an active STA or scan, nor deinitialize the AP. */
        if (probe_details[1] == MMDRV_VIF_ID_INVALID ||
            sta->active_interface_types != UMAC_INTERFACE_NONE ||
            probe_vif != MMDRV_VIF_ID_INVALID) {
            rc = MMWLAN_UNAVAILABLE;
            goto done;
        }
        umac_interface_remove(umacd, UMAC_INTERFACE_NONE);
        probe_details[3] = 1;
    }
    if (probe_action == 0 || probe_action == 2) {
        if (sta->vif_id != MMDRV_VIF_ID_INVALID || probe_vif != MMDRV_VIF_ID_INVALID) {
            rc = MMWLAN_UNAVAILABLE;
            goto done;
        }
        rc = probe_add_mesh();
    } else if (probe_action == 3) {
        /* Bypass the host's same-channel cache to test radio state after VIF
         * changes. Reapply the current AP's channel, never a new channel. */
        const struct mmwlan_s1g_channel *ch = umac_ap_get_specified_s1g_channel(umacd);
        const struct ie_s1g_operation *op = &umac_data_get_interface(umacd)->current_s1g_operation;
        int index = ch ? umac_interface_calc_pri_1mhz_idx(umacd, op, ch) : -1;
        rc = index >= 0 ? mmdrv_set_channel(ch->centre_freq_hz, index, ch->bw_mhz,
                        op->primary_channel_width_mhz, false) : MMWLAN_CHANNEL_INVALID;
    } else if (probe_action == 4) {
        const struct umac_ap_data *ap = umac_data_get_ap(umacd);
        uint32_t ieee80211_crc32(const uint8_t *, size_t);
        rc = mmdrv_cfg_bss(probe_details[1], ap->config.beacon_interval_tus,
                          ap->config.dtim_period, ieee80211_crc32(ap->config.ssid, ap->config.ssid_len));
        if (rc == MMWLAN_SUCCESS) rc = mmdrv_start_beaconing(probe_details[1]);
    }
done:
    *evt->args.ap_start.status = rc;
    mmosal_semb_give(evt->args.ap_start.semb);
}
int mmwlan_edgez_probe_mesh_vif(uint16_t *vif)
{
    probe_action = 0;
    struct umac_data *umacd = umac_data_get_umacd();
    enum mmwlan_status status = MMWLAN_ERROR;
    UMAC_QUEUE_EVT_AND_WAIT(probe_event, ap_start, &status);
    *vif = probe_vif;
    return status;
}
int mmwlan_edgez_probe_stage(unsigned int stage)
{
    if (stage < 1 || stage > 6) return MMWLAN_INVALID_ARGUMENT;
    probe_action = stage;
    struct umac_data *umacd = umac_data_get_umacd();
    enum mmwlan_status status = MMWLAN_ERROR;
    UMAC_QUEUE_EVT_AND_WAIT(probe_event, ap_start, &status);
    return status;
}
int mmwlan_edgez_probe_detail(unsigned int field)
{
    return field < 5 ? probe_details[field] : -1;
}

/* Read normalized, active AP timing rather than the application request. */
int mmwlan_edgez_ap_timing(unsigned int field)
{
    const struct umac_ap_data *ap = umac_data_get_ap(umac_data_get_umacd());
    switch (field) {
    case 0: return ap->config.dtim_period;
    case 1: return ap->config.beacon_interval_tus;
    case 2: return ap->dtim_count;
    default: return -1;
    }
}
