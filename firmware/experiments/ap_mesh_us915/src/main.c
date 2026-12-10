/* SPDX-License-Identifier: Apache-2.0 */
/* AP-only observer baseline. No UDP workload or Mesh initialization path. */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include "mmwlan.h"
#include "morsemicro_mgmt.h"
LOG_MODULE_REGISTER(ap_mesh_test, LOG_LEVEL_DBG);
extern int mmwlan_edgez_beacon_debug(unsigned int field);
extern int mmwlan_edgez_ap_timing(unsigned int field);
static void beacon_state(const char *phase)
{
    LOG_INF("Beacon %s: enabled=%d vif=%d queued=%d interval_tu=%d driver_started=%d",
      phase, mmwlan_edgez_beacon_debug(0), mmwlan_edgez_beacon_debug(1),
      mmwlan_edgez_beacon_debug(2), mmwlan_edgez_beacon_debug(3), mmwlan_edgez_beacon_debug(4));
}
int main(void)
{
    struct net_if *ap = net_if_get_wifi_sap();
    if (!ap) { LOG_ERR("No AP interface"); return -1; }
    uint8_t bandwidth = 1;
    int rc = net_mgmt(NET_REQUEST_MORSEMICRO_S1G_BANDWIDTH, ap, &bandwidth, sizeof(bandwidth));
    LOG_INF("US915 test; channel 25 / 914.5 MHz / 1 MHz; bandwidth result=%d", rc);
    if (rc) return rc;
    struct wifi_connect_req_params params = {0};
    params.ssid = "EZ-AP-MESH-TEST";
    params.ssid_length = sizeof("EZ-AP-MESH-TEST") - 1;
    params.channel = 25;
    params.security = WIFI_SECURITY_TYPE_NONE;
    params.mfp = WIFI_MFP_DISABLE;
    rc = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, ap, &params, sizeof(params));
    LOG_INF("AP enable result=%d", rc);
    if (rc) return rc;
    LOG_INF("Active AP timing: beacon_tu=%d DTIM=%d count=%d",
      mmwlan_edgez_ap_timing(1), mmwlan_edgez_ap_timing(0), mmwlan_edgez_ap_timing(2));
    k_sleep(K_SECONDS(2));
    LOG_INF("AP-ONLY control: no placeholder removal, no Mesh VIF, no Mesh runtime");
    beacon_state("AP-only startup");
    for (;;) {
        uint8_t bssid[6];
        LOG_INF("AP-only local-state result=%d", mmwlan_ap_get_bssid(bssid));
        beacon_state("periodic");
        k_sleep(K_SECONDS(10));
    }
}
