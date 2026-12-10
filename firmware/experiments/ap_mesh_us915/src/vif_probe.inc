/* SPDX-License-Identifier: Apache-2.0 */
#include "umac/interface/umac_interface.h"
#include "umac/interface/umac_interface_data.h"
extern volatile int mmwlan_edgez_add_if_fwret;
static uint16_t probe_vif = MMDRV_VIF_ID_INVALID;
static int probe_details[5];
static void probe_event(struct umac_data *umacd, const struct umac_evt *evt)
{
    struct umac_interface_vif_data *sta = umac_data_get_interface_vif(umacd, MMWLAN_VIF_STA);
    probe_details[0] = sta->vif_id;
    probe_details[1] = umac_interface_get_vif_id(umacd, UMAC_INTERFACE_AP);
    probe_details[2] = sta->active_interface_types;
    /* Only the SDK's boot-only placeholder may be released, never STA/scan. */
    if (sta->active_interface_types == UMAC_INTERFACE_NONE) {
        umac_interface_remove(umacd, UMAC_INTERFACE_NONE);
        probe_details[3] = 1;
    }
    uint8_t mac[6];
    enum mmwlan_status rc = mmwlan_ap_get_bssid(mac);
    if (rc == MMWLAN_SUCCESS) {
        mac[0] = (mac[0] | 2U) & 0xfeU;
        mac[5] ^= 0x40U;
        rc = mmdrv_add_if(&probe_vif, mac, MMDRV_INTERFACE_TYPE_MESH);
    }
    probe_details[4] = mmwlan_edgez_add_if_fwret;
    *evt->args.ap_start.status = rc;
    mmosal_semb_give(evt->args.ap_start.semb);
}
int mmwlan_edgez_probe_mesh_vif(uint16_t *vif)
{
    struct umac_data *umacd = umac_data_get_umacd();
    enum mmwlan_status status = MMWLAN_ERROR;
    UMAC_QUEUE_EVT_AND_WAIT(probe_event, ap_start, &status);
    *vif = probe_vif;
    return status;
}
int mmwlan_edgez_probe_detail(unsigned int field)
{
    return field < 5 ? probe_details[field] : -1;
}

/* Read normalized, active AP timing rather than the application request. */
#include "umac/ap/umac_ap_data.h"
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
