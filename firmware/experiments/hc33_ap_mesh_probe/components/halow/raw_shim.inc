/* SPDX-License-Identifier: Apache-2.0 */
#include <stdatomic.h>
#include "raw_observe.h"
#include "umac/interface/umac_interface.h"
static atomic_bool hc33_raw_active;
extern int mmwlan_hc33_raw_radio_start(const uint8_t mac[6],uint16_t sta_vif);
bool mmwlan_hc33_monitor_rx(struct mmpkt *packet,uint16_t channel)
{
    if(!atomic_load(&hc33_raw_active))return false;
    const struct mmdrv_rx_metadata *m=mmdrv_get_rx_metadata(packet);
    struct mmpktview *v=mmpkt_open(packet);size_t n=mmpkt_get_data_length(v);
    bool bad=(m->flags&(MMDRV_RX_FLAG_ERROR|MMDRV_RX_FLAG_CRC_ERROR))!=0;
    if(m->flags&MMDRV_RX_FLAG_FCS_INCLUDED) {if(n<4)bad=true;n=n>=4?n-4:0;}
    mmwlan_hc33_raw_observe(mmpkt_get_data_start(v),n,m->freq_100khz,m->bw_mhz,m->rssi,channel,m->vif_id,bad);
    mmpkt_close(&v);mmpkt_release(packet);return true;
}
static void hc33_monitor_evt(struct umac_data *umacd,const struct umac_evt *evt)
{
    uint8_t mac[6];enum mmwlan_status rc=umac_interface_get_device_mac_addr(umacd,mac);
    uint16_t sta=umac_interface_get_vif_id(umacd,UMAC_INTERFACE_NONE);
    if(!rc && sta!=MMDRV_VIF_ID_INVALID) {
        /* Quarantine raw frames before enabling a new firmware RX channel. */
        atomic_store(&hc33_raw_active,true);
        rc=mmwlan_hc33_raw_radio_start(mac,sta);
    } else rc=MMWLAN_UNAVAILABLE;
    *evt->args.ap_start.status=rc;mmosal_semb_give(evt->args.ap_start.semb);
}
int mmwlan_hc33_monitor_start(void)
{
    struct umac_data *umacd=umac_data_get_umacd();enum mmwlan_status status=MMWLAN_ERROR;
    UMAC_QUEUE_EVT_AND_WAIT(hc33_monitor_evt,ap_start,&status);return status;
}
