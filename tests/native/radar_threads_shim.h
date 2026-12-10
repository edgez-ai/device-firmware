#pragma once
#include <pthread.h>
#define K_FOREVER 0
#define MBEDTLS_ERR_THREADING_USAGE_ERROR -30
typedef pthread_mutex_t mbedtls_platform_mutex_t;
typedef pthread_cond_t mbedtls_platform_condition_variable_t;
#define SYS_INIT(fn,level,priority) int test_crypto_boot(void) { _Static_assert(priority==0,"must precede heap init40");return fn(); }
static inline int k_mutex_init(pthread_mutex_t *m) {return pthread_mutex_init(m,0);}
static inline int k_mutex_lock(pthread_mutex_t *m,int forever) {(void)forever;return pthread_mutex_lock(m);}
static inline int k_mutex_unlock(pthread_mutex_t *m) {return pthread_mutex_unlock(m);}
static inline int k_condvar_init(pthread_cond_t *c) {return pthread_cond_init(c,0);}
static inline int k_condvar_signal(pthread_cond_t *c) {return pthread_cond_signal(c);}
/* Zephyr broadcasts return a nonnegative count, not POSIX0. */
static inline int k_condvar_broadcast(pthread_cond_t *c) {return pthread_cond_broadcast(c)?-1:1;}
static inline int k_condvar_wait(pthread_cond_t *c,pthread_mutex_t *m,int forever) {(void)forever;return pthread_cond_wait(c,m);}
void mbedtls_threading_set_alt(int (*)(pthread_mutex_t *),void (*)(pthread_mutex_t *),int (*)(pthread_mutex_t *),int (*)(pthread_mutex_t *),int (*)(pthread_cond_t *),void (*)(pthread_cond_t *),int (*)(pthread_cond_t *),int (*)(pthread_cond_t *),int (*)(pthread_cond_t *,pthread_mutex_t *));
