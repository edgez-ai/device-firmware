/* SPDX-License-Identifier: Apache-2.0 */
#include "radar_update.h"
#include "radar_transfer.h"
#include "radar_ota_port.h"
#include "radar_app.h"
#include "radar_link.h"
#include "hardware_config.h"
#include "iwrl6432_bootloader.h"
#include "radar_trust.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <time.h>
#include <psa/crypto.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/tls_credentials.h>
#include <zephyr/sys/atomic.h>
static K_MUTEX_DEFINE(lock);
static K_SEM_DEFINE(work,0,1);
static K_THREAD_STACK_DEFINE(stack,8192);
static struct k_thread thread;
static struct radar_update_status status;
static atomic_t cancelled;
static int job;
static char source_uri[256];
static uint8_t candidate[RADAR_PACKAGE_HEADER];
static struct radar_package package;
static bool initialized,boot_loaded;
static uint32_t minimum_revision;
struct checkpoint {uint32_t magic,revision,recovery;char version[32];};
static struct checkpoint durable;
struct transfer {int fd;size_t content,consumed;int64_t deadline;psa_hash_operation_t hash;struct iwrl_bl_stream uart;bool destructive;};
static int load(const char *name,size_t n,settings_read_cb read,void *arg) {
 if(strcmp(name,"transaction"))return -ENOENT;
 if(n!=sizeof(durable) || read(arg,&durable,sizeof(durable))!=sizeof(durable) || durable.magic!=0x524f4d31 || durable.recovery>1 || !memchr(durable.version,0,32)) {memset(&durable,0,sizeof(durable));status.recovery=true;return -EINVAL;}
 minimum_revision=durable.revision;status.recovery=durable.recovery;
 if(!status.recovery)memcpy(status.current,durable.version,32);return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(radar_transaction,"radarota",NULL,load,NULL,NULL);
void radar_ota_boot_init(void) {
 if(boot_loaded)return;boot_loaded=true;
 int rc=settings_load_subtree("radarota");if(rc)status.recovery=true;
 if(status.recovery) {(void)radar_ota_port_recovery_boot();status.result=8;}
}
bool radar_ota_recovery(void) {k_mutex_lock(&lock,K_FOREVER);bool r=status.recovery;k_mutex_unlock(&lock);return r;}
static int checkpoint(bool recovery,uint32_t revision,const char *version) {
 struct checkpoint c={.magic=0x524f4d31,.revision=revision,.recovery=recovery};
 if(version)memcpy(c.version,version,32);
 int rc=settings_save_one("radarota/transaction",&c,sizeof(c));
 if(!rc)durable=c;
 return rc;
}
void radar_ota_snapshot(struct radar_update_status *out) {k_mutex_lock(&lock,K_FOREVER);*out=status;k_mutex_unlock(&lock);}
bool radar_ota_supported(void) {return initialized && RADAR_HAS_TRUST && hardware_mode_get()==HARDWARE_RADAR && strcmp(CONFIG_EZ_RADAR_OTA_HARDWARE,"unconfigured");}
static int hash(const void *p,size_t n,const void *second,size_t second_len,uint8_t out[32]) {
 size_t len=0;psa_hash_operation_t operation=PSA_HASH_OPERATION_INIT;
 psa_status_t rc=psa_hash_setup(&operation,PSA_ALG_SHA_256);
 if(!rc)rc=psa_hash_update(&operation,p,n);
 if(!rc && second_len)rc=psa_hash_update(&operation,second,second_len);
 if(!rc)rc=psa_hash_finish(&operation,out,32,&len);
 psa_hash_abort(&operation);return rc || len!=32;
}
static int signature(const uint8_t *h,size_t n,const uint8_t sig[64]) {
 uint8_t digest[32];psa_key_id_t key=0;psa_key_attributes_t a=PSA_KEY_ATTRIBUTES_INIT;
 if(hash(h,n,NULL,0,digest))return -1;
 psa_set_key_type(&a,PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));psa_set_key_bits(&a,256);
 psa_set_key_algorithm(&a,PSA_ALG_ECDSA(PSA_ALG_SHA_256));psa_set_key_usage_flags(&a,PSA_KEY_USAGE_VERIFY_HASH);
 psa_status_t rc=psa_import_key(&a,radar_public_key,65,&key);
 if(!rc)rc=psa_verify_hash(key,PSA_ALG_ECDSA(PSA_ALG_SHA_256),digest,32,sig,64);
 if(key)psa_destroy_key(key);psa_reset_key_attributes(&a);return rc? -1:0;
}
static int is_cancelled(void *p) {struct transfer *t=p;(void)t;return atomic_get(&cancelled);}
static int exact(void *p,uint8_t *out,size_t n) {
 struct transfer *t=p;
 while(n) {
  if(is_cancelled(t))return -ECANCELED;
  if(k_uptime_get()>t->deadline)return -ETIMEDOUT;
  int got=zsock_recv(t->fd,out,n,0);if(got<=0)return -EIO;
  out+=got;n-=(size_t)got;t->consumed+=(size_t)got;
 }
 return 0;
}
static int length(void *p,size_t n) {struct transfer *t=p;return t->content==n?0:-EINVAL;}
static int hash_begin(void *p) {struct transfer *t=p;t->hash=psa_hash_operation_init();return psa_hash_setup(&t->hash,PSA_ALG_SHA_256)!=PSA_SUCCESS;}
static int hash_update(void *p,const uint8_t *d,size_t n) {return psa_hash_update(&((struct transfer *)p)->hash,d,n)!=PSA_SUCCESS;}
static int hash_end(void *p,uint8_t out[32]) {size_t n;return psa_hash_finish(&((struct transfer *)p)->hash,out,32,&n)!=PSA_SUCCESS || n!=32;}
/* Strict bounded HTTPS/1.1 reader: no redirects, compression, chunked encoding,
 * credentials in URI or insecure verification fallback. MFL server required. */
