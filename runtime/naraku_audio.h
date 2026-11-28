/* NAUD audio: lossless compression for music and sound effects.
 *
 * Self-contained: used by the runtime (runtime/compressed_assets.h), by
 * tools/pack_audio.py (through a small C driver) and by the tests, so the
 * encoder and the decoder the PSP runs are the same code.
 *
 * Each block of samples is predicted from the previous ones (fixed
 * polynomial predictors of order 0-3, like FLAC) and the prediction errors
 * are Rice coded. Quiet, slow music compresses 2-17x; nothing is lost.
 *
 * File layout (little endian):
 *   0  "NAUD"
 *   4  u8  version (1)
 *   5  u8  channels (1 or 2; mono is played on both sides)
 *   6  u16 frames per block
 *   8  u32 total frames
 *  12  u16 gain, 4096 = 1.0 (applied while decoding)
 *  14  u8  flags: bit 0 = alias
 *  15  u8  reserved
 *  16  blocks, or for an alias the file name (in the same folder) of the
 *      file holding the samples, NUL-terminated: a quieter copy of a sound
 *      is stored as that file plus a gain.
 *
 * Block: u16 payload bytes, then the payload:
 *   u8 stereo mode (0 = left/right, 1 = mid/side), then per channel
 *   u8 order (0-3, or 255 = verbatim s16 samples), u8 Rice parameter,
 *   order warm-up samples (s32), and the Rice-coded residuals of the other
 *   samples, MSB first, padded to a byte. A residual r is stored as
 *   u = 2r (r >= 0) or -2r-1: u >> k zero bits, a one bit, then the low k
 *   bits of u. The last block holds the frames left (total frames says). */
#ifndef NARAKU_AUDIO_H
#define NARAKU_AUDIO_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define NAUD_HEADER_BYTES 16
#define NAUD_FLAG_ALIAS 1
#define NAUD_GAIN_ONE 4096
#define NAUD_MAX_CHANNELS 2
#define NAUD_ALIAS_NAME_MAX 48
#define NAUD_VERBATIM 255

typedef struct {
    int channels;
    int block_frames;
    uint32_t total_frames;
    int gain;
    int alias;
} NaudHeader;

static inline int naud_clamp16(int32_t v)
{
    return v < -32768 ? -32768 : v > 32767 ? 32767 : (int)v;
}

/* Largest payload a block may have: verbatim samples plus the small
 * per-channel headers. The encoder falls back to verbatim above it. */
static inline size_t naud_max_payload(int channels, int block_frames)
{
    return 1u + (size_t)channels * (2u + (size_t)block_frames * 2u);
}

static inline int naud_parse_header(const uint8_t *h, NaudHeader *out)
{
    if (h[0] != 'N' || h[1] != 'A' || h[2] != 'U' || h[3] != 'D' || h[4] != 1)
        return 0;
    out->channels = h[5];
    out->block_frames = h[6] | (h[7] << 8);
    out->total_frames = (uint32_t)h[8] | ((uint32_t)h[9] << 8) |
                        ((uint32_t)h[10] << 16) | ((uint32_t)h[11] << 24);
    out->gain = h[12] | (h[13] << 8);
    out->alias = (h[14] & NAUD_FLAG_ALIAS) != 0;
    if (out->channels < 1 || out->channels > NAUD_MAX_CHANNELS) return 0;
    if (out->block_frames < 4 ||
        naud_max_payload(out->channels, out->block_frames) > 65535u) return 0;
    return 1;
}

static inline int32_t naud_predict(const int32_t *s, int i, int order)
{
    switch (order) {
    case 1: return s[i - 1];
    case 2: return 2 * s[i - 1] - s[i - 2];
    case 3: return 3 * s[i - 1] - 3 * s[i - 2] + s[i - 3];
    default: return 0;
    }
}

/* Rice residuals of one channel with a fixed predictor. The bit reader keeps
 * up to 32 bits in `acc`, next bit at the top and zeros below the valid
 * ones, and is refilled once per sample; a unary run is counted with
 * count-leading-zeros (one clz instruction on the PSP) instead of bit by
 * bit, and the previous samples stay in registers. */
#define NAUD_REFILL() \
    while (nbits <= 24 && in < end) { acc |= (uint32_t)*in++ << (24 - nbits); nbits += 8; }

#define NAUD_RICE_LOOP(PREDICT, SHIFT) \
    for (; i < frames; ++i) { \
        uint32_t q, u; \
        int32_t v; \
        NAUD_REFILL(); \
        if (acc) { \
            int z = __builtin_clz(acc); \
            q = (uint32_t)z; \
            acc = (acc << z) << 1; \
            nbits -= z + 1; \
        } else { \
            /* a run longer than the bits at hand */ \
            q = 0; \
            for (;;) { \
                if (!nbits) return 0; \
                q += (uint32_t)nbits; \
                nbits = 0; \
                if (q > (1u << 20)) return 0; \
                NAUD_REFILL(); \
                if (acc) { \
                    int z = __builtin_clz(acc); \
                    q += (uint32_t)z; \
                    acc = (acc << z) << 1; \
                    nbits -= z + 1; \
                    break; \
                } \
            } \
        } \
        u = q << k; \
        if (k) { \
            if (nbits < k) { \
                NAUD_REFILL(); \
                if (nbits < k) return 0; \
            } \
            u |= acc >> (32 - k); \
            acc <<= k; \
            nbits -= k; \
        } \
        v = (PREDICT) + (int32_t)((u & 1u) ? ~(u >> 1) : (u >> 1)); \
        SHIFT; \
        s[i] = v; \
    }

