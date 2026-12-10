#include "beacon_parser.h"
#include "edgez_mesh_beacon.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void)
{
    uint8_t s1g[64]={0x1c,7,0,0,0x52,0x37,0xcd,0xf3,0x5b,0xb6};
    /* 15-byte S1G header + next TBTT(3) + CSSID(4) + ANO(1). */
    s1g[23]=5;s1g[24]=4;s1g[25]=9;s1g[26]=10;
    struct hc33_beacon b;
    assert(hc33_parse_beacon(s1g,29,&b)==1);
    assert(b.kind==HC33_S1G_BEACON && b.ie_offset==23 && b.cssid_present);
    assert(b.ap_source && !b.mesh_source && b.tim && b.dtim_count==9 && b.dtim_period==10);
    for(size_t n=0;n<29;n++) (void)hc33_parse_beacon(s1g,n,&b);
    assert(hc33_parse_beacon(s1g,24,&b)==-1);
    uint8_t raw[384];size_t length;
    struct edgez_mesh_beacon_frame_config c={.mesh_id=(const uint8_t *)"EZ-MESH-TEST",.mesh_id_len=12,.beacon_interval_tu=100};
    const uint8_t mac[6]={0x50,0x37,0xcd,0xf3,0x5b,0xb6};
    memcpy(c.source,mac,6);memcpy(c.bssid,mac,6);
    assert(edgez_mesh_beacon_frame_encode(&c,raw,sizeof(raw),&length)==0);
    assert(hc33_parse_beacon(raw,length,&b)==1 && b.mesh_source && b.mesh_id && !b.ap_id);
    for(size_t n=0;n<length;n++) (void)hc33_parse_beacon(raw,n,&b);
    raw[10]^=4;assert(hc33_parse_beacon(raw,length,&b)==1 && !b.mesh_source && b.mesh_id);
    raw[0]=0x50;assert(hc33_parse_beacon(raw,length,&b)==0); /* Probe response is not a Beacon. */
    assert(hc33_parse_beacon(NULL,0,&b)==-1);
    assert(hc33_parse_beacon(raw,length,NULL)==-1);
    puts("Raw S1G optional fields, received TIM, real Mesh ID and truncation checks passed");
}
