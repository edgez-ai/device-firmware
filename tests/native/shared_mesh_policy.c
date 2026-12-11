#include "shared_policy.h"
#include "edgez_mesh_beacon.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
 assert(shared_owns_rx(0,0));assert(!shared_owns_rx(0,1));
 assert(!shared_owns_rx(UINT16_MAX,255));assert(!shared_owns_rx(256,0));
 assert(!shared_owns_rx(UINT8_MAX,UINT8_MAX));
 uint8_t sg[32]={0x1c};
 assert(shared_is_beacon(sg,15));assert(!shared_is_beacon(sg,14));
 sg[1]=7;assert(shared_is_beacon(sg,23));assert(!shared_is_beacon(sg,22));
 assert(shared_owns_unassigned_beacon(0,255,sg,23));
 assert(!shared_owns_unassigned_beacon(0,1,sg,23));
 assert(!shared_owns_unassigned_beacon(255,255,sg,23));
 sg[0]=0x1d;assert(!shared_is_beacon(sg,32));sg[0]=0xd0;
 assert(!shared_is_beacon(sg,32));assert(!shared_owns_unassigned_beacon(0,255,sg,32));
 sg[0]=0x80;assert(!shared_is_beacon(sg,32));
 assert(!shared_is_beacon(NULL,36));
 const uint8_t ap[6]={2,1,2,3,4,5};const uint8_t ssid[]="test-ap";
 uint8_t request[80]={0x40};memset(request+4,255,6);memset(request+16,255,6);
 request[24]=0;request[25]=sizeof(ssid)-1;memcpy(request+26,ssid,sizeof(ssid)-1);
 size_t request_len=26+sizeof(ssid)-1;
 assert(shared_ap_rx_owner(request,request_len,ap,ssid,sizeof(ssid)-1)==SHARED_AP_PROBE);
 assert(shared_ap_rx_owner(request,request_len-1,ap,ssid,sizeof(ssid)-1)==SHARED_NOT_AP);
 request[26]='x';assert(shared_ap_rx_owner(request,request_len,ap,ssid,sizeof(ssid)-1)==SHARED_NOT_AP);
 request[25]=0;assert(shared_ap_rx_owner(request,26,ap,ssid,sizeof(ssid)-1)==SHARED_AP_PROBE);
 request[26]=114;request[27]=0;assert(shared_ap_rx_owner(request,28,ap,ssid,sizeof(ssid)-1)==SHARED_NOT_AP);
 request[1]=0x40;assert(shared_ap_rx_owner(request,26,ap,ssid,sizeof(ssid)-1)==SHARED_NOT_AP);request[1]=0;
 request[0]=0xb0;memcpy(request+4,ap,6);memcpy(request+16,ap,6);
 assert(shared_ap_rx_owner(request,24,ap,ssid,sizeof(ssid)-1)==SHARED_AP_DIRECTED);
 request[4]^=4;assert(shared_ap_rx_owner(request,24,ap,ssid,sizeof(ssid)-1)==SHARED_NOT_AP);request[4]^=4;
 request[0]=8;request[1]=1;assert(shared_ap_rx_owner(request,24,ap,ssid,sizeof(ssid)-1)==SHARED_AP_DIRECTED);
 request[1]=3;assert(shared_ap_rx_owner(request,24,ap,ssid,sizeof(ssid)-1)==SHARED_NOT_AP);
 uint8_t b[384];size_t n;
 struct edgez_mesh_beacon_frame_config c={.mesh_id=(const uint8_t*)SHARED_MESH_ID,.mesh_id_len=sizeof(SHARED_MESH_ID)-1,.beacon_interval_tu=100};
 c.source[0]=2;c.source[5]=1;memcpy(c.bssid,c.source,6);
 assert(edgez_mesh_beacon_frame_encode(&c,b,sizeof(b),&n)==0);
 assert(shared_debug_beacon(b,n));
 bool seen=false;for(size_t p=36;p+2<n;p+=b[p+1]+2)if(b[p]==113){assert(b[p+6]==0 && !(b[p+8]&8));seen=true;}
 assert(seen);assert(!shared_debug_beacon(b,n-1));
 b[0]=0xd0;assert(!shared_debug_beacon(b,n));
 puts("Shared RX ownership and real Mesh beacon open-auth/forwarding normalization passed");
}