/* Decodes one channel; returns bytes used, or 0 if the data is bad. */
static inline size_t naud_decode_channel(const uint8_t *p, size_t len, int frames, int32_t *s)
{
    const uint8_t *in, *end = p + len;
    int order, k, i;
    uint32_t acc = 0;
    int nbits = 0;
    int32_t s1, s2, s3;
    if (len < 2) return 0;
    order = p[0];
    k = p[1];
    if (order == NAUD_VERBATIM) {
        if (len < 2u + (size_t)frames * 2u) return 0;
        for (i = 0; i < frames; ++i)
            s[i] = (int16_t)(p[2 + 2 * i] | (p[3 + 2 * i] << 8));
        return 2u + (size_t)frames * 2u;
    }
    if (order > 3 || k > 24) return 0;
    if (order > frames) order = frames;
    if (len < 2u + (size_t)order * 4u) return 0;
    in = p + 2;
    for (i = 0; i < order; ++i, in += 4)
        s[i] = (int32_t)((uint32_t)in[0] | ((uint32_t)in[1] << 8) |
                         ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24));
    s1 = order > 0 ? s[order - 1] : 0;
    s2 = order > 1 ? s[order - 2] : 0;
    s3 = order > 2 ? s[order - 3] : 0;
    i = order;
    switch (order) {
    case 0: NAUD_RICE_LOOP(0, (void)0) break;
    case 1: NAUD_RICE_LOOP(s1, s1 = v) break;
    case 2: NAUD_RICE_LOOP(2 * s1 - s2, (s2 = s1, s1 = v)) break;
    default: NAUD_RICE_LOOP(3 * s1 - 3 * s2 + s3, (s3 = s2, s2 = s1, s1 = v)) break;
    }
    (void)s3;
    /* Whole bytes still in the reader were not used. */
    return (size_t)(in - p) - (size_t)(nbits >> 3);
}

#undef NAUD_RICE_LOOP
#undef NAUD_REFILL

/* Decodes one block payload into interleaved stereo; returns frames or 0. */
static inline int naud_decode_block(const uint8_t *p, size_t len, const NaudHeader *h,
                                    int frames, int gain, int32_t *scratch, int16_t *out)
{
    const int32_t *a = scratch, *b = scratch + h->block_frames;
    size_t pos = 1;
    int c, i, mode;
    if (!len || frames <= 0 || frames > h->block_frames) return 0;
    mode = p[0];
    for (c = 0; c < h->channels; ++c) {
        size_t used = naud_decode_channel(p + pos, len - pos, frames, scratch + c * h->block_frames);
        if (!used) return 0;
        pos += used;
    }
    if (h->channels == 1) b = a;
    if (h->channels == 2 && mode == 1) {
        for (i = 0; i < frames; ++i) {
            int32_t side = b[i];
            int32_t mid = (int32_t)((uint32_t)a[i] << 1) | (side & 1);
            int32_t l = (mid + side) >> 1, r = (mid - side) >> 1;
            if (gain != NAUD_GAIN_ONE) {
                l = (l * gain + 2048) >> 12;
                r = (r * gain + 2048) >> 12;
            }
            out[2 * i] = (int16_t)naud_clamp16(l);
            out[2 * i + 1] = (int16_t)naud_clamp16(r);
        }
    } else if (gain != NAUD_GAIN_ONE) {
        for (i = 0; i < frames; ++i) {
            out[2 * i] = (int16_t)naud_clamp16((a[i] * gain + 2048) >> 12);
            out[2 * i + 1] = (int16_t)naud_clamp16((b[i] * gain + 2048) >> 12);
        }
    } else {
        for (i = 0; i < frames; ++i) {
            out[2 * i] = (int16_t)naud_clamp16(a[i]);
            out[2 * i + 1] = (int16_t)naud_clamp16(b[i]);
        }
    }
    return frames;
}

/* ---- Encoder (tools and tests; not called by the EBOOT) ---- */

typedef struct {
    uint8_t *p;
    size_t pos;
    uint32_t acc;
    int have;
} NaudBits;

static inline void naud_put_bits(NaudBits *b, uint32_t v, int n)
{
    while (n--) {
        b->acc = (b->acc << 1) | ((v >> n) & 1u);
        if (++b->have == 8) {
            b->p[b->pos++] = (uint8_t)b->acc;
            b->acc = 0;
            b->have = 0;
        }
    }
}

