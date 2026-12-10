/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum hc33_beacon_kind { HC33_NOT_BEACON, HC33_LEGACY_BEACON, HC33_S1G_BEACON };
struct hc33_beacon {
    enum hc33_beacon_kind kind;
    uint16_t fc;
    uint8_t source[6], bssid[6];
    bool ap_source, mesh_source, ap_id, mesh_id, tim, cssid_present;
    uint8_t dtim_count, dtim_period;
    size_t ie_offset;
};
/* 1: complete Beacon, 0: other frame, -1: malformed/truncated Beacon. */
int hc33_parse_beacon(const uint8_t *frame, size_t length, struct hc33_beacon *out);
