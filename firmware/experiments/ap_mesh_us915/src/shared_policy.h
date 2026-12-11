/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define SHARED_MESH_ID "EZ-MESH-TEST"
static inline bool shared_owns_rx(uint16_t mesh_vif,uint8_t received_vif)
{ return mesh_vif<UINT8_MAX && mesh_vif==received_vif; }
/* Both legacy and S1G Beacons belong to discovery, including short S1G
 * headers with optional next-TBTT/CSSID/ANO fields. Never route a truncated
 * header or a different protocol version as discovery. */
static inline bool shared_is_beacon(const uint8_t *f,size_t n)
{
    if(!f || n<2 || (f[0]&3))return false;
    if((f[0]&0xfc)==0x80)return n>=36;
    if((f[0]&0xfc)!=0x1c)return false;
    uint16_t fc=(uint16_t)f[0]|((uint16_t)f[1]<<8);
    size_t header=15+((fc&0x0100)?3:0)+((fc&0x0200)?4:0)+((fc&0x0400)?1:0);
    return n>=header;
}
static inline bool shared_owns_unassigned_beacon(uint16_t mesh_vif,uint8_t received_vif,
                                                const uint8_t *f,size_t n)
{ return mesh_vif<UINT8_MAX && received_vif==UINT8_MAX && shared_is_beacon(f,n); }
enum shared_ap_rx_owner { SHARED_NOT_AP, SHARED_AP_DIRECTED, SHARED_AP_PROBE };
/* mac80211 performs address/BSS demultiplexing after the radio driver. Native
 * UMAC instead trusts the firmware VIF, which is insufficient for a raw Mesh
 * interface receiving broadcast discovery traffic. Never steal Mesh-ID probes. */
static inline enum shared_ap_rx_owner shared_ap_rx_owner(const uint8_t *f,size_t n,
        const uint8_t ap[6],const uint8_t *ssid,size_t ssid_len)
{
    if(!f || !ap || n<24 || ssid_len>32 || (!ssid&&ssid_len)) return SHARED_NOT_AP;
    uint16_t fc=(uint16_t)f[0]|((uint16_t)f[1]<<8);
    if(fc&3) return SHARED_NOT_AP;
    unsigned type=(fc>>2)&3,sub=(fc>>4)&15;
    bool addressed=!memcmp(f+4,ap,6);
    if(type==2 && addressed && (fc&0x0300)==0x0100) return SHARED_AP_DIRECTED;
    if(type!=0) return SHARED_NOT_AP;
    if(addressed && !memcmp(f+16,ap,6) &&
        (sub==0 || sub==2 || sub==10 || sub==11 || sub==12 || sub==13 || sub==14))
        return SHARED_AP_DIRECTED;
    if(sub!=4 || (fc&0xc000)) return SHARED_NOT_AP;
    static const uint8_t broadcast[6]={255,255,255,255,255,255};
    if((!addressed&&memcmp(f+4,broadcast,6)) ||
        (memcmp(f+16,ap,6)&&memcmp(f+16,broadcast,6))) return SHARED_NOT_AP;
    bool found_ssid=false,match=false,mesh=false;
    for(size_t p=24;p<n;) {
        if(n-p<2 || f[p+1]>n-p-2) return SHARED_NOT_AP;
        size_t len=f[p+1];
        if(f[p]==0) {
            if(found_ssid)return SHARED_NOT_AP;
            found_ssid=true;match=len==0 || (len==ssid_len && !memcmp(f+p+2,ssid,len));
        }
        if(f[p]==114)mesh=true;
        p+=len+2;
    }
    return found_ssid&&match&&!mesh ? SHARED_AP_PROBE : SHARED_NOT_AP;
}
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
