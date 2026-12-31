// stand-in cipher: a frame is "genuine" when its tag is all 'T'; plaintext is the body
#pragma once
#include <string.h>
#include <stdint.h>
typedef struct { int x; } mbedtls_gcm_context;
enum { MBEDTLS_CIPHER_ID_AES = 2 };
inline void mbedtls_gcm_init(mbedtls_gcm_context *) {}
inline void mbedtls_gcm_free(mbedtls_gcm_context *) {}
inline int mbedtls_gcm_setkey(mbedtls_gcm_context *, int, const uint8_t *, int) { return 0; }
inline int mbedtls_gcm_auth_decrypt(mbedtls_gcm_context *, size_t n, const uint8_t *, size_t, const uint8_t *, size_t, const uint8_t *tag, size_t tl, const uint8_t *in, uint8_t *out) {
  for (size_t i = 0; i < tl; i++) if (tag[i] != 'T') return 1;
  memcpy(out, in, n); return 0;
}
