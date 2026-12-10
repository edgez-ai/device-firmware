#include "shared_policy.h"
#include "edgez_mesh_beacon.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
 assert(shared_owns_rx(0,0));assert(!shared_owns_rx(0,1));
 assert(!shared_owns_rx(UINT16_MAX,255));assert(!shared_owns_rx(256,0));
 assert(!shared_owns_rx(UINT8_MAX,UINT8_MAX));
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
