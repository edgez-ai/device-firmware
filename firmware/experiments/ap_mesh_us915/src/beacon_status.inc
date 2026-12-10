/* SPDX-License-Identifier: Apache-2.0 */
/* Included in the generated SKBQ copy. Observe before the native driver
 * releases beacon completions; packet ownership and status are unchanged. */
#include <stdint.h>
#include <stdatomic.h>
static atomic_uint beacon_done, beacon_flags, beacon_last, beacon_vif, beacon_attempts;
static void edgez_record_beacon_status(unsigned vif, uint32_t flags, unsigned attempts)
{
    atomic_fetch_add(&beacon_done, 1);
    atomic_fetch_or(&beacon_flags, flags);
    atomic_store(&beacon_last, flags);
    atomic_store(&beacon_vif, vif);
    atomic_store(&beacon_attempts, attempts);
}
unsigned mmwlan_edgez_beacon_tx_status(unsigned field)
{
    switch (field) {
    case 0: return atomic_load(&beacon_done);
    case 1: return atomic_load(&beacon_flags);
    case 2: return atomic_load(&beacon_last);
    case 3: return atomic_load(&beacon_vif);
    case 4: return atomic_load(&beacon_attempts);
    default: return 0;
    }
}
