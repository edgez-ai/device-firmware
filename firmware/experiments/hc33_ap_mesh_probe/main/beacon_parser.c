/* SPDX-License-Identifier: Apache-2.0 */
#include "beacon_parser.h"
#include <string.h>
int hc33_parse_beacon(const uint8_t *f, size_t n, struct hc33_beacon *b)
{
    static const uint8_t ap[6]={0x52,0x37,0xcd,0xf3,0x5b,0xb6};
    static const uint8_t mesh[6]={0x50,0x37,0xcd,0xf3,0x5b,0xb6};
    static const uint8_t old_mesh[6]={0x52,0x37,0xcd,0xf3,0x5b,0xf6};
    if (!b) return -1;
    memset(b,0,sizeof(*b));
    if (!f || n<2) return -1;
    b->fc=(uint16_t)f[0]|((uint16_t)f[1]<<8);
    if ((b->fc&0x00ff)==0x0080) {
        b->kind=HC33_LEGACY_BEACON;
        if(n<36) return -1;
        memcpy(b->source,f+10,6);memcpy(b->bssid,f+16,6);b->ie_offset=36;
    } else if ((b->fc&0x00ff)==0x001c) {
        b->kind=HC33_S1G_BEACON;
        if(n<15) return -1;
        memcpy(b->source,f+4,6);memcpy(b->bssid,f+4,6);b->ie_offset=15;
        /* SDK dot11_s1g_beacon_hdr (15 bytes), then optional next-TBTT,
         * compressed SSID and ANO, in that order. Short Beacons may omit SSID. */
        if(b->fc&(1u<<8)) b->ie_offset+=3;
        if(b->fc&(1u<<9)) {b->ie_offset+=4;b->cssid_present=true;}
        if(b->fc&(1u<<10)) b->ie_offset+=1;
        if(b->ie_offset>n) return -1;
    } else return 0;
    b->ap_source=!memcmp(b->source,ap,6);
    b->mesh_source=!memcmp(b->source,mesh,6)||!memcmp(b->source,old_mesh,6);
    size_t p=b->ie_offset;
    while(p<n) {
        if(n-p<2 || f[p+1]>n-p-2) return -1;
        size_t len=f[p+1];const uint8_t *v=f+p+2;
        if(f[p]==0 && len==sizeof("EZ-AP-MESH-TEST")-1 && !memcmp(v,"EZ-AP-MESH-TEST",len)) b->ap_id=true;
        if(f[p]==114 && len==sizeof("EZ-MESH-TEST")-1 && !memcmp(v,"EZ-MESH-TEST",len)) b->mesh_id=true;
        if(f[p]==5 && len>=2) {b->tim=true;b->dtim_count=v[0];b->dtim_period=v[1];}
        p+=len+2;
    }
    return 1;
}
