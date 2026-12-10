/* SPDX-License-Identifier: Apache-2.0 */
#include "ota_manifest.h"
#include "firmware_update.h"
#include <string.h>
static uint32_t be32(const uint8_t *p) {return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static int text(const uint8_t *p) {
    size_t i=0;while(i<32 && p[i]) {if(p[i]<33 || p[i]>126)return 0;++i;}
    if(!i || i==32)return 0;
    for(;i<32;++i)if(p[i])return 0;
    return 1;
}
int ota_manifest_parse(const uint8_t *h,size_t capacity,uint32_t minimum,const char *project,const char *target,struct ota_manifest *out) {
    if(!h || !out || !project || !target || memcmp(h,"EZOTA1\r\n",8) || be32(h+8)!=1) return FW_UNSUPPORTED_PACKAGE;
    for(int i=20;i<32;++i)if(h[i])return FW_UNSUPPORTED_PACKAGE;
    if(!text(h+32)||!text(h+64)||!text(h+96))return FW_UNSUPPORTED_PACKAGE;
    if(strcmp((const char *)h+32,project)||strcmp((const char *)h+64,target))return FW_UNSUPPORTED_PACKAGE;
    uint32_t size=be32(h+12),revision=be32(h+16);
    if(!size || size>capacity)return FW_NO_SPACE;
    if(!revision || revision<=minimum)return FW_INTEGRITY;
    memset(out,0,sizeof(*out));out->size=size;out->revision=revision;
    memcpy(out->project,h+32,32);memcpy(out->target,h+64,32);memcpy(out->version,h+96,32);memcpy(out->digest,h+128,32);
    return FW_INITIAL;
}
