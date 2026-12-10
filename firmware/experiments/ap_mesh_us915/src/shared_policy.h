/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SHARED_MESH_ID "EZ-MESH-TEST"
static inline bool shared_owns_rx(uint16_t mesh_vif,uint8_t received_vif)
{ return mesh_vif<=UINT8_MAX && mesh_vif==received_vif; }
/* This profile is explicitly open and has no forwarding implementation. */
static inline bool shared_debug_beacon(uint8_t *frame,size_t length)
{
    if(!frame || length<36 || (frame[0]&0xfc)!=0x80) return false;
    bool found=false;
    for(size_t p=36;p+2<=length;) {
        size_t n=frame[p+1];
        if(n>length-p-2) return false;
        if(frame[p]==113) {
            if(n!=7)return false;
            frame[p+6]=0;frame[p+8]&=(uint8_t)~8U;found=true;
        }
        p+=n+2;
        if(p==length)return found;
    }
    return false;
}
