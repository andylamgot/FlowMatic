#ifndef FLOWMATIC_SIGNAAI_SHA256_H
#define FLOWMATIC_SIGNAAI_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct fm_sha256_ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t buf[64];
    size_t buflen;
} fm_sha256_ctx;

void fm_sha256_init(fm_sha256_ctx *ctx);
void fm_sha256_update(fm_sha256_ctx *ctx, const void *data, size_t len);
void fm_sha256_final(fm_sha256_ctx *ctx, uint8_t out[32]);
void fm_sha256(const void *data, size_t len, uint8_t out[32]);

#endif
