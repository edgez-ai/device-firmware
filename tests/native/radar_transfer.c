/* Real package + ROM stream integration under ASan/UBSan, no hardware. */
#include "radar_transfer.h"
#include "iwrl6432_bootloader.h"
#include <openssl/evp.h>
#include <openssl/ecdsa.h>
#include <openssl/x509.h>
#include <openssl/sha.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static EVP_PKEY *public_key;
static int digest(const void *p,size_t n,const void *second,size_t second_len,uint8_t out[32]) {SHA256_CTX h;SHA256_Init(&h);SHA256_Update(&h,p,n);if(second_len)SHA256_Update(&h,second,second_len);return SHA256_Final(out,&h)==1?0:-1;}
static int verify(const uint8_t *p,size_t n,const uint8_t sig[64]) {
 ECDSA_SIG *s=ECDSA_SIG_new();assert(s);assert(ECDSA_SIG_set0(s,BN_bin2bn(sig,32,NULL),BN_bin2bn(sig+32,32,NULL)));
 unsigned char der[80],*at=der;int k=i2d_ECDSA_SIG(s,&at);ECDSA_SIG_free(s);
 EVP_MD_CTX *m=EVP_MD_CTX_new();assert(m);int rc=EVP_DigestVerifyInit(m,NULL,EVP_sha256(),NULL,public_key)==1 && EVP_DigestVerifyUpdate(m,p,n)==1 && EVP_DigestVerifyFinal(m,der,k)==1;
 EVP_MD_CTX_free(m);return rc?0:-1;
}
struct test {uint8_t *wire,*flashed;size_t size,off,flashed_n,fail_after;SHA256_CTX sha;int calls,cancel_at,begun,finished,bad_ack,nack_at,sends,header_pending,timeout_at,bad_status,bad_status_checksum,partial_tx;uint8_t op,ack[11],tx_header[4];size_t ack_off,ack_len;struct iwrl_bl_stream uart;};
static int read_wire(void *v,uint8_t *p,size_t n) {struct test *t=v;++t->calls;if(n>t->size-t->off || (t->fail_after && t->off+n>t->fail_after))return -1;memcpy(p,t->wire+t->off,n);t->off+=n;return 0;}
static int content(void *v,size_t n) {return ((struct test *)v)->size==n?0:-1;}
static int cancel(void *v) {struct test *t=v;return t->cancel_at>=0 && t->calls>=t->cancel_at;}
static int hbegin(void *v) {return SHA256_Init(&((struct test *)v)->sha)==1?0:-1;}
static int hupdate(void *v,const uint8_t *p,size_t n){return SHA256_Update(&((struct test *)v)->sha,p,n)==1?0:-1;}
static int hend(void *v,uint8_t out[32]){return SHA256_Final(out,&((struct test *)v)->sha)==1?0:-1;}
static uint32_t b32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static int tx(void *v,const uint8_t *p,size_t n) {
 struct test *t=v;
 if(!t->header_pending){assert(n==4 && p[0]==0xaa);if(t->partial_tx)return 2;memcpy(t->tx_header,p,4);t->header_pending=1;return 0;}
 t->header_pending=0;assert((((unsigned)t->tx_header[1]<<8)|t->tx_header[2])==n+2);uint8_t checksum=0;for(size_t i=0;i<n;++i)checksum=(uint8_t)(checksum+p[i]);assert(checksum==t->tx_header[3]);t->op=p[0];t->ack_off=0;uint8_t status=0xcc;
 if(t->op==0x21) {assert(n==17 && b32(p+5)==2 && b32(p+9)==4 && !b32(p+13));t->begun++;}
 else if(t->op==0x24) {assert(n>1 && n<=241);t->sends++;if(t->sends==t->nack_at)status=0x33;else{memcpy(t->flashed+t->flashed_n,p+1,n-1);t->flashed_n+=n-1;}}
 else if(t->op==0x22) {assert(n==5 && b32(p+1)==2);t->finished++;}
 else assert(t->op==0x20 || t->op==0x23);
 uint8_t ack[]={0,4,status,0,status};memcpy(t->ack,ack,5);t->ack_len=5;
 if(t->op==0x23) {memset(t->ack,0,11);t->ack[1]=10;t->ack_len=11;if(t->bad_status){t->ack[5]=8;t->ack[2]=8;}if(t->bad_status_checksum)t->ack[2]^=1;}
 if(t->bad_ack)t->ack[2]^=1;if(t->op==0x24 && t->sends==t->timeout_at)t->ack_len=0;return 0;
}
static int rx(void *v,uint8_t *p,size_t n,uint32_t timeout) {struct test *t=v;(void)timeout;if(t->ack_off>=t->ack_len)return 0;if(n>1)n=1;memcpy(p,t->ack+t->ack_off,n);t->ack_off+=n;return (int)n;}
static void flush(void *v) {(void)v;}
static struct iwrl_bl_timeouts timing;
static int begin(void *v,size_t n) {struct iwrl_port p={tx,rx,flush,v};int rc=iwrl_bl_connect(&p,&timing,1);return rc?rc:iwrl_bl_begin(&p,&timing,n,&((struct test *)v)->uart);}
static int write_data(void *v,const uint8_t *data,size_t n) {struct iwrl_port p={tx,rx,flush,v};return iwrl_bl_write(&p,&timing,&((struct test *)v)->uart,data,n);}
static int finish(void *v) {struct iwrl_port p={tx,rx,flush,v};return iwrl_bl_finish(&p,&timing,&((struct test *)v)->uart);}
int main(int argc,char **argv) {
 assert(argc==5);FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);uint8_t *wire=malloc(size?size:1);assert(wire);assert(fread(wire,1,size,f)==(size_t)size);fclose(f);
 f=fopen(argv[2],"rb");assert(f);public_key=d2i_PUBKEY_fp(f,NULL);assert(public_key);fclose(f);
 int mode=atoi(argv[3]),want=atoi(argv[4]);struct test t={.wire=wire,.size=(size_t)size,.cancel_at=-1};t.flashed=malloc(512*1024);assert(t.flashed);iwrl_bl_default_timeouts(&timing);
 struct radar_transfer_io io={.ctx=&t,.read=read_wire,.length=content,.cancelled=cancel,.hash_begin=hbegin,.hash_update=hupdate,.hash_end=hend,.hash=digest,.verify=verify};
 uint8_t header[RADAR_PACKAGE_HEADER],saved[RADAR_PACKAGE_HEADER];struct radar_package p;int rc=radar_transfer(&io,NULL,"test-board","radar",1,header,&p);
 assert(t.begun==0 && t.flashed_n==0);
 if(!rc && mode) {
  memcpy(saved,header,sizeof(saved));t.off=0;t.calls=0;
  if(mode==2)t.bad_ack=1;
  if(mode==3)t.nack_at=2;
  if(mode==4)t.cancel_at=1;
  if(mode==7)t.timeout_at=2;
  if(mode==8)t.bad_status=1;
  if(mode==9)t.bad_status_checksum=1;
  if(mode==10)t.partial_tx=1;
  if(mode==6)t.fail_after=t.size/2;
  if(mode==5)t.wire[t.size-1]^=1; /* second-pass substitution after verified first pass */
  io.begin=begin;io.write=write_data;io.finish=finish;
  if(mode==11) {
   uint8_t *image=malloc(p.size);assert(image);size_t off=RADAR_PACKAGE_HEADER,written=0;
   for(uint32_t i=0;i<p.count;++i){uint32_t n=b32(t.wire+off+4);off+=8+32*p.depth;memcpy(image+written,t.wire+off,n);off+=n;written+=n;}
   struct iwrl_port port={tx,rx,flush,&t};rc=iwrl_bl_download(&port,&timing,image,p.size,NULL,NULL);free(image);
  } else rc=radar_transfer(&io,saved,"test-board","radar",1,header,&p);
  if(mode==1 || mode==11) {assert(rc==0 && t.finished==1 && t.flashed_n==p.size);
   size_t off=RADAR_PACKAGE_HEADER,written=0;
   for(uint32_t i=0;i<p.count;++i) {uint32_t n=b32(t.wire+off+4);off+=8+32*p.depth;assert(!memcmp(t.flashed+written,t.wire+off,n));off+=n;written+=n;}
}
  else if(mode!=8 && mode!=9)assert(!t.finished);
  if(mode==7)assert(t.sends==2 && t.uart.failed);
 }
 if(rc!=want) {fprintf(stderr,"result %d expected %d\n",rc,want);return 1;}
 if(rc && t.uart.failed && t.uart.size){struct iwrl_port port={tx,rx,flush,&t};assert(iwrl_bl_write(&port,&timing,&t.uart,(const uint8_t *)"x",1)==IWRL_ERR_ARGUMENT);}
 EVP_PKEY_free(public_key);free(t.flashed);free(wire);puts("radar signed stream + real ROM framing passed");return 0;
}
