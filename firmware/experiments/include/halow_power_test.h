/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define EZ_PWR_BYTES 64U
#define EZ_PWR_PACKETS 60U
#define EZ_PWR_PORT 45454U
#define EZ_PWR_AP_IP "192.0.2.1"
#define EZ_PWR_STA_IP "192.0.2.2"
static inline void ez_pwr_put32(uint8_t *p, uint32_t v)
{ p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v; }
static inline uint32_t ez_pwr_get32(const uint8_t *p)
{ return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]; }
static inline void ez_pwr_encode(uint8_t out[EZ_PWR_BYTES],uint32_t session,uint32_t seq)
{
    memcpy(out,"HC33PWR1",8); ez_pwr_put32(out+8,session); ez_pwr_put32(out+12,seq);
    for(size_t i=16;i<EZ_PWR_BYTES;i++) out[i]=(uint8_t)(seq+i);
}
static inline bool ez_pwr_decode(const uint8_t *p,size_t n,uint32_t *session,uint32_t *seq)
{
    if(n!=EZ_PWR_BYTES || memcmp(p,"HC33PWR1",8)) return false;
    *session=ez_pwr_get32(p+8); *seq=ez_pwr_get32(p+12);
    if(!*session || !*seq || *seq>EZ_PWR_PACKETS) return false;
    for(size_t i=16;i<EZ_PWR_BYTES;i++) if(p[i]!=(uint8_t)(*seq+i)) return false;
    return true;
}
