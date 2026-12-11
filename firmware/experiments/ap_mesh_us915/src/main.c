/* SPDX-License-Identifier: Apache-2.0 */
#include <zephyr/kernel.h>
#include <string.h>
#include <stdlib.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include "mmwlan.h"
#include "morsemicro_mgmt.h"
#include "edgez_diagnostics.h"
#include "edgez_mesh_beacon.h"
LOG_MODULE_REGISTER(ap_mesh_test, LOG_LEVEL_DBG);
#ifndef AP_MESH_CONTROL_SECONDS
#define AP_MESH_CONTROL_SECONDS 15
#endif
#if AP_MESH_CONTROL_SECONDS < 0
#error "AP_MESH_CONTROL_SECONDS must be nonnegative"
#endif
static void edgez_log(void *ctx, enum edgez_diagnostic_level level,
                      const char *component, const char *message)
{
    ARG_UNUSED(ctx);
#if defined(AP_MESH_SHARED_DEBUG) && AP_MESH_SHARED_DEBUG
    /* Keep state/MPM diagnostics and periodic counters, not every Beacon. */
    if(!strcmp(component,"tx") && strstr(message,"subtype=8 "))return;
    if(!strcmp(component,"rx")) {
        const char *fc_text=strstr(message,"fc=0x");
        if(fc_text) {
            unsigned long fc=strtoul(fc_text+5,NULL,16);
            if((fc&0xfcU)==0x80U || (fc&0xffU)==0x1cU)return;
        }
        if(strstr(message,"beacon peer="))return;
    }
#endif
    if (level == EDGEZ_DIAGNOSTIC_ERROR) LOG_ERR("EdgeZ[%s] %s", component, message);
    else if (level == EDGEZ_DIAGNOSTIC_WARNING) LOG_WRN("EdgeZ[%s] %s", component, message);
    else LOG_DBG("EdgeZ[%s] %s", component, message);
}
#if defined(AP_MESH_SHARED_DEBUG) && AP_MESH_SHARED_DEBUG
extern const struct net_wifi_mgmt_offload morsemicro_net_mgmt_ap_ops;
static void find_ap_iface(struct net_if *iface,void *ctx)
{
    /* With CONFIG_WIFI_NM=n, Zephyr's generic SAP helper returns the first
     * Wi-Fi interface (STA). Match the driver's actual AP API instead. */
    if(net_if_get_device(iface)->api==&morsemicro_net_mgmt_ap_ops)
        *(struct net_if **)ctx=iface;
}
struct net_if *shared_ap_iface(void)
{
    struct net_if *iface=NULL;net_if_foreach(find_ap_iface,&iface);return iface;
}
#endif
extern int mmwlan_edgez_beacon_debug(unsigned int field);
extern int mmwlan_edgez_ap_timing(unsigned int field);
static void beacon_state(const char *phase)
{
    LOG_INF("Beacon %s: enabled=%d vif=%d queued=%d interval_tu=%d driver_started=%d",
      phase, mmwlan_edgez_beacon_debug(0), mmwlan_edgez_beacon_debug(1),
      mmwlan_edgez_beacon_debug(2), mmwlan_edgez_beacon_debug(3), mmwlan_edgez_beacon_debug(4));
#if defined(AP_MESH_FW_CONFIG) && AP_MESH_FW_CONFIG
    extern unsigned mmwlan_edgez_beacon_tx_status(unsigned field);
    LOG_INF("AP FW completion=%u vif=%u attempts=%u", mmwlan_edgez_beacon_tx_status(0),
            mmwlan_edgez_beacon_tx_status(3), mmwlan_edgez_beacon_tx_status(4));
    LOG_INF("AP FW flags_or=0x%x last=0x%x", mmwlan_edgez_beacon_tx_status(1),
            mmwlan_edgez_beacon_tx_status(2));
#endif
}
extern int mmwlan_edgez_probe_mesh_vif(uint16_t *vif);
extern int mmwlan_edgez_probe_detail(unsigned int field);
int main(void)
{
    edgez_diagnostics_set_sink(edgez_log, NULL);
    edgez_diagnostics_set_level(EDGEZ_DIAGNOSTIC_DEBUG);
    edgez_diagnostics_log(EDGEZ_DIAGNOSTIC_INFO, "source", "Source core diagnostics enabled; shared RF runtime not yet attached");
#if defined(AP_MESH_SHARED_DEBUG) && AP_MESH_SHARED_DEBUG
    struct net_if *ap = shared_ap_iface();
#else
    struct net_if *ap = net_if_get_wifi_sap();
#endif
    if (!ap) { LOG_ERR("No AP interface"); return -1; }
    uint8_t bandwidth = 1;
    int rc = net_mgmt(NET_REQUEST_MORSEMICRO_S1G_BANDWIDTH, ap, &bandwidth, sizeof(bandwidth));
    LOG_INF("US915 test; channel 25 / 914.5 MHz / 1 MHz; bandwidth result=%d", rc);
    if (rc) return rc;
#if defined(AP_MESH_PREALLOCATE) && AP_MESH_PREALLOCATE
    extern int mmwlan_edgez_probe_stage(unsigned int stage);
    rc = mmwlan_edgez_probe_stage(5);
    LOG_INF("Pre-AP Mesh allocation rc=%d", rc);
    if (rc) return rc;
#endif
    struct wifi_connect_req_params params = {0};
    params.ssid = "EZ-AP-MESH-TEST";
    params.ssid_length = sizeof("EZ-AP-MESH-TEST") - 1;
    params.channel = 25;
    params.security = WIFI_SECURITY_TYPE_NONE;
    params.mfp = WIFI_MFP_DISABLE;
    rc = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, ap, &params, sizeof(params));
    LOG_INF("AP enable result=%d", rc);
    if (rc) return rc;
