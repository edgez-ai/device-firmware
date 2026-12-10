/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
/* Shared TLS/PSA allocator and key store are accessed by BLE and OTA tasks. */
#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_ALT
