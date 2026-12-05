/* 8-bit palette textures (NARAKU_PALETTE_FOG builds).
 *
 * The fog overlay holds only 237 different RGBA colours, so it can be kept as
 * one byte per texel plus a 256-entry CLUT without any loss. The GE then
 * reads a quarter of the data for every fogged frame; it looks colours up
 * before filtering, so LINEAR sampling shows the same picture. */
#ifndef NARAKU_TEXTURE_PALETTE_H
#define NARAKU_TEXTURE_PALETTE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TEXTURE_PALETTE_HASH 1024

/* Index n texels into idx with their colours in clut (256 entries, unused
 * ones zero). Returns the number of colours, or 0 when there are more than
 * 256 and the texture has to stay RGBA. */
static int texture_palette_8888(const uint32_t *in, size_t n, uint32_t *clut, uint8_t *idx)
{
    static uint32_t keys[TEXTURE_PALETTE_HASH];
    static int16_t slot[TEXTURE_PALETTE_HASH];
    size_t i;
    int count = 0;
    memset(clut, 0, 256 * sizeof(uint32_t));
    for (i = 0; i < TEXTURE_PALETTE_HASH; ++i) slot[i] = -1;
    for (i = 0; i < n; ++i) {
        const uint32_t c = in[i];
        unsigned int h = (unsigned int)((c * 2654435761u) >> 22) & (TEXTURE_PALETTE_HASH - 1);
        while (slot[h] >= 0 && keys[h] != c) h = (h + 1) & (TEXTURE_PALETTE_HASH - 1);
        if (slot[h] < 0) {
            if (count == 256) return 0;
            keys[h] = c;
            slot[h] = (int16_t)count;
            clut[count++] = c;
        }
        idx[i] = (uint8_t)slot[h];
    }
    return count;
}
#endif
