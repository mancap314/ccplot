/*
 * Deflate compressor, written from RFC 1951 (deflate) and RFC 1950 (zlib).
 *
 * LZ77 over a 32 KiB window with hash chains of 3-byte prefixes; greedy
 * matching at the low levels, lazy matching (a match is deferred when the
 * next position has a longer one) from level 4. Each block of up to
 * BLOCK_SYMS symbols is written with whichever costs fewest bits: its own
 * Huffman codes (length-limited to 15 bits), the fixed codes, or stored.
 * SPDX-License-Identifier: MIT
 */
#include "output/deflate.h"
#include "runtime/thread.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Checksums                                                                 */
/* ------------------------------------------------------------------------ */

uint32_t cc_crc32(uint32_t crc, const uint8_t *data, size_t n)
{
    /* slicing by 4: t[k][i] is the CRC of byte i followed by k zero bytes */
    uint32_t t[4][256];
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        t[0][i] = c;
    }
    for (uint32_t i = 0; i < 256; i++)
        for (int k = 1; k < 4; k++) t[k][i] = (t[k - 1][i] >> 8) ^ t[0][t[k - 1][i] & 0xFF];
    crc = ~crc;
    for (; n >= 4; n -= 4, data += 4) {
        crc ^= (uint32_t)data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
        crc = t[3][crc & 0xFF] ^ t[2][(crc >> 8) & 0xFF] ^ t[1][(crc >> 16) & 0xFF] ^ t[0][crc >> 24];
    }
    while (n--) crc = t[0][(crc ^ *data++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

uint32_t cc_adler32(uint32_t adler, const uint8_t *data, size_t n)
{
    uint32_t a = adler & 0xFFFF, b = adler >> 16;
    while (n > 0) {
        /* 5552 bytes keep b below 2^32 before the reduction */
        size_t k = n < 5552 ? n : 5552;
        n -= k;
        for (; k >= 8; k -= 8, data += 8) {
            a += data[0], b += a;
            a += data[1], b += a;
            a += data[2], b += a;
            a += data[3], b += a;
            a += data[4], b += a;
            a += data[5], b += a;
            a += data[6], b += a;
            a += data[7], b += a;
        }
        while (k--) {
            a += *data++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    return (b << 16) | a;
}

/* ------------------------------------------------------------------------ */
/* Tables (RFC 1951, 3.2.5)                                                  */
/* ------------------------------------------------------------------------ */

static const uint16_t LEN_BASE[29] = { 3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                       31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t LEN_EXTRA[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                       2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t DIST_BASE[30] = { 1,    2,    3,    4,    5,    7,     9,     13,    17,  25,
                                        33,   49,   65,   97,   129,  193,   257,   385,   513, 769,
                                        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t DIST_EXTRA[30] = { 0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                        6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
/* order of the code length code lengths */
static const uint8_t CL_ORDER[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

/* matcher settings per level: chain length, lazy (0: greedy), nice length,
 * and the longest match whose positions are all hashed (longer ones hash
 * only their end: runs of a repeated byte need no more) */
typedef struct {
    int chain, lazy, nice, insert;
} level_cfg;
static const level_cfg LEVELS[10] = {
    { 0, 0, 0, 0 },        /* 0: stored */
    { 4, 0, 16, 8 },       /* 1 */
    { 8, 0, 32, 16 },      /* 2 */
    { 24, 0, 64, 32 },     /* 3 */
    { 16, 8, 32, 16 },       /* 4 */
    { 32, 16, 64, 32 },      /* 5 */
    { 96, 32, 128, 64 },     /* 6 */
    { 256, 64, 192, 258 },   /* 7 */
    { 1024, 128, 258, 258 }, /* 8 */
    { 4096, 258, 258, 258 }, /* 9 */
};

#define WBITS 15
#define WSIZE (1 << WBITS)
#define WMASK (WSIZE - 1)
#define HBITS 15
#define MAX_MATCH 258
#define MIN_MATCH 3
#define BLOCK_SYMS (1 << 15)

/* ------------------------------------------------------------------------ */
/* Bit writer                                                                */
/* ------------------------------------------------------------------------ */

typedef struct {
    uint8_t *buf;
    size_t len, cap;
    uint64_t bits;
    int nbits;
    int oom;
} bitw;

static int reserve(bitw *w, size_t extra)
{
    if (w->oom) return -1;
    if (w->len + extra <= w->cap) return 0;
    size_t cap = w->cap ? w->cap : 4096;
    while (cap < w->len + extra) cap *= 2;
    uint8_t *nb = realloc(w->buf, cap);
    if (!nb) {
        w->oom = 1;
        return -1;
    }
    w->buf = nb, w->cap = cap;
    return 0;
}

/* Appends the n low bits of v (n <= 32), least significant first; space
 * reserved beforehand. */
static inline void put(bitw *w, uint32_t v, int n)
{
    w->bits |= (uint64_t)v << w->nbits;
    w->nbits += n;
    if (w->nbits >= 32) {
        uint8_t *p = w->buf + w->len;
        p[0] = (uint8_t)w->bits, p[1] = (uint8_t)(w->bits >> 8), p[2] = (uint8_t)(w->bits >> 16);
        p[3] = (uint8_t)(w->bits >> 24);
        w->len += 4;
        w->bits >>= 32;
        w->nbits -= 32;
    }
}

/* Pads to a byte boundary and writes out the pending bits. */
static void align(bitw *w)
{
    while (w->nbits > 0) {
        w->buf[w->len++] = (uint8_t)w->bits;
        w->bits >>= 8;
        w->nbits = w->nbits > 8 ? w->nbits - 8 : 0;
    }
    w->bits = 0;
}

/* ------------------------------------------------------------------------ */
/* Huffman codes                                                             */
/* ------------------------------------------------------------------------ */

typedef struct {
    uint32_t f;
    int s;
} sym_freq;

static int by_freq(const void *a, const void *b)
{
    const sym_freq *x = a, *y = b;
    if (x->f != y->f) return x->f < y->f ? -1 : 1;
    return x->s - y->s;
}

/*
 * Code lengths, at most `limit` bits, of a Huffman code for the n symbols'
 * frequencies; 0 for unused symbols. A lone used symbol gets a partner so
 * that the code is complete.
 */
static void huff_lengths(const uint32_t *freq, int n, int limit, uint8_t *len)
{
    sym_freq sf[288];
    int m = 0;
    memset(len, 0, (size_t)n);
    for (int i = 0; i < n; i++)
        if (freq[i]) sf[m].f = freq[i], sf[m].s = i, m++;
    if (m == 0) return;
    if (m == 1) {
        len[sf[0].s] = 1;
        len[sf[0].s == 0 ? 1 : 0] = 1;
        return;
    }
    qsort(sf, (size_t)m, sizeof *sf, by_freq);
    /* two queues: the sorted leaves and the internal nodes in creation order */
    uint32_t wt[2 * 288];
    int parent[2 * 288];
    for (int i = 0; i < m; i++) wt[i] = sf[i].f;
    int li = 0, ni = m;
    for (int k = m; k < 2 * m - 1; k++) {
        int pick[2];
        for (int t = 0; t < 2; t++) {
            if (li < m && (ni >= k || wt[li] <= wt[ni])) pick[t] = li++;
            else pick[t] = ni++;
        }
        wt[k] = wt[pick[0]] + wt[pick[1]];
        parent[pick[0]] = parent[pick[1]] = k;
    }
    int depth[2 * 288];
    depth[2 * m - 2] = 0;
    for (int k = 2 * m - 3; k >= 0; k--) depth[k] = depth[parent[k]] + 1;
    /* how many codes of each length; longer than the limit are folded back
     * keeping the code complete (each step moves two codes of the longest
     * length up one and lengthens one shorter code by one: the same sum of
     * 2^-length) */
    int count[2 * 288 + 1];
    int maxd = 0;
    memset(count, 0, sizeof count);
    for (int i = 0; i < m; i++) {
        count[depth[i]]++;
        if (depth[i] > maxd) maxd = depth[i];
    }
    for (int i = maxd; i > limit; i--)
        while (count[i] > 0) {
            int j = i - 2;
            while (count[j] == 0) j--;
            count[i] -= 2;
            count[i - 1] += 1;
            count[j + 1] += 2;
            count[j] -= 1;
        }
    /* the rarest symbols take the longest codes */
    int at = 0;
    for (int l = maxd < limit ? maxd : limit; l >= 1; l--)
        for (int c = 0; c < count[l]; c++) len[sf[at++].s] = (uint8_t)l;
}

/* Canonical codes, bit-reversed for writing least significant bit first. */
static void huff_codes(const uint8_t *len, int n, uint16_t *code)
{
    int count[16] = { 0 }, next[16];
    for (int i = 0; i < n; i++) count[len[i]]++;
    count[0] = 0;
    int c = 0;
    for (int l = 1; l < 16; l++) {
        c = (c + count[l - 1]) << 1;
        next[l] = c;
    }
    for (int i = 0; i < n; i++) {
        int l = len[i];
        if (!l) {
            code[i] = 0;
            continue;
        }
        unsigned v = (unsigned)next[l]++, r = 0;
        for (int b = 0; b < l; b++) r = (r << 1) | ((v >> b) & 1u);
        code[i] = (uint16_t)r;
    }
}

/* ------------------------------------------------------------------------ */
/* Blocks                                                                    */
/* ------------------------------------------------------------------------ */

/* An LZ77 symbol: a literal (dist 0) or a match of `len` bytes. */
typedef struct {
    uint16_t len; /* literal byte, or match length 3..258 */
    uint16_t dist;
} lz_sym;

typedef struct {
    const uint8_t *in;
    size_t n;
    bitw w;
    lz_sym *syms;
    int nsyms;
    size_t block_start; /* input offset of the pending block's first byte */
    uint8_t len_code[MAX_MATCH + 1]; /* match length -> code - 257 */
    uint8_t dist_lo[512];            /* dist - 1 < 256: code; else (dist - 1) >> 7 */
    int32_t *head, *prev;
    int store_only; /* level 0 */
    size_t start;   /* the first byte to compress (history before it) */
    size_t total;   /* bytes in `in` (n is where this part ends) */
} deflater;

static inline int dist_code(const deflater *d, int dist)
{
    return dist <= 256 ? d->dist_lo[dist - 1] : d->dist_lo[256 + ((dist - 1) >> 7)];
}

static void init_tables(deflater *d)
{
    for (int c = 0; c < 29; c++) {
        int top = c == 28 ? 258 : LEN_BASE[c] + (1 << LEN_EXTRA[c]) - 1;
        if (c == 27) top = 257; /* 258 has its own code */
        for (int l = LEN_BASE[c]; l <= top && l <= MAX_MATCH; l++) d->len_code[l] = (uint8_t)c;
    }
    for (int c = 0; c < 30; c++) {
        int top = DIST_BASE[c] + (1 << DIST_EXTRA[c]) - 1;
        for (int dd = DIST_BASE[c]; dd <= top; dd++) {
            if (dd <= 256) d->dist_lo[dd - 1] = (uint8_t)c;
            else d->dist_lo[256 + ((dd - 1) >> 7)] = (uint8_t)c;
        }
    }
}

static void fixed_lengths(uint8_t *ll, uint8_t *dl)
{
    for (int i = 0; i < 288; i++) ll[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    for (int i = 0; i < 30; i++) dl[i] = 5;
}

/* Run-length codes (16, 17, 18) of the code lengths: entries are the code
 * in the low 5 bits and its repeat extra value above. */
static int rle_lengths(const uint8_t *lens, int n, uint16_t *out)
{
    int k = 0;
    for (int i = 0; i < n;) {
        int v = lens[i], run = 1;
        while (i + run < n && lens[i + run] == v) run++;
        int left = run;
        if (v == 0) {
            while (left >= 11) {
                int r = left > 138 ? 138 : left;
                out[k++] = (uint16_t)(18 | (r - 11) << 5);
                left -= r;
            }
            if (left >= 3) {
                out[k++] = (uint16_t)(17 | (left - 3) << 5);
                left = 0;
            }
        } else {
            out[k++] = (uint16_t)v;
            left--;
            while (left >= 3) {
                int r = left > 6 ? 6 : left;
                out[k++] = (uint16_t)(16 | (r - 3) << 5);
                left -= r;
            }
        }
        while (left-- > 0) out[k++] = (uint16_t)v;
        i += run;
    }
    return k;
}

static void write_symbols(deflater *d, const uint8_t *ll, const uint16_t *lc, const uint8_t *dl,
                          const uint16_t *dc)
{
    bitw *w = &d->w;
    for (int i = 0; i < d->nsyms; i++) {
        lz_sym s = d->syms[i];
        if (s.dist == 0) {
            put(w, lc[s.len], ll[s.len]);
            continue;
        }
        int c = d->len_code[s.len];
        put(w, lc[257 + c], ll[257 + c]);
        if (LEN_EXTRA[c]) put(w, s.len - LEN_BASE[c], LEN_EXTRA[c]);
        int e = dist_code(d, s.dist);
        put(w, dc[e], dl[e]);
        if (DIST_EXTRA[e]) put(w, s.dist - DIST_BASE[e], DIST_EXTRA[e]);
    }
    put(w, lc[256], ll[256]);
}

/* Writes the pending symbols as one block (the input bytes from
 * block_start to `end`), choosing the cheapest kind. */
static void flush_block(deflater *d, size_t end, int last)
{
    bitw *w = &d->w;
    size_t raw = end - d->block_start;
    if (reserve(w, (size_t)d->nsyms * 6 + raw + raw / 65535 * 5 + 1024) < 0) return;

    uint32_t lf[288] = { 0 }, df[30] = { 0 };
    for (int i = 0; i < d->nsyms; i++) {
        lz_sym s = d->syms[i];
        if (s.dist == 0) lf[s.len]++;
        else {
            lf[257 + d->len_code[s.len]]++;
            df[dist_code(d, s.dist)]++;
        }
    }
    lf[256] = 1;
    uint8_t ll[288], dl[30];
    huff_lengths(lf, 286, 15, ll);
    ll[286] = ll[287] = 0;
    huff_lengths(df, 30, 15, dl);
    if (dl[0] == 0 && dl[1] == 0) { /* no matches: still a valid distance code */
        int any = 0;
        for (int i = 0; i < 30; i++) any |= dl[i];
        if (!any) dl[0] = dl[1] = 1;
    }
    int hlit = 286, hdist = 30;
    while (hlit > 257 && ll[hlit - 1] == 0) hlit--;
    while (hdist > 1 && dl[hdist - 1] == 0) hdist--;
    /* the code lengths of both codes, run-length coded */
    uint8_t all[286 + 30];
    memcpy(all, ll, (size_t)hlit);
    memcpy(all + hlit, dl, (size_t)hdist);
    uint16_t rle[286 + 30];
    int nrle = rle_lengths(all, hlit + hdist, rle);
    uint32_t cf[19] = { 0 };
    for (int i = 0; i < nrle; i++) cf[rle[i] & 31]++;
    uint8_t cl[19];
    huff_lengths(cf, 19, 7, cl);
    int hclen = 19;
    while (hclen > 4 && cl[CL_ORDER[hclen - 1]] == 0) hclen--;

    /* sizes in bits */
    static const uint8_t RLE_EXTRA[19] = { [16] = 2, [17] = 3, [18] = 7 };
    uint8_t fll[288], fdl[30];
    fixed_lengths(fll, fdl);
    uint64_t dyn = 3 + 5 + 5 + 4 + 3 * (uint64_t)hclen, fix = 3, extra = 0;
    for (int i = 0; i < nrle; i++) dyn += cl[rle[i] & 31] + RLE_EXTRA[rle[i] & 31];
    for (int i = 0; i < 286; i++) {
        dyn += (uint64_t)lf[i] * ll[i];
        fix += (uint64_t)lf[i] * fll[i];
        if (i >= 257) extra += (uint64_t)lf[i] * LEN_EXTRA[i - 257];
    }
    for (int i = 0; i < 30; i++) {
        dyn += (uint64_t)df[i] * dl[i];
        fix += (uint64_t)df[i] * fdl[i];
        extra += (uint64_t)df[i] * DIST_EXTRA[i];
    }
    dyn += extra, fix += extra;
    /* stored: the header bits, padding to a byte, then 4 + raw bytes per
     * block of at most 65535 */
    size_t nstored = raw ? (raw + 65534) / 65535 : 1;
    uint64_t stored = 3 + 7 + (uint64_t)(nstored * 4 + raw) * 8 + (nstored - 1) * 3;

    if (d->store_only || (stored <= dyn && stored <= fix)) {
        size_t at = d->block_start;
        for (size_t b = 0; b < nstored; b++) {
            size_t k = raw - (at - d->block_start);
            if (k > 65535) k = 65535;
            put(w, (last && b == nstored - 1) ? 1u : 0u, 3); /* BTYPE 00 */
            align(w);
            uint8_t *p = w->buf + w->len;
            p[0] = (uint8_t)k, p[1] = (uint8_t)(k >> 8), p[2] = (uint8_t)~k, p[3] = (uint8_t)(~k >> 8);
            memcpy(p + 4, d->in + at, k);
            w->len += 4 + k;
            at += k;
        }
    } else if (fix <= dyn) {
        uint16_t flc[288], fdc[30];
        huff_codes(fll, 288, flc);
        huff_codes(fdl, 30, fdc);
        put(w, (last ? 1u : 0u) | 1u << 1, 3);
        write_symbols(d, fll, flc, fdl, fdc);
    } else {
        uint16_t lc[288], dc[30], cc[19];
        huff_codes(ll, 286, lc);
        huff_codes(dl, 30, dc);
        huff_codes(cl, 19, cc);
        put(w, (last ? 1u : 0u) | 2u << 1, 3);
        put(w, (uint32_t)(hlit - 257), 5);
        put(w, (uint32_t)(hdist - 1), 5);
        put(w, (uint32_t)(hclen - 4), 4);
        for (int i = 0; i < hclen; i++) put(w, cl[CL_ORDER[i]], 3);
        for (int i = 0; i < nrle; i++) {
            int c = rle[i] & 31;
            put(w, cc[c], cl[c]);
            if (RLE_EXTRA[c]) put(w, (uint32_t)(rle[i] >> 5), RLE_EXTRA[c]);
        }
        write_symbols(d, ll, lc, dl, dc);
    }
    d->nsyms = 0;
    d->block_start = end;
}

/* ------------------------------------------------------------------------ */
/* LZ77                                                                      */
/* ------------------------------------------------------------------------ */

static inline uint32_t hash3(const uint8_t *p)
{
    uint32_t v = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
    return (v * 2654435761u) >> (32 - HBITS);
}

/* Hashes position i (needs i + 2 < n). */
static inline void insert(deflater *d, size_t i)
{
    uint32_t h = hash3(d->in + i);
    d->prev[i & WMASK] = d->head[h];
    d->head[h] = (int32_t)i;
}

/* The longest match for position i (already hashed) longer than `best`;
 * its length, or `best` when none, and the distance in *dist. */
static int longest(const deflater *d, size_t i, int best, int chain, int nice, int *dist)
{
    const uint8_t *in = d->in, *p = in + i;
    size_t avail = d->n - i;
    int maxlen = avail < MAX_MATCH ? (int)avail : MAX_MATCH;
    if (nice > maxlen) nice = maxlen;
    if (best >= maxlen) return best;
    int32_t c = d->prev[i & WMASK];
    while (c >= 0 && chain-- > 0) {
        size_t cand = (size_t)c;
        if (cand >= i || i - cand > WSIZE) break;
        const uint8_t *q = in + cand;
        if (q[best] == p[best] && q[0] == p[0] && q[1] == p[1]) {
            int l = 2;
            while (l < maxlen && q[l] == p[l]) l++;
            if (l > best) {
                best = l;
                *dist = (int)(i - cand);
                if (l >= nice) break;
            }
        }
        int32_t nc = d->prev[cand & WMASK];
        if (nc >= c) break; /* the slot was reused: older entries are gone */
        c = nc;
    }
    return best;
}

static inline void emit(deflater *d, int len, int dist, size_t end)
{
    lz_sym *s = &d->syms[d->nsyms++];
    s->len = (uint16_t)len;
    s->dist = (uint16_t)dist;
    if (d->nsyms == BLOCK_SYMS) flush_block(d, end, 0);
}

static void compress_greedy(deflater *d, const level_cfg *cfg)
{
    size_t n = d->n, i = d->start;
    while (i < n) {
        int len = 0, dist = 0;
        if (i + MIN_MATCH <= n) {
            insert(d, i);
            len = longest(d, i, MIN_MATCH - 1, cfg->chain, cfg->nice, &dist);
        }
        if (len >= MIN_MATCH) {
            emit(d, len, dist, i + (size_t)len);
            size_t end = i + (size_t)len;
            if (len <= cfg->insert) {
                for (size_t k = i + 1; k < end && k + MIN_MATCH <= n; k++) insert(d, k);
            } else if (end >= 1 + MIN_MATCH && end + MIN_MATCH - 1 <= n) {
                insert(d, end - 1); /* keeps the chain near the current position */
            }
            i = end;
        } else {
            emit(d, d->in[i], 0, i + 1);
            i++;
        }
    }
}

static void compress_lazy(deflater *d, const level_cfg *cfg)
{
    size_t n = d->n, i = d->start;
    int plen = 0, pdist = 0, pending = 0; /* a literal or match deferred at i - 1 */
    while (i < n) {
        int len = 0, dist = 0;
        if (i + MIN_MATCH <= n) {
            insert(d, i);
            if (!pending || plen < cfg->lazy) {
                int chain = pending && plen >= 32 ? cfg->chain / 4 : cfg->chain;
                len = longest(d, i, pending && plen >= MIN_MATCH ? plen : MIN_MATCH - 1, chain, cfg->nice, &dist);
                if (pending && len <= plen) len = 0;
            }
        }
        if (pending && plen >= MIN_MATCH && len < MIN_MATCH) {
            /* the deferred match at i - 1 wins */
            size_t start = i - 1, end = start + (size_t)plen;
            emit(d, plen, pdist, end);
            if (plen <= cfg->insert) {
                for (size_t k = i + 1; k < end && k + MIN_MATCH <= n; k++) insert(d, k);
            } else if (end > i + 1 && end + MIN_MATCH - 1 <= n) {
                insert(d, end - 1);
            }
            i = end;
            pending = 0;
            continue;
        }
        if (pending) emit(d, d->in[i - 1], 0, i);
        pending = 1;
        plen = len;
        pdist = dist;
        i++;
    }
    if (pending) {
        if (plen >= MIN_MATCH) emit(d, plen, pdist, i - 1 + (size_t)plen);
        else emit(d, d->in[i - 1], 0, i);
    }
}

/*
 * Deflate blocks for in[start, end) into w, at level 1..9; matches may reach
 * back into the 32 KiB before start. With `last` the final block; otherwise
 * the part ends with an empty stored block, on a byte boundary (as zlib's
 * sync flush), so that the next part's bytes can follow.
 */
static void deflate_part(const uint8_t *in, size_t total, size_t start, size_t end, int level, int last, bitw *w)
{
    deflater d;
    memset(&d, 0, sizeof d);
    d.in = in, d.n = end, d.start = start, d.total = total;
    d.block_start = start;
    d.w = *w;
    init_tables(&d);
    d.syms = malloc(BLOCK_SYMS * sizeof *d.syms);
    d.head = malloc(((size_t)1 << HBITS) * sizeof *d.head);
    d.prev = malloc(WSIZE * sizeof *d.prev);
    if (!d.syms || !d.head || !d.prev) d.w.oom = 1;
    else {
        for (size_t h = 0; h < ((size_t)1 << HBITS); h++) d.head[h] = -1;
        for (size_t h = 0; h < WSIZE; h++) d.prev[h] = -1;
        /* the history: the window before start, hashed */
        for (size_t i = start > WSIZE ? start - WSIZE : 0; i < start; i++)
            if (i + MIN_MATCH <= total) insert(&d, i);
        const level_cfg *cfg = &LEVELS[level];
        if (cfg->lazy) compress_lazy(&d, cfg);
        else compress_greedy(&d, cfg);
        flush_block(&d, end, last);
        if (!last && reserve(&d.w, 16) == 0) {
            put(&d.w, 0, 3); /* not final, stored */
            align(&d.w);
            uint8_t *q = d.w.buf + d.w.len;
            q[0] = 0, q[1] = 0, q[2] = 0xFF, q[3] = 0xFF; /* length 0 */
            d.w.len += 4;
        }
        if (last && reserve(&d.w, 16) == 0) align(&d.w); /* every bit in the buffer */
    }
    free(d.syms);
    free(d.head);
    free(d.prev);
    *w = d.w;
}

typedef struct {
    const uint8_t *in;
    size_t n;
    int level, nparts;
    bitw *w; /* per part */
} parts_job;

static void run_part(void *c, int k)
{
    parts_job *j = c;
    size_t s = (size_t)k * CC_DEFLATE_PART, e = s + CC_DEFLATE_PART < j->n ? s + CC_DEFLATE_PART : j->n;
    deflate_part(j->in, j->n, s, e, j->level, k == j->nparts - 1, &j->w[k]);
}

uint8_t *cc_zlib_pool(const uint8_t *data, size_t n, int level, struct cc_pool *pool, size_t *len)
{
    if (level < 0) level = CC_DEFLATE_DEFAULT;
    if (level > 9) level = 9;
    if (!data && n) return NULL;
    bitw w;
    memset(&w, 0, sizeof w);
    if (reserve(&w, 64) < 0) return NULL;
    /* zlib header: deflate, 32 KiB window, check bits; level hint */
    int flevel = level == 0 || level == 1 ? 0 : level < 6 ? 1 : level == 6 ? 2 : 3;
    unsigned cmf = 0x78, flg = (unsigned)flevel << 6;
    flg += (31 - (cmf * 256 + flg) % 31) % 31;
    w.buf[0] = (uint8_t)cmf, w.buf[1] = (uint8_t)flg;
    w.len = 2;
    int nparts = level == 0 || n <= CC_DEFLATE_PART ? 1 : (int)((n + CC_DEFLATE_PART - 1) / CC_DEFLATE_PART);
    if (level == 0) {
        deflater d;
        memset(&d, 0, sizeof d);
        d.in = data, d.n = n, d.total = n;
        d.w = w;
        d.store_only = 1;
        flush_block(&d, n, 1);
        w = d.w;
    } else if (nparts == 1) {
        deflate_part(data, n, 0, n, level, 1, &w);
    } else {
        /* parts compressed side by side, joined in order */
        bitw *pw = calloc((size_t)nparts, sizeof *pw);
        if (!pw) {
            free(w.buf);
            return NULL;
        }
        parts_job j = { data, n, level, nparts, pw };
        cc_pool_run(pool, nparts, run_part, &j);
        size_t total = 0;
        for (int k = 0; k < nparts; k++) {
            w.oom |= pw[k].oom;
            total += pw[k].len;
        }
        if (reserve(&w, total) == 0)
            for (int k = 0; k < nparts; k++) {
                memcpy(w.buf + w.len, pw[k].buf, pw[k].len);
                w.len += pw[k].len;
            }
        for (int k = 0; k < nparts; k++) free(pw[k].buf);
        free(pw);
    }
    if (reserve(&w, 16) < 0) {
        free(w.buf);
        return NULL;
    }
    align(&w);
    uint32_t a = cc_adler32(1, data, n);
    uint8_t *p = w.buf + w.len;
    p[0] = (uint8_t)(a >> 24), p[1] = (uint8_t)(a >> 16), p[2] = (uint8_t)(a >> 8), p[3] = (uint8_t)a;
    w.len += 4;
    if (w.oom) {
        free(w.buf);
        return NULL;
    }
    *len = w.len;
    return w.buf;
}

uint8_t *cc_zlib(const uint8_t *data, size_t n, int level, size_t *len) { return cc_zlib_pool(data, n, level, NULL, len); }