#if defined(AP_MESH_SHARED_DEBUG) && AP_MESH_SHARED_DEBUG
    /* Isolated bench address: no DHCP server or persistent configuration. */
    struct net_in_addr address,mask;
    if(net_addr_pton(NET_AF_INET,"10.88.0.1",&address) ||
       net_addr_pton(NET_AF_INET,"255.255.255.0",&mask))return -1;
    if(!net_if_ipv4_addr_add(ap,&address,NET_ADDR_MANUAL,0) ||
       !net_if_ipv4_set_netmask_by_addr(ap,&address,&mask)) {
        LOG_ERR("AP bench IPv4 allocation/netmask failed; Mesh gate not started");
        return -1;
    }
    LOG_INF("AP IPv4 pre-netif up=%d carrier=%d dormant=%d",net_if_is_up(ap),net_if_is_carrier_ok(ap),net_if_is_dormant(ap));
    /* Radio AP enable and Zephyr interface readiness are separate. Bring the
     * verified AP's bench netif up before starting the IP gate. */
    net_if_dormant_off(ap);
    if(!net_if_is_up(ap)) {
        rc=net_if_up(ap);
        if(rc){LOG_ERR("AP bench net_if_up failed: %d",rc);return rc;}
    }
    LOG_INF("AP bench IPv4=10.88.0.1/24; ICMP data-path gate");
#endif
#if defined(AP_MESH_PREALLOCATE) && AP_MESH_PREALLOCATE
    rc = mmwlan_edgez_probe_stage(6);
    LOG_INF("Pre-AP Mesh host handoff rc=%d", rc);
    if (rc) return rc;
#endif
    LOG_INF("Active AP timing: beacon_tu=%d DTIM=%d count=%d",
      mmwlan_edgez_ap_timing(1), mmwlan_edgez_ap_timing(0), mmwlan_edgez_ap_timing(2));
    k_sleep(K_SECONDS(2));
