/* SPDX-License-Identifier: Apache-2.0 */
/* Test-only driver extension: OpenWrt monitor ADD_INTERFACE, same ABI. */
extern volatile int mmwlan_hc33_monitor_fwret;
static uint16_t hc33_monitor_vif=MMDRV_VIF_ID_INVALID;
int mmwlan_hc33_monitor_detail(unsigned field)
{ return field==0 ? mmwlan_hc33_monitor_fwret : hc33_monitor_vif; }
int mmwlan_hc33_raw_radio_start(const uint8_t mac[6],uint16_t sta_vif)
{
    if(!driver_data.started)return MMWLAN_NOT_RUNNING;
    struct morse_cmd_resp_add_interface resp;
    struct morse_cmd_req_add_interface cmd=MORSE_COMMAND_INIT(cmd,
        MORSE_CMD_ID_ADD_INTERFACE,MMDRV_VIF_ID_INVALID,
        .interface_type=htole32(MORSE_CMD_INTERFACE_TYPE_MON));
    memcpy(cmd.addr.octet,mac,6);mmwlan_hc33_monitor_fwret=INT32_MIN;
    enum mmwlan_status rc=morse_cmd_tx(&driver_data,(struct morse_cmd_resp *)&resp,
        (struct morse_cmd_req *)&cmd,sizeof(resp),0,false);
    if(rc)return rc;
    hc33_monitor_vif=le16toh(resp.hdr.vif_id);
    if(hc33_monitor_vif>=UINT8_MAX || hc33_monitor_vif==sta_vif)return MMWLAN_VIF_ERROR;
    rc=mmdrv_set_wake_enabled(true);
    if(!rc)rc=mmdrv_set_chip_power_save_enabled(sta_vif,false);
    if(!rc)rc=mmdrv_set_channel(914500000,0,1,1,false);
    /* Receive-only scan filter; no hardware scan job, hopping or probe TX. */
    if(!rc)rc=mmdrv_cfg_scan(true);
    return rc;
}
