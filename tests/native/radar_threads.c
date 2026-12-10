#include "radar_threads_shim.h"
#include <assert.h>
#include <stdio.h>
static int (*mi)(pthread_mutex_t *),(*ml)(pthread_mutex_t *),(*mu)(pthread_mutex_t *);
static int (*ci)(pthread_cond_t *),(*cs)(pthread_cond_t *),(*cb)(pthread_cond_t *),(*cw)(pthread_cond_t *,pthread_mutex_t *);
static void (*md)(pthread_mutex_t *),(*cd)(pthread_cond_t *);
void mbedtls_threading_set_alt(int (*a)(pthread_mutex_t *),void (*b)(pthread_mutex_t *),int (*c)(pthread_mutex_t *),int (*d)(pthread_mutex_t *),int (*e)(pthread_cond_t *),void (*f)(pthread_cond_t *),int (*g)(pthread_cond_t *),int (*h)(pthread_cond_t *),int (*i)(pthread_cond_t *,pthread_mutex_t *)){mi=a;md=b;ml=c;mu=d;ci=e;cd=f;cs=g;cb=h;cw=i;}
int test_crypto_boot(void);
static pthread_mutex_t m;static pthread_cond_t cv;static int ready,counter;
static void *increment(void *arg) {(void)arg;assert(!ml(&m));while(!ready)assert(!cw(&cv,&m));assert(!mu(&m));for(int i=0;i<10000;++i){assert(!ml(&m));++counter;assert(!mu(&m));}return 0;}
int main(void){assert(!test_crypto_boot());assert(mi&&ml&&mu&&ci&&cs&&cb&&cw&&md&&cd);assert(!mi(&m));assert(!ci(&cv));pthread_t a,b;assert(!pthread_create(&a,0,increment,0));assert(!pthread_create(&b,0,increment,0));assert(!ml(&m));ready=1;assert(!cs(&cv));assert(!cb(&cv));assert(!mu(&m));pthread_join(a,0);pthread_join(b,0);assert(counter==20000);md(&m);cd(&cv);pthread_mutex_destroy(&m);pthread_cond_destroy(&cv);puts("real crypto ALT registration/mutex/condition/broadcast-count mapping passed");return 0;}
