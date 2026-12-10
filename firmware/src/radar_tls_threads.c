/* SPDX-License-Identifier: Apache-2.0 */
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <mbedtls/threading.h>
static int mutex_init(mbedtls_platform_mutex_t *m) {return k_mutex_init(m);}
static void mutex_destroy(mbedtls_platform_mutex_t *m) {(void)m;}
static int mutex_lock(mbedtls_platform_mutex_t *m) {return k_mutex_lock(m,K_FOREVER)?MBEDTLS_ERR_THREADING_USAGE_ERROR:0;}
static int mutex_unlock(mbedtls_platform_mutex_t *m) {return k_mutex_unlock(m)?MBEDTLS_ERR_THREADING_USAGE_ERROR:0;}
static int cond_init(mbedtls_platform_condition_variable_t *c) {return k_condvar_init(c);}
static void cond_destroy(mbedtls_platform_condition_variable_t *c) {(void)c;}
static int cond_signal(mbedtls_platform_condition_variable_t *c) {return k_condvar_signal(c);}
static int cond_broadcast(mbedtls_platform_condition_variable_t *c) {return k_condvar_broadcast(c)<0?MBEDTLS_ERR_THREADING_USAGE_ERROR:0;}
static int cond_wait(mbedtls_platform_condition_variable_t *c,mbedtls_platform_mutex_t *m) {return k_condvar_wait(c,m,K_FOREVER)?MBEDTLS_ERR_THREADING_USAGE_ERROR:0;}
static int crypto_threads(void) {
 mbedtls_threading_set_alt(mutex_init,mutex_destroy,mutex_lock,mutex_unlock,
  cond_init,cond_destroy,cond_signal,cond_broadcast,cond_wait);
 return 0;
}
/* Initialize callbacks/global locks before Zephyr's Mbed TLS heap/PSA init
 * (POST_KERNEL CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, currently40). */
SYS_INIT(crypto_threads,POST_KERNEL,0);
