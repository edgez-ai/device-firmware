/* SPDX-License-Identifier: Apache-2.0 */
/* Public scalar AP timing diagnostics; no extra VIF allocation. */
#include "umac/ap/umac_ap_data.h"
int mmwlan_edgez_ap_timing(unsigned int field)
{
    const struct umac_ap_data *ap = umac_data_get_ap(umac_data_get_umacd());
    if (!ap) return -1;
    switch (field) {
    case 0: return ap->config.dtim_period;
    case 1: return ap->config.beacon_interval_tus;
    case 2: return ap->dtim_count;
    default: return -1;
    }
}