static inline uint64_t naud_rice_cost(const int32_t *s, int frames, int order, int k)
{
    uint64_t bits = 0;
    int i;
    for (i = order; i < frames; ++i) {
        int32_t r = s[i] - naud_predict(s, i, order);
        uint32_t u = r >= 0 ? (uint32_t)r << 1 : ((uint32_t)(-(r + 1)) << 1) | 1u;
        bits += (u >> k) + 1u + (uint32_t)k;
    }
    return bits + (uint64_t)order * 32u;
}

/* Encodes one channel at dst; returns bytes written (never more than the
 * verbatim size). */
static inline size_t naud_encode_channel(const int32_t *s, int frames, int may_verbatim, uint8_t *dst)
{
    int order, k, best_order = 0, best_k = 0, i;
    uint64_t best = ~(uint64_t)0;
    NaudBits b;
    for (order = 0; order <= 3 && order <= frames; ++order) {
        /* The best Rice parameter is near log2 of the mean residual. */
        uint64_t sum = 0;
        int k0 = 0;
        for (i = order; i < frames; ++i) {
            int32_t r = s[i] - naud_predict(s, i, order);
            sum += r >= 0 ? (uint64_t)r << 1 : ((uint64_t)(-(int64_t)r) << 1) - 1u;
        }
        if (frames > order) {
            uint64_t mean = sum / (uint64_t)(frames - order);
            while (k0 < 20 && (mean >> (k0 + 1))) ++k0;
        }
        for (k = k0 > 0 ? k0 - 1 : 0; k <= k0 + 1 && k <= 20; ++k) {
            uint64_t c = naud_rice_cost(s, frames, order, k);
            if (c < best) { best = c; best_order = order; best_k = k; }
        }
    }
    if (may_verbatim && (best + 7) / 8 + 2 >= 2u + (size_t)frames * 2u) {
        dst[0] = NAUD_VERBATIM;
        dst[1] = 0;
        for (i = 0; i < frames; ++i) {
            dst[2 + 2 * i] = (uint8_t)(s[i] & 255);
            dst[3 + 2 * i] = (uint8_t)((s[i] >> 8) & 255);
        }
        return 2u + (size_t)frames * 2u;
    }
    dst[0] = (uint8_t)best_order;
    dst[1] = (uint8_t)best_k;
    b.p = dst;
    b.pos = 2;
    b.acc = 0;
    b.have = 0;
    for (i = 0; i < best_order; ++i) {
        uint32_t v = (uint32_t)s[i];
        b.p[b.pos++] = (uint8_t)v;
        b.p[b.pos++] = (uint8_t)(v >> 8);
        b.p[b.pos++] = (uint8_t)(v >> 16);
        b.p[b.pos++] = (uint8_t)(v >> 24);
    }
    for (i = best_order; i < frames; ++i) {
        int32_t r = s[i] - naud_predict(s, i, best_order);
        uint32_t u = r >= 0 ? (uint32_t)r << 1 : ((uint32_t)(-(r + 1)) << 1) | 1u;
        uint32_t q = u >> best_k;
        while (q >= 32) { naud_put_bits(&b, 0, 32); q -= 32; }
        naud_put_bits(&b, 1, (int)q + 1);
        if (best_k) naud_put_bits(&b, u & ((1u << best_k) - 1u), best_k);
    }
    if (b.have) naud_put_bits(&b, 0, 8 - b.have);
    return b.pos;
}

/* Encodes interleaved s16 frames (`channels` per frame) into a payload;
 * dst must hold naud_max_payload() bytes plus slack for the trial encode.
 * Returns the payload size. */
static inline size_t naud_encode_block(const int16_t *in, int channels, int frames,
                                       int32_t *scratch, uint8_t *dst, uint8_t *trial)
{
    int32_t *a = scratch, *b = scratch + frames, *m = scratch + 2 * frames, *sd = scratch + 3 * frames;
    size_t lr, ms;
    int i;
    for (i = 0; i < frames; ++i) {
        a[i] = in[(size_t)i * channels];
        b[i] = channels == 2 ? in[(size_t)i * 2 + 1] : 0;
    }
    if (channels == 1) {
        dst[0] = 0;
        return 1 + naud_encode_channel(a, frames, 1, dst + 1);
    }
    for (i = 0; i < frames; ++i) {
        m[i] = (a[i] + b[i]) >> 1;
        sd[i] = a[i] - b[i];
    }
    dst[0] = 0;
    lr = 1 + naud_encode_channel(a, frames, 1, dst + 1);
    lr += naud_encode_channel(b, frames, 1, dst + lr);
    trial[0] = 1;
    /* side needs 17 bits, so mid/side is only used when it is Rice coded */
    ms = 1 + naud_encode_channel(m, frames, 1, trial + 1);
    if (trial[1] != NAUD_VERBATIM) {
        size_t side = naud_encode_channel(sd, frames, 0, trial + ms);
        if (trial[ms] != NAUD_VERBATIM && ms + side < lr) {
            memcpy(dst, trial, ms + side);
            return ms + side;
        }
    }
    return lr;
}

#endif
