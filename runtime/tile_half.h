/* Half-size map tile atlases (NARAKU_HALF_TILES builds).
 *
 * Map atlases hold 48-pixel tiles that are always drawn at 24 pixels with
 * nearest filtering, so the GE takes one texel out of every 2x2 block and
 * reads four times the data it shows. tile_half_build keeps exactly the
 * texels the GE would take (the phase is measured on the console at startup)
 * in a 256x256 atlas that is then drawn 1:1: a still picture is unchanged.
 * Tiles a map draws with LINEAR filtering keep the 2x2 average instead.
 *
 * Source slot: TILE_HALF_SRC_SLOT (50) wide, a 1-texel gutter, 48 texels.
 * Half slot:   TILE_HALF_SLOT (25) wide, a 1-texel gutter, 24 texels.
 * Ten slots per row in both. */
#ifndef NARAKU_TILE_HALF_H
#define NARAKU_TILE_HALF_H
#include <stdint.h>
#include <string.h>

#define TILE_HALF_SRC_W 512
#define TILE_HALF_SRC_SLOT 50
#define TILE_HALF_W 256
#define TILE_HALF_H 256
#define TILE_HALF_SLOT 25
#define TILE_HALF_PX 24
#define TILE_HALF_COLS 10
#define TILE_HALF_ROWS 10

/* Texel phase the GE uses for a 2:1 nearest sprite, measured at startup by
 * ge_probe_half_phase; -1 keeps full-size atlases. */
static int __attribute__((unused)) g_tile_half_phase_x = -1, g_tile_half_phase_y = -1;

/* phase_x/phase_y: 0 or 1, which texel of each 2x2 block the GE samples. */
/* Average of four RGBA texels, each channel rounded: what a 2:1 LINEAR draw
 * shows for one 2x2 block (to within one step of the GE's own rounding). */
static inline uint32_t tile_half_average(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    uint32_t out = 0;
    int shift;
    for (shift = 0; shift < 32; shift += 8) {
        uint32_t sum = ((a >> shift) & 0xFF) + ((b >> shift) & 0xFF) +
                       ((c >> shift) & 0xFF) + ((d >> shift) & 0xFF);
        out |= ((sum + 2) >> 2) << shift;
    }
    return out;
}

/* linear: NULL, or one flag per slot (100) for tiles the map draws with
 * LINEAR filtering; those slots keep the average of each 2x2 block. */
static void tile_half_build(uint32_t *dst, const uint32_t *src, int phase_x, int phase_y,
                            const uint8_t *linear)
{
    int row, col, y, x;
    memset(dst, 0, (size_t)TILE_HALF_W * TILE_HALF_H * 4u);
    for (row = 0; row < TILE_HALF_ROWS; ++row)
        for (col = 0; col < TILE_HALF_COLS; ++col) {
            const int sx = col * TILE_HALF_SRC_SLOT, sy = row * TILE_HALF_SRC_SLOT;
            const int dx = col * TILE_HALF_SLOT, dy = row * TILE_HALF_SLOT;
            /* Gutter row and column keep what the source gutter holds. */
            for (x = 0; x <= TILE_HALF_PX; ++x)
                dst[dy * TILE_HALF_W + dx + x] =
                    src[sy * TILE_HALF_SRC_W + sx + (x ? 1 + 2 * (x - 1) + phase_x : 0)];
            for (y = 1; y <= TILE_HALF_PX; ++y) {
                const uint32_t *s = src + (sy + 1 + 2 * (y - 1) + phase_y) * TILE_HALF_SRC_W + sx;
                uint32_t *d = dst + (dy + y) * TILE_HALF_W + dx;
                d[0] = s[0];
                if (linear && linear[row * TILE_HALF_COLS + col]) {
                    const uint32_t *r0 = src + (sy + 1 + 2 * (y - 1)) * TILE_HALF_SRC_W + sx + 1;
                    const uint32_t *r1 = r0 + TILE_HALF_SRC_W;
                    for (x = 1; x <= TILE_HALF_PX; ++x) {
                        const int i = 2 * (x - 1);
                        d[x] = tile_half_average(r0[i], r0[i + 1], r1[i], r1[i + 1]);
                    }
                    continue;
                }
                for (x = 1; x <= TILE_HALF_PX; ++x)
                    d[x] = s[1 + 2 * (x - 1) + phase_x];
            }
        }
}

/* Source texel coordinate the GE reads for screen pixel offset k when a
 * 48-texel tile is drawn into 24 pixels; used by the host test. */
static inline int tile_half_source_texel(int k, int phase) { return 1 + 2 * k + phase; }
#endif
