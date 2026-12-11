/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "edgez_rf_backend.h"
struct mmpkt;
#if defined(AP_MESH_BATMAN_HTTP) && AP_MESH_BATMAN_HTTP
#define SHARED_FRAME_MAX 1664U
#else
#define SHARED_FRAME_MAX 768U
#endif
struct shared_radio_request {
    enum { SHARED_VALIDATE, SHARED_REMOVE, SHARED_CHANNEL, SHARED_BSS, SHARED_PEER, SHARED_TX } op;
    uint16_t vif, aid, interval;
    uint8_t dtim;
    uint32_t cssid;
    const struct edgez_umac_channel *channel;
    const struct edgez_umac_tx_request *tx;
    const uint8_t *peer;
    enum edgez_umac_peer_state state;
};
struct shared_radio_hooks {
    void (*rx)(const struct edgez_umac_rx_frame *);
    void (*tx)(const struct edgez_umac_tx_status *);
    void (*restart)(void);
};
int mmwlan_shared_call(struct shared_radio_request *);
void mmwlan_shared_attach(uint16_t vif, const struct shared_radio_hooks *);
bool mmwlan_shared_rx(struct mmpkt *, uint16_t);
bool mmwlan_shared_tx_status(struct mmpkt *);
void mmwlan_shared_restart(void);
int shared_mesh_run(void);
