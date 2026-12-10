/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "liblwm2m.h"
struct radar_update_status { int state,result; bool busy,recovery; char current[32],package[32]; };
extern lwm2m_object_t radar_update_object;
void radar_update_init(void);
void radar_update_step(lwm2m_context_t *);
bool radar_update_busy(void);
/* Backend snapshots are copied under its lock; only worker touches network/UART. */
void radar_ota_init(void);
void radar_ota_snapshot(struct radar_update_status *);
bool radar_ota_supported(void);
int radar_ota_start(const char *uri);
int radar_ota_apply(void);
int radar_ota_cancel(bool reset);
/* Called before peripheral startup to load recovery state, never flashes. */
void radar_ota_boot_init(void);
bool radar_ota_recovery(void);
