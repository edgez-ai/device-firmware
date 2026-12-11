/* SPDX-License-Identifier: Apache-2.0 */
#include <stdbool.h>
#include "mmdrv.h"

/* RF-only radio owner: request delivery of discovery frames on its configured
 * channel. This does not start a scan job, change channel, or transmit probes.
 * Firmware receive-filter behavior is verified independently on the bench. */
int hc33_mesh_discovery_rx(bool enable)
{
    return (int)mmdrv_cfg_scan(enable);
}
