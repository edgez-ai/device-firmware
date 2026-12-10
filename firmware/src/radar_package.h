/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define RADAR_PACKAGE_HEADER 288U
#define RADAR_PACKAGE_SIGNED 224U
#define RADAR_PACKAGE_BLOCK 1024U
#define RADAR_PACKAGE_MAX_DEPTH 10U
struct radar_package {
 uint32_t size, revision, count, depth;
 char hardware[32],project[32],version[32];
 uint8_t digest[32],root[32];
};
typedef int (*radar_hash_fn)(const void *,size_t,const void *,size_t,uint8_t[32]);
typedef int (*radar_signature_fn)(const uint8_t *,size_t,const uint8_t[64]);
/* Reject before any UART operation. Signature callback authenticates header. */
int radar_package_parse(const uint8_t[RADAR_PACKAGE_HEADER],const char *hardware,
 const char *project,uint32_t minimum,radar_signature_fn,struct radar_package *);
int radar_package_block(const struct radar_package *,uint32_t index,const uint8_t *,size_t,
 const uint8_t *proof,radar_hash_fn);
size_t radar_package_wire_size(const struct radar_package *);
