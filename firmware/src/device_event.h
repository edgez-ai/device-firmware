/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EDGEZ_DEVICE_EVENT_H
#define EDGEZ_DEVICE_EVENT_H
#include "liblwm2m.h"
#define DEVICE_EVENT_OBJECT_ID 31031
#define DEVICE_EVENT_CAPACITY 16
#define DEVICE_EVENT_TOKEN_MAX 31
#define DEVICE_EVENT_PAYLOAD_MAX 127
enum device_event_time_basis {
    DEVICE_EVENT_TIME_UNKNOWN = 0,
    DEVICE_EVENT_TIME_UTC = 1,
    DEVICE_EVENT_TIME_UPTIME = 2,
};
/* Stable identity is (category, code); producer identifies the publishing module.
 * Tokens: [a-z][a-z0-9_.-]*, 1..31 bytes. The publisher copies all data.
 * Payload: explicit-length UTF-8 text, no embedded NUL, 0..127 bytes.
 * State is producer-specific (0 may mean unspecified); payload may carry JSON.
 * LwM2M source is optional and need not be a Geofence object.
 */
struct device_event_input {
    const char *category;
    const char *producer;
    uint16_t code; /* 1..65535; code 0 is reserved for empty slots. */
    enum device_event_time_basis time_basis;
    int64_t timestamp; /* Seconds; unknown=0, UTC>0, uptime>=0. */
    bool has_source;
    uint16_t source_object, source_instance;
    int32_t state;
    const char *payload;
    size_t payload_length;
};
extern lwm2m_object_t device_event_object;
/* Initialize once before the client starts. Never reset on reconnect. */
void device_event_init(void);
/* Wakaama thread only: other tasks/ISRs must enqueue to that thread first.
 * Invalid input returns false without modifying slots/sequence/observers.
 * ctx may be NULL when no client context exists; history still accumulates.
 */
bool device_event_publish(lwm2m_context_t *ctx, const struct device_event_input *input);
#endif
