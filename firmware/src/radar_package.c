/* SPDX-License-Identifier: Apache-2.0 */
#include "radar_package.h"
#include <string.h>
static uint32_t be32(const uint8_t *p) {return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void put32(uint8_t *p,uint32_t v) {p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static int text(const uint8_t *p) {
 size_t i=0;while(i<32 && p[i]) {if(p[i]<33 || p[i]>126)return -1;++i;}
 if(!i || i==32)return -1;
 for(;i<32;++i)if(p[i])return -1;
 return 0;
}
int radar_package_parse(const uint8_t *h,const char *hw,const char *project,uint32_t minimum,
 radar_signature_fn verify,struct radar_package *p) {
 if(!h || !hw || !project || !verify || !p || memcmp(h,"EZRAD1\r\n",8) || be32(h+8)!=1 ||
 be32(h+20)!=RADAR_PACKAGE_BLOCK || text(h+32) || text(h+64) || text(h+96) || text(h+128))return -1;
 uint32_t size=be32(h+12),rev=be32(h+16),count=be32(h+24),depth=be32(h+28),d=0,n=1;
 if(!size || size>512U*1024U || !rev || count!=(size+1023U)/1024U)return -1;
 while(n<count) {n*=2;++d;}
 if(depth!=d || depth>RADAR_PACKAGE_MAX_DEPTH || verify(h,RADAR_PACKAGE_SIGNED,h+224))return -1;
 if(rev<minimum || strcmp((const char *)h+32,"IWRL6432") || strcmp((const char *)h+64,hw) || strcmp((const char *)h+96,project))return -2;
 memset(p,0,sizeof(*p));p->size=size;p->revision=rev;p->count=count;p->depth=depth;
 memcpy(p->hardware,h+64,32);memcpy(p->project,h+96,32);memcpy(p->version,h+128,32);
 memcpy(p->digest,h+160,32);memcpy(p->root,h+192,32);return 0;
}
size_t radar_package_wire_size(const struct radar_package *p) {
 return RADAR_PACKAGE_HEADER+p->size+(size_t)p->count*(8+32*p->depth);
}
int radar_package_block(const struct radar_package *p,uint32_t index,const uint8_t *data,size_t len,
 const uint8_t *proof,radar_hash_fn hash) {
 uint8_t leaf[9],node[65],digest[32];
 if(!p || !data || !hash || p->depth>RADAR_PACKAGE_MAX_DEPTH || index>=p->count || (p->depth && !proof))return -1;
 size_t expected=p->size-index*RADAR_PACKAGE_BLOCK;if(expected>RADAR_PACKAGE_BLOCK)expected=RADAR_PACKAGE_BLOCK;
 if(len!=expected)return -1;
 leaf[0]=0;put32(leaf+1,index);put32(leaf+5,(uint32_t)len);
 if(hash(leaf,9,data,len,digest))return -1;
 for(uint32_t d=0;d<p->depth;++d) {
  node[0]=1;
  if((index>>d)&1) {memcpy(node+1,proof+32*d,32);memcpy(node+33,digest,32);}
  else {memcpy(node+1,digest,32);memcpy(node+33,proof+32*d,32);}
  if(hash(node,sizeof(node),NULL,0,digest))return -1;
 }
 return memcmp(digest,p->root,32)?-1:0;
}
