/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EDGEZ_FIRMWARE_UPDATE_H
#define EDGEZ_FIRMWARE_UPDATE_H
#include "liblwm2m.h"
enum fw_state { FW_IDLE, FW_DOWNLOADING, FW_DOWNLOADED, FW_UPDATING };
enum fw_result { FW_INITIAL, FW_SUCCESS, FW_NO_SPACE, FW_NO_RAM, FW_CONNECTION_LOST,
    FW_INTEGRITY, FW_UNSUPPORTED_PACKAGE, FW_INVALID_URI, FW_FAILED, FW_UNSUPPORTED_PROTOCOL };
extern lwm2m_object_t firmware_update_object;
void firmware_update_init(void);
/* Wakaama task only. Call regularly, including while disconnected. */
void firmware_update_step(lwm2m_context_t *ctx, bool registered);
bool firmware_update_busy(void);
/* Platform boundary: worker owns SDK state; publish atomic snapshots to poll. */
int fw_backend_init(void);
bool fw_backend_supported(void);
int fw_backend_start(const char *uri);
int fw_backend_poll(int *result);
void fw_backend_cancel(void);
int fw_backend_prepare(void);
void fw_backend_reboot(void);
int fw_backend_confirm(void);
int64_t fw_backend_now_ms(void);
#endif
