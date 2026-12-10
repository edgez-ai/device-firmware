/* SPDX-License-Identifier: Apache-2.0 */
#include "firmware_update.h"
#include <zephyr/kernel.h>
/* Current full EZ-DEV54 image starts at 0, spans the nominal secondary slot,
 * and has no MCUboot. Never open/erase that slot based on its misleading label.
 * docs/OTA.md and scripts/check_ota_layout.py document the measured blocker. */
int fw_backend_init(void) {return FW_INITIAL;}
bool fw_backend_supported(void) {return false;}
int fw_backend_start(const char *uri) {(void)uri;return FW_NO_SPACE;}
int fw_backend_poll(int *result) {*result=FW_INITIAL;return FW_IDLE;}
void fw_backend_cancel(void) {}
int fw_backend_prepare(void) {return FW_NO_SPACE;}
void fw_backend_reboot(void) {} /* Unreachable: no update can enter Downloaded. */
int fw_backend_confirm(void) {return FW_INITIAL;}
int64_t fw_backend_now_ms(void) {return k_uptime_get();}
