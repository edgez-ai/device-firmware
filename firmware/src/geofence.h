/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EDGEZ_GEOFENCE_H
#define EDGEZ_GEOFENCE_H
#include "liblwm2m.h"
#define GEOFENCE_OBJECT_ID 31030
#define GEOFENCE_MAX_INSTANCES 8
/* Versioned, endian-independent definitions; no runtime status is persisted. */
#define GEOFENCE_RECORD_SIZE (6 + GEOFENCE_MAX_INSTANCES * 317)
typedef int (*geofence_save_fn)(const uint8_t *, size_t);
extern lwm2m_object_t geofence_object;
/* Init before starting the client or on its thread, once per boot. All later
 * APIs run on the Wakaama thread; reconnect must not reset definitions. */
void geofence_init(geofence_save_fn save);
int geofence_restore(const uint8_t *record, size_t length);
int geofence_platform_init(void);
/* Accepted WGS84 fix and UTC seconds. Invalid input leaves all state unchanged. */
void geofence_update(lwm2m_context_t *ctx, double lat, double lon, int64_t timestamp);
#endif
