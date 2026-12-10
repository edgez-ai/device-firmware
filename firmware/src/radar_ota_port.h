/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include "iwrl6432_port.h"
bool radar_ota_port_capable(void);
int radar_ota_port_recovery_boot(void);
int radar_ota_port_enter(void);
int radar_ota_port_activate(char version[32]);
void radar_ota_port_release(bool recovery);
