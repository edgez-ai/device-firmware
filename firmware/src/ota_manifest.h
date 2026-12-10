/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EDGEZ_OTA_MANIFEST_H
#define EDGEZ_OTA_MANIFEST_H
#include <stddef.h>
#include <stdint.h>
#define OTA_HEADER_SIZE 224
#define OTA_SIGNED_SIZE 160
struct ota_manifest { uint32_t size,revision; char project[32],target[32],version[32]; uint8_t digest[32]; };
/* Network-endian envelope, signature covers bytes 0..159. Parsing does not
 * authenticate: backend must verify signature BEFORE opening the inactive slot. */
int ota_manifest_parse(const uint8_t header[OTA_HEADER_SIZE],size_t capacity,uint32_t minimum,
    const char *project,const char *target,struct ota_manifest *out);
#endif