#if defined(AP_MESH_AP_ONLY) && AP_MESH_AP_ONLY
    LOG_INF("AP-ONLY control: no placeholder removal, no Mesh VIF, no Mesh runtime");
    beacon_state("AP-only startup");
#elif defined(AP_MESH_LIFECYCLE_CONTROL) && AP_MESH_LIFECYCLE_CONTROL
    extern int mmwlan_edgez_probe_stage(unsigned int stage);
    extern unsigned mmwlan_edgez_probe_rx_count(void);
    LOG_INF("Lifecycle AP-only window: 25 seconds; no Mesh runtime or TX");
    k_sleep(K_SECONDS(25));
    int result = 0;
    for (unsigned stage=1; stage<=4; stage++) {
        result = mmwlan_edgez_probe_stage(stage);
        LOG_INF("Lifecycle stage=%u rc=%d AP_vif=%d Mesh_RX=%u", stage, result,
                mmwlan_edgez_probe_detail(1), mmwlan_edgez_probe_rx_count());
        beacon_state("lifecycle");
        if (result) break;
        k_sleep(K_SECONDS(25));
    }
#elif defined(AP_MESH_SHARED_DEBUG) && AP_MESH_SHARED_DEBUG
    LOG_INF("AP control window: %d seconds before shared Mesh runtime start", AP_MESH_CONTROL_SECONDS);
    k_sleep(K_SECONDS(AP_MESH_CONTROL_SECONDS));
    extern int shared_mesh_run(void);
    int result=shared_mesh_run();
    LOG_INF("Shared Mesh debug finished result=%d; AP remains configured",result);
#else
    beacon_state("before Mesh allocation");
    uint16_t vif = 0xffff;
    int result = mmwlan_edgez_probe_mesh_vif(&vif);
    LOG_INF("Concurrent MESH VIF allocation result=%d vif=%u; mesh peering NOT yet started", result, vif);
    LOG_INF("Probe: STA_vif=%d AP_vif=%d STA_roles=%d idle_STA_released=%d firmware_status=%d",
            mmwlan_edgez_probe_detail(0), mmwlan_edgez_probe_detail(1),
            mmwlan_edgez_probe_detail(2), mmwlan_edgez_probe_detail(3), mmwlan_edgez_probe_detail(4));
    beacon_state("after Mesh allocation");
    /* Prepare a real Mesh beacon with the editable source encoder. It is not
     * transmitted until per-VIF beacon ownership is implemented. */
    uint8_t mesh_mac[6], mesh_beacon[384];
    extern int mmwlan_edgez_mesh_mac(uint8_t mac[6]);
    if (!result && mmwlan_edgez_mesh_mac(mesh_mac) == MMWLAN_SUCCESS) {
        struct edgez_mesh_beacon_frame_config cfg = {
            .mesh_id=(const uint8_t *)"EZ-MESH-TEST", .mesh_id_len=sizeof("EZ-MESH-TEST")-1,
            .beacon_interval_tu=100, .secure=false,
        };
        memcpy(cfg.source,mesh_mac,6); memcpy(cfg.bssid,mesh_mac,6);
        size_t length=0;
        int encoded=edgez_mesh_beacon_frame_encode(&cfg,mesh_beacon,sizeof(mesh_beacon),&length);
        LOG_INF("Source Mesh beacon encode=%d bytes=%u; not transmitted; no Mesh peering yet",encoded,(unsigned)length);
    }
#endif
    for (;;) {
        uint8_t bssid[6];
        int alive = mmwlan_ap_get_bssid(bssid);
#if defined(AP_MESH_AP_ONLY) && AP_MESH_AP_ONLY
        LOG_INF("AP-only local-state result=%d", alive);
#else
        LOG_INF("AP local-state result=%d; mesh VIF allocation=%d", alive, result);
#endif
        beacon_state("periodic");
        k_sleep(K_SECONDS(10));
    }
}
