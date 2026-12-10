/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "edgez_mbedtls_user_config.h"
/* The prebuilt SAE shim uses legacy3.6 arithmetic, not the new TLS4 ABI.
 * Preserve its previous primitive layout; HTTPS uses the separate Zephyr TLS
 * targets and must not inject4.x TLS feature macros into3.6 headers. */
#undef MBEDTLS_SSL_PROTO_TLS1_2
#undef MBEDTLS_SSL_PROTO_TLS1_3
#undef MBEDTLS_SSL_TLS_C
#undef MBEDTLS_SSL_SRV_C
#undef MBEDTLS_SSL_CLI_C
#undef MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#undef MBEDTLS_X509_USE_C
#undef MBEDTLS_X509_CRT_PARSE_C
#undef MBEDTLS_PEM_PARSE_C

#undef MBEDTLS_SSL_SERVER_NAME_INDICATION
#undef MBEDTLS_SSL_MAX_FRAGMENT_LENGTH

/* Preserve prebuilt legacy contexts; the shared PSA backend itself is locked. */
#undef MBEDTLS_THREADING_C
#undef MBEDTLS_THREADING_ALT
