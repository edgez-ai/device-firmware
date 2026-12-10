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
