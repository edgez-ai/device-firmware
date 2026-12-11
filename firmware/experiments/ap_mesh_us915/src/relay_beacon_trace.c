/* SPDX-License-Identifier: Apache-2.0 */
#include <stdint.h>
#include "mmosal.h"
#include "mmlog.h"

/* Single writer and reader, both on the radio driver task. */
static struct {
    uint32_t time_ms;
    unsigned length;
    int status;
} recent[4];
static unsigned writes;

void relay_record_beacon(unsigned length, int status)
{
    unsigned slot = writes++ % 4;
    recent[slot].time_ms = mmosal_get_time_ms();
    recent[slot].length = length;
    recent[slot].status = status;
}

void relay_report_beacons(void)
{
    unsigned count = writes < 4 ? writes : 4;
    MMLOG_ERR("relay STOP beacon_writes=%u\n", writes);
    for (unsigned i = 0; i < count; ++i) {
        unsigned slot = (writes - count + i) % 4;
        MMLOG_ERR("relay Beacon t=%lu len=%u write_rc=%d\n",
                  (unsigned long)recent[slot].time_ms, recent[slot].length,
                  recent[slot].status);
    }
}