static int open_https(struct transfer *t,const char *uri) {
 char host[128],port[6]="443",request[512],line[256];const char *p=uri+8,*path=strchr(p,'/'),*end=path?path:uri+strlen(uri),*colon=memchr(p,':',(size_t)(end-p));
 size_t hn=(size_t)((colon?colon:end)-p);if(strncmp(uri,"https://",8) || !hn || hn>=sizeof(host))return -EINVAL;
 for(size_t i=0;i<hn;++i)if(!((p[i]>='a'&&p[i]<='z')||(p[i]>='A'&&p[i]<='Z')||(p[i]>='0'&&p[i]<='9')||p[i]=='.'||p[i]=='-'))return -EINVAL;
 memcpy(host,p,hn);host[hn]=0;
 if(colon) {size_t n=end-colon-1;if(!n || n>5)return -EINVAL;memcpy(port,colon+1,n);port[n]=0;for(size_t i=0;i<n;++i)if(port[i]<'0'||port[i]>'9')return -EINVAL;unsigned long v=strtoul(port,NULL,10);if(!v||v>65535)return -EINVAL;}
 struct zsock_addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM},*addr=NULL;
 if(zsock_getaddrinfo(host,port,&hints,&addr))return -EHOSTUNREACH;
 t->fd=zsock_socket(addr->ai_family,SOCK_STREAM,IPPROTO_TLS_1_2);if(t->fd<0){zsock_freeaddrinfo(addr);return -ENOMEM;}
 struct timeval timeout={.tv_sec=5};sec_tag_t tag=33629;int verify=TLS_PEER_VERIFY_REQUIRED;
 int rc=zsock_setsockopt(t->fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
 if(!rc)rc=zsock_setsockopt(t->fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
 if(!rc)rc=zsock_setsockopt(t->fd,SOL_TLS,TLS_SEC_TAG_LIST,&tag,sizeof(tag));
 if(!rc)rc=zsock_setsockopt(t->fd,SOL_TLS,TLS_HOSTNAME,host,strlen(host));
 if(!rc)rc=zsock_setsockopt(t->fd,SOL_TLS,TLS_PEER_VERIFY,&verify,sizeof(verify));
 if(!rc)rc=zsock_connect(t->fd,addr->ai_addr,addr->ai_addrlen);zsock_freeaddrinfo(addr);if(rc)return -EIO;
 int len=snprintf(request,sizeof(request),"GET %s HTTP/1.1\r\nHost: %s:%s\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",path?path:"/",host,port);
 if(len<=0 || len>=(int)sizeof(request))return -EINVAL;
 for(int sent=0;sent<len;) {int n=zsock_send(t->fd,request+sent,len-sent,0);if(n<=0)return -EIO;sent+=n;}
 unsigned total=0,lines=0;bool has_length=false;
 for(;;) {
  size_t n=0;for(;;) {uint8_t c;if(++total>2048 || exact(t,&c,1))return -EIO;if(c=='\n')break;if(c!='\r'){if(n==sizeof(line)-1 || c<32 || c>=127)return -EINVAL;line[n++]=(char)c;}}
  line[n]=0;
  if(!lines++) {if(strcmp(line,"HTTP/1.1 200 OK") && strcmp(line,"HTTP/1.0 200 OK"))return -EIO;continue;}
  if(!n)break;
  if(!strncasecmp(line,"Content-Length:",15)) {if(has_length)return -EINVAL;char *tail;unsigned long sz=strtoul(line+15,&tail,10);if(*tail || !sz || sz>RADAR_PACKAGE_HEADER+512U*1024U+512U*(8+9*32))return -EINVAL;t->content=sz;has_length=true;}
  if(!strncasecmp(line,"Transfer-Encoding:",18))return -EINVAL;
  if(!strncasecmp(line,"Content-Encoding:",17) && strcasecmp(line+17," identity"))return -EINVAL;
 }
 t->consumed=0;return has_length?0:-EINVAL;
}
static int uart_begin(void *p,size_t n) {
 struct transfer *t=p;int rc=radar_ota_port_enter();if(rc)return rc;
 struct iwrl_bl_timeouts timing;iwrl_bl_default_timeouts(&timing);
 rc=iwrl_bl_connect(radar_link_port(),&timing,3);if(rc)return rc;
 /* Durable recovery marker before the first erase/open-download command. */
 rc=checkpoint(true,minimum_revision,status.current);if(rc)return rc;
 k_mutex_lock(&lock,K_FOREVER);status.recovery=true;status.current[0]=0;k_mutex_unlock(&lock);t->destructive=true;
 return iwrl_bl_begin(radar_link_port(),&timing,n,&t->uart);
}
static int uart_write(void *p,const uint8_t *d,size_t n) {struct iwrl_bl_timeouts timing;iwrl_bl_default_timeouts(&timing);return iwrl_bl_write(radar_link_port(),&timing,&((struct transfer *)p)->uart,d,n);}
static int uart_finish(void *p) {struct iwrl_bl_timeouts timing;iwrl_bl_default_timeouts(&timing);return iwrl_bl_finish(radar_link_port(),&timing,&((struct transfer *)p)->uart);}
static void worker(void *a,void *b,void *c) {
 (void)a;(void)b;(void)c;
 for(;;) {
  k_sem_take(&work,K_FOREVER);k_mutex_lock(&lock,K_FOREVER);int current_job=job;k_mutex_unlock(&lock);
  struct transfer t={.fd=-1,.deadline=k_uptime_get()+900000,.hash=PSA_HASH_OPERATION_INIT};
  uint8_t header[RADAR_PACKAGE_HEADER];struct radar_package parsed;int result=4;
  if(atomic_get(&cancelled) || time(NULL)<1700000000)goto done;
  int opened=open_https(&t,source_uri);
  if(opened) {result=opened==-ENOMEM?3:opened==-EINVAL?7:4;goto done;}
  struct radar_transfer_io io={.ctx=&t,.read=exact,.length=length,.cancelled=is_cancelled,.hash_begin=hash_begin,.hash_update=hash_update,.hash_end=hash_end,.hash=hash,.verify=signature};
  if(current_job==2) {io.begin=uart_begin;io.write=uart_write;io.finish=uart_finish;}
  result=radar_transfer(&io,current_job==2?candidate:NULL,CONFIG_EZ_RADAR_OTA_HARDWARE,CONFIG_EZ_RADAR_OTA_PROJECT,minimum_revision,header,&parsed);
  if(!result && t.consumed!=t.content)result=5;
  if(!result && current_job==1) {memcpy(candidate,header,sizeof(candidate));package=parsed;}
  if(!result && current_job==2) {
   char version[32]={0};result=8;
   if(!radar_ota_port_activate(version)) {
    /* Report the actual reply even when it is a fallback/wrong version.
     * A successful flash/checkpoint is a separate condition from observation. */
    k_mutex_lock(&lock,K_FOREVER);memcpy(status.current,version,32);k_mutex_unlock(&lock);
    if(!strcmp(version,package.version) && !checkpoint(false,package.revision,version)) {
     minimum_revision=package.revision;k_mutex_lock(&lock,K_FOREVER);status.recovery=false;k_mutex_unlock(&lock);result=1;
    }
   }
  }
 done:
  psa_hash_abort(&t.hash);if(t.fd>=0)zsock_close(t.fd);
  if(current_job==2)radar_ota_port_release(status.recovery);
  k_mutex_lock(&lock,K_FOREVER);
  if(atomic_get(&cancelled)) {status.state=0;status.result=job==3?0:10;status.package[0]=0;}
  else if(!result && current_job==1) {status.state=2;status.result=0;memcpy(status.package,package.version,32);}
  else {status.state=0;status.result=result?result:8;status.package[0]=0;}
  status.busy=false;k_mutex_unlock(&lock);
 }
}
void radar_ota_init(void) {
 if(initialized)return;
 radar_ota_boot_init();if(psa_crypto_init()!=PSA_SUCCESS)return;
 if(RADAR_HAS_TRUST && tls_credential_add(33629,TLS_CREDENTIAL_CA_CERTIFICATE,radar_ca,sizeof(radar_ca)))return;
 k_thread_create(&thread,stack,K_THREAD_STACK_SIZEOF(stack),worker,NULL,NULL,NULL,7,0,K_NO_WAIT);k_thread_name_set(&thread,"radar_ota");initialized=true;
}
int radar_ota_start(const char *uri) {
 k_mutex_lock(&lock,K_FOREVER);
 if(status.busy || status.state!=0) {k_mutex_unlock(&lock);return -EBUSY;}
 if(!radar_ota_supported() || hardware_config_pending()) {status.result=6;k_mutex_unlock(&lock);return -ENOTSUP;}
 size_t n=strlen(uri);if(!n || n>255) {k_mutex_unlock(&lock);return -EINVAL;}
 memcpy(source_uri,uri,n+1);status.state=1;status.result=0;status.busy=true;status.package[0]=0;job=1;atomic_clear(&cancelled);k_mutex_unlock(&lock);k_sem_give(&work);return 0;
}
int radar_ota_apply(void) {
 k_mutex_lock(&lock,K_FOREVER);
 if(status.busy || status.state!=2 || !radar_ota_supported() || !radar_ota_port_capable()) {k_mutex_unlock(&lock);return -EBUSY;}
 status.state=3;status.result=0;status.busy=true;job=2;atomic_clear(&cancelled);k_mutex_unlock(&lock);k_sem_give(&work);return 0;
}
int radar_ota_cancel(bool reset) {
 k_mutex_lock(&lock,K_FOREVER);
 if(status.state==3) {k_mutex_unlock(&lock);return -EBUSY;}
 job=reset?3:4;atomic_set(&cancelled,1);status.state=0;status.result=reset?0:10;status.package[0]=0;
 k_mutex_unlock(&lock);return 0;
}
