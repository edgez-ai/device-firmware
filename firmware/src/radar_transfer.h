/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "radar_package.h"
struct radar_transfer_io {
 void *ctx;
 int (*read)(void *,uint8_t *,size_t); /* exact length,0 success */
 int (*length)(void *,size_t); /* reject extra/truncated wire content */
 int (*cancelled)(void *);
 int (*hash_begin)(void *);
 int (*hash_update)(void *,const uint8_t *,size_t);
 int (*hash_end)(void *,uint8_t[32]);
 radar_hash_fn hash;
 radar_signature_fn verify;
 /* NULL for preflight. begin called only after first block authentication. */
 int (*begin)(void *,size_t);
 int (*write)(void *,const uint8_t *,size_t);
 int (*finish)(void *);
};
/* Returns Firmware Update result code;0 means complete verified transfer.
 * expected=NULL preflight, otherwise exact signed header from first pass.
 * Whole image is never retained. Backend must close reader/hash on all exits. */
int radar_transfer(const struct radar_transfer_io *,const uint8_t *expected,const char *hw,
 const char *project,uint32_t minimum,uint8_t header[RADAR_PACKAGE_HEADER],struct radar_package *);
