"""Half-size map tile atlases (runtime/tile_half.h, NARAKU_HALF_TILES).
A 48-texel tile drawn into 24 pixels with nearest filtering shows one texel
of every 2x2 block. The half atlas drawn 1:1 must show exactly those texels
for every slot and both possible GE phases, keep the source gutters, and
stay inside its 256x256 texture."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
world = (ROOT / 'runtime' / 'world_draw.inc').read_text()
assert "((word & 0x4000) && !m->tile_half) ? GU_LINEAR : GU_NEAREST" in world
assert 'm->tile_half ? TILE_HALF_SLOT : TILE_SLOT' in world and 'm->tile_half ? TILE_HALF_PX : TILE_SOURCE' in world
assert '(index % TILE_ATLAS_COLS) * slot + 1' in world

C = r'''
#include <stdio.h>
#include <stdlib.h>
#include "runtime/tile_half.h"
int main(void)
{
    uint32_t *src = malloc(512 * 512 * 4), *dst = malloc(256 * 256 * 4);
    int fails = 0, p, q, i, slot, k, j;
    unsigned seed = 1;
    for (i = 0; i < 512 * 512; ++i) { seed = seed * 1103515245u + 12345u; src[i] = seed; }
    uint8_t linear[100] = {0};
    for (i = 0; i < 100; i += 7) linear[i] = 1;
    /* LINEAR slots hold the rounded 2x2 average of each block. */
    tile_half_build(dst, src, 1, 1, linear);
    for (slot = 0; slot < 100; ++slot) {
        int fx = (slot % 10) * 50 + 1, fy = (slot / 10) * 50 + 1;
        int hx = (slot % 10) * 25 + 1, hy = (slot / 10) * 25 + 1;
        for (j = 0; j < 24; ++j) for (k = 0; k < 24; ++k) {
            const uint32_t *a = src + (fy + 2 * j) * 512 + fx + 2 * k, *b = a + 512;
            uint32_t want = 0;
            int sh;
            for (sh = 0; sh < 32; sh += 8)
                want |= ((((a[0] >> sh) & 255) + ((a[1] >> sh) & 255) + ((b[0] >> sh) & 255) +
                          ((b[1] >> sh) & 255) + 2) >> 2) << sh;
            if (linear[slot]) { if (dst[(hy + j) * 256 + hx + k] != want) ++fails; }
            else if (dst[(hy + j) * 256 + hx + k] != src[(fy + 2 * j + 1) * 512 + fx + 2 * k + 1]) ++fails;
        }
    }
    for (p = 0; p < 2; ++p) for (q = 0; q < 2; ++q) {
        tile_half_build(dst, src, p, q, NULL);
        for (slot = 0; slot < 100; ++slot) {
            int fx = (slot % 10) * 50 + 1, fy = (slot / 10) * 50 + 1;   /* full atlas */
            int hx = (slot % 10) * 25 + 1, hy = (slot / 10) * 25 + 1;   /* half atlas */
            for (j = 0; j < 24; ++j) for (k = 0; k < 24; ++k) {
                uint32_t shown = src[(fy - 1 + tile_half_source_texel(j, q)) * 512 +
                                     fx - 1 + tile_half_source_texel(k, p)];
                if (dst[(hy + j) * 256 + hx + k] != shown) ++fails;
            }
            for (j = 0; j < 24; ++j) {                                   /* gutters */
                if (dst[(hy + j) * 256 + hx - 1] != src[(fy + 2 * j + q) * 512 + fx - 1]) ++fails;
            }
            if (dst[(hy - 1) * 256 + hx - 1] != src[(fy - 1) * 512 + fx - 1]) ++fails;
        }
    }
    printf("%d\n", fails);
    free(src); free(dst);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    c, exe = Path(d) / 't.c', Path(d) / 't'
    c.write_text(C)
    subprocess.run(['cc', '-O1', '-Wall', '-Wextra', '-fsanitize=address,undefined',
                    '-I', str(ROOT), str(c), '-o', str(exe)], check=True)
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.strip()
assert out == '0', f'{out} half-atlas texels differ from what the GE shows'
print('PASS: half-size tile atlases hold exactly the texels a 2:1 nearest draw shows, '
      'for every slot and both GE phases, with the source gutters; LINEAR slots hold the 2x2 average')
