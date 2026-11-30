/*
 * zlib streams (RFC 1950) holding deflate data (RFC 1951).
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_OUTPUT_DEFLATE_H
#define CC_OUTPUT_DEFLATE_H

#include <stddef.h>
#include <stdint.h>

/* Compression levels: 0 stores, 1 is the fastest, 9 the smallest. */
#define CC_DEFLATE_DEFAULT 6

/* zlib stream of the n bytes at `data`, at `level` (0..9, clamped; < 0 is
 * the default). The result is malloc()ed, its length in *len; NULL when out
 * of memory. The output depends only on the input and the level. */
uint8_t *cc_zlib(const uint8_t *data, size_t n, int level, size_t *len);

/*
 * The same with input over CC_DEFLATE_PART bytes cut into parts of that
 * size, compressed on the threads of `pool` (or NULL) and joined. Each part
 * may refer back into the 32 KiB before it, so little is lost. The output
 * depends on the input and the level only, not on the threads; input of one
 * part gives cc_zlib's bytes.
 */
#define CC_DEFLATE_PART ((size_t)1 << 20)
struct cc_pool;
uint8_t *cc_zlib_pool(const uint8_t *data, size_t n, int level, struct cc_pool *pool, size_t *len);

/* CRC-32 (ISO 3309, as PNG uses) of n bytes, continuing from `crc` (0 to
 * start). */
uint32_t cc_crc32(uint32_t crc, const uint8_t *data, size_t n);

/* Adler-32 of n bytes, continuing from `adler` (1 to start). */
uint32_t cc_adler32(uint32_t adler, const uint8_t *data, size_t n);

#endif /* CC_OUTPUT_DEFLATE_H */
