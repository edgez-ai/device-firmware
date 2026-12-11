/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
struct edgez_umac_mesh_runtime;
struct edgez_mesh_rx_data;
struct edgez_umac_rx_frame;
bool batman_http_raw_receive(const struct edgez_umac_rx_frame *);
void batman_http_init(struct edgez_umac_mesh_runtime *,const uint8_t[6]);
int batman_http_receive(const struct edgez_mesh_rx_data *);
void batman_http_tick(void);
