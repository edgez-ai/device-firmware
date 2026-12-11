/* SPDX-License-Identifier: Apache-2.0 */
/* Best-effort scalar diagnostics, not a synchronized multi-field snapshot. */
int mmwlan_edgez_beacon_debug(unsigned int field)
{
    switch (field) {
    case 0: return driver_data.beacon.enabled;
    case 1: return driver_data.beacon.vif_id;
    case 2: return driver_data.beacon.count;
    case 3: return driver_data.beacon.interval_tu;
    case 4: return driver_data.started;
    default: return -1;
    }
}

#if defined(AP_MESH_FW_CONFIG) && AP_MESH_FW_CONFIG
/* Wire contract from MorseMicro/morse_driver mm8108-2.0.0 (a76cb32),
 * command ABI 57.3: morse_commands.h:1572 and command.c:morse_cmd_cfg_mesh.
 * Beaconless START keeps the native AP's hardware-beacon ownership intact. */
#if MORSE_CMD_SEMVER_MAJOR != 57 || MORSE_CMD_SEMVER_MINOR != 3
#error "Re-audit the OpenWrt Mesh command ABI before updating the SDK"
#endif
struct MM_PACKED edgez_mesh_config_request {
    struct morse_cmd_header hdr;
    uint8_t opcode, enable_beaconing, mbca_config, min_beacon_gap_ms;
    uint16_t mbss_start_scan_duration_ms, tbtt_adjustment_ms;
};
int mmwlan_edgez_config_mesh(uint16_t vif, bool stop)
{
    if (!driver_data.started) return MMWLAN_NOT_RUNNING;
    extern volatile int mmwlan_edgez_mesh_fwret;
    MM_STATIC_ASSERT(sizeof(struct edgez_mesh_config_request) == 20,
                     "Mesh command ABI must be 12 header + 8 payload bytes");
    struct edgez_mesh_config_request cmd = MORSE_COMMAND_INIT(cmd, 0x0039, vif,
        .opcode = stop ? 1 : 0);
    mmwlan_edgez_mesh_fwret = INT32_MIN;
    enum mmwlan_status rc = morse_cmd_tx(&driver_data, NULL,
        (struct morse_cmd_req *)&cmd, 0, 0, false);
    MMLOG_INF("Mesh config vif=%u stop=%u beaconless=1 rc=%u fw=%d\n",
              vif, stop, rc, mmwlan_edgez_mesh_fwret);
    return rc;
}
/* Same SCAN_CONFIG ABI as the public mmdrv_cfg_scan(), scoped to Mesh VIF
 * like the pinned Linux Morse driver. Do not select the invalid/global VIF. */
int mmwlan_edgez_mesh_discovery_rx(uint16_t vif,bool enable)
{
    if(!driver_data.started)return MMWLAN_NOT_RUNNING;
    if(vif>=UINT8_MAX)return MMWLAN_INVALID_ARGUMENT;
    struct morse_cmd_req_scan_config cmd=MORSE_COMMAND_INIT(cmd,
        MORSE_CMD_ID_SCAN_CONFIG,vif,.enabled=enable?1:0);
    enum mmwlan_status rc=morse_cmd_tx(&driver_data,NULL,
        (struct morse_cmd_req *)&cmd,0,0,false);
    MMLOG_INF("Mesh discovery RX vif=%u enabled=%u rc=%u\n",vif,enable,rc);
    return rc;
}
int mmwlan_edgez_beacon_timer(uint16_t vif, bool enabled)
{
    if (!driver_data.started) return MMWLAN_NOT_RUNNING;
    /* OpenWrt command.c:morse_cmd_config_beacon_timer; unlike the native
     * mmdrv_start_beaconing(), this updates the firmware timer itself. */
    struct MM_PACKED {
        struct morse_cmd_header hdr;
        uint8_t enable;
    } cmd = MORSE_COMMAND_INIT(cmd, 0x003d, vif, .enable = enabled);
    MM_STATIC_ASSERT(sizeof(cmd) == 13, "Beacon timer command ABI length");
    enum mmwlan_status rc = morse_cmd_tx(&driver_data, NULL,
        (struct morse_cmd_req *)&cmd, 0, 0, false);
    MMLOG_INF("Firmware beacon timer vif=%u enabled=%u rc=%u\n", vif, enabled, rc);
    return rc;
}
int mmwlan_edgez_set_bssid(uint16_t vif, const uint8_t bssid[6])
{
    if (!driver_data.started) return MMWLAN_NOT_RUNNING;
    /* OpenWrt BSS_CHANGED_BSSID -> morse_cmd_set_bssid (ABI 57.3). */
    struct MM_PACKED {
        struct morse_cmd_header hdr;
        uint8_t bssid[6];
    } cmd = MORSE_COMMAND_INIT(cmd, 0x0052, vif);
    MM_STATIC_ASSERT(sizeof(cmd) == 18, "BSSID command ABI length");
    memcpy(cmd.bssid, bssid, sizeof(cmd.bssid));
    enum mmwlan_status rc = morse_cmd_tx(&driver_data, NULL,
        (struct morse_cmd_req *)&cmd, 0, 0, false);
    MMLOG_INF("Firmware BSSID vif=%u rc=%u\n", vif, rc);
    return rc;
}
#endif
