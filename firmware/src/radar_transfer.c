/* SPDX-License-Identifier: Apache-2.0 */
#include "radar_transfer.h"
#include <string.h>
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[3]<<24|(uint32_t)p[2]<<16|(uint32_t)p[1]<<8|p[0];}
/* TI SWRU599C4.7:192-byte multicore header. ROM performs native CRC check
 * at close; preflight rejects wrong container/target/geometry before erase. */
static int image_type(const uint8_t *p,size_t n,size_t total) {
 if(n<192 || total<192 || le32(p)!=0x5254534d || le32(p+188)!=0x444e454d ||
 le32(p+8)!=0 || le32(p+20)!=total)return -1;
 uint32_t count=le32(p+4);if(!count || count>2)return -1;
 size_t sum=192;
 for(uint32_t i=0;i<count;++i) {
  uint32_t magic=le32(p+28+32*i),size=le32(p+44+32*i);
  if((magic!=0x3551 && magic!=0xb551) || !size || size>total-sum)return -1;
  sum+=size;
 }
 return 0;
}
int radar_transfer(const struct radar_transfer_io *io,const uint8_t *expected,const char *hw,
 const char *project,uint32_t minimum,uint8_t *header,struct radar_package *p) {
 uint8_t data[RADAR_PACKAGE_BLOCK],proof[32*RADAR_PACKAGE_MAX_DEPTH],record[8],digest[32];
 if(!io || !io->read || !io->length || !io->cancelled || !io->hash_begin || !io->hash_update || !io->hash_end || !header || !p)return 6;
 if((!io->begin != !io->write) || (!io->begin != !io->finish))return 6;
 if(io->cancelled(io->ctx))return 10;
 if(io->read(io->ctx,header,RADAR_PACKAGE_HEADER))return 4;
 if(expected && memcmp(expected,header,RADAR_PACKAGE_HEADER))return 5;
 int parsed=radar_package_parse(header,hw,project,minimum,io->verify,p);
 if(parsed)return parsed==-2?6:5;
 if(io->length(io->ctx,radar_package_wire_size(p)))return 5;
 if(io->hash_begin(io->ctx))return 5;
 for(uint32_t i=0;i<p->count;++i) {
  if(io->cancelled(io->ctx))return 10;
  if(io->read(io->ctx,record,8))return 4;
  uint32_t n=get32(record+4);size_t expected_len=p->size-i*RADAR_PACKAGE_BLOCK;if(expected_len>RADAR_PACKAGE_BLOCK)expected_len=RADAR_PACKAGE_BLOCK;
  if(get32(record)!=i || n!=expected_len)return 5;
  if((p->depth && io->read(io->ctx,proof,p->depth*32)) || io->read(io->ctx,data,n))return 4;
  if(radar_package_block(p,i,data,n,proof,io->hash) || io->hash_update(io->ctx,data,n))return 5;
  if(!i && image_type(data,n,p->size))return 6;
  if(io->cancelled(io->ctx))return 10;
  if(io->begin && !i && io->begin(io->ctx,p->size))return 8;
  if(io->write && io->write(io->ctx,data,n))return 8;
 }
 if(io->hash_end(io->ctx,digest) || memcmp(digest,p->digest,32))return 5;
 if(io->cancelled(io->ctx))return 10;
 if(io->finish && io->finish(io->ctx))return 8;
 return 0;
}
