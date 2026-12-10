/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EZ_DEV54_HALOW_SLEEP_H
#define EZ_DEV54_HALOW_SLEEP_H
#include "liblwm2m.h"
#include <stdbool.h>
extern lwm2m_object_t halow_sleep;
/* All object callbacks and step calls run on the Wakaama thread. */
/* Bracket native packet handling to deduplicate Execute retransmissions. */
void halow_sleep_request_begin(void *peer, const uint8_t *packet, size_t length);
void halow_sleep_request_end(void);
void halow_sleep_forget_requests(void);
bool halow_sleep_pending(void);
bool halow_sleep_active(void);
/* Advance the deferred Execute/timed wake; -1 means no deadline. */
int halow_sleep_step(lwm2m_context_t *ctx, bool online);
/* Platform boundary: keep association, suspend IP TX, negotiate WNM powerdown.
 * Results: 0 success, positive mmwlan_status, negative local errno. */
struct halow_sleep_exchange { uint16_t mid; uint8_t length, valid; uint8_t token[8]; };
void halow_sleep_exchange_save(struct halow_sleep_exchange *key);
void halow_sleep_exchange_restore(const struct halow_sleep_exchange *key);
/* Terminal cold sleep: preflight has no radio/power side effects.
 * Enter returns only on error; never substitute WNM/light sleep. */
int halow_deep_sleep_validate(uint32_t seconds);
int halow_deep_sleep_enter(uint32_t seconds, uint32_t cycles);
void halow_deep_sleep_boot(void);
void halow_sleep_cold_woke(uint32_t seconds, uint32_t cycles, int reason, int64_t elapsed_ms);
int halow_wnm_enter(void);
int halow_wnm_exit(void);
#endif
