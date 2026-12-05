#ifndef SHA256_H
#define SHA256_H

#include <stddef.h>
#include "common.h"

/* SHA-256 (FIPS 180-4), standard library only. */
typedef struct {
    uint32_t h[8];
    uint8_t  buf[64];
    uint64_t total_len;   /* bytes hashed so far */
    size_t   buf_len;
} Sha256Ctx;

void sha256_init(Sha256Ctx *c);
void sha256_update(Sha256Ctx *c, const void *data, size_t len);
void sha256_final(Sha256Ctx *c, Hash256 *out);
void sha256(const void *data, size_t len, Hash256 *out);   /* one-shot */

/* out must hold 65 bytes (64 hex chars + NUL) */
void hash_to_hex(const Hash256 *h, char out[65]);
/* Returns 1 if s is exactly 64 hex chars, 0 otherwise. */
int  hash_from_hex(const char *s, Hash256 *out);
int  hash_equal(const Hash256 *a, const Hash256 *b);
int  hash_is_zero(const Hash256 *h);

#endif
