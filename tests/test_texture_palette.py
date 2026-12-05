"""8-bit palette textures (runtime/texture_palette.h) and the byte swizzle
(runtime/texture_swizzle.h): every texel's CLUT entry is its original
colour, more than 256 colours keeps RGBA, and 8-bit textures are swizzled in
blocks of 16 texels by 8 rows."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "runtime/texture_palette.h"
#include "runtime/texture_swizzle.h"
int main(void)
{
    enum { W = 512, H = 512 };
    static uint32_t tex[W * H], clut[256];
    static uint8_t idx[W * H], swz[W * H];
    int i, n, x, y;
    for (i = 0; i < W * H; ++i) tex[i] = 0x01000000u * (uint32_t)((i * 7) % 237) + (uint32_t)((i * 13) % 237) * 0x10101u;
    n = texture_palette_8888(tex, W * H, clut, idx);
    assert(n > 0 && n <= 256);
    for (i = 0; i < W * H; ++i) assert(clut[idx[i]] == tex[i]);
    for (i = n; i < 256; ++i) assert(clut[i] == 0);
    for (i = 0; i < W * H; ++i) tex[i] = (uint32_t)i;             /* far more than 256 */
    assert(texture_palette_8888(tex, W * H, clut, idx) == 0);
    for (i = 0; i < 256; ++i) tex[i] = (uint32_t)i * 0x01010101u;   /* exactly 256 */
    assert(texture_palette_8888(tex, 256, clut, idx) == 256);
    for (i = 0; i < W * H; ++i) idx[i] = (uint8_t)(i * 31 + (i >> 9));
    swizzle_bytes(swz, idx, W, H);
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x)
        assert(swz[((y / 8) * (W / 16) + x / 16) * 128 + (y % 8) * 16 + x % 16] == idx[y * W + x]);
    /* swizzle_8888 is the same layout with 4-byte texels. */
    {
        static uint32_t a[64 * 16], b[64 * 16], c[64 * 16];
        for (i = 0; i < 64 * 16; ++i) a[i] = (uint32_t)i * 2654435761u;
        swizzle_8888(b, a, 64, 16);
        swizzle_bytes((uint8_t *)c, (const uint8_t *)a, 64 * 4, 16);
        for (i = 0; i < 64 * 16; ++i) assert(b[i] == c[i]);
    }
    puts("ok");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    c, exe = Path(d) / 't.c', Path(d) / 't'
    c.write_text(C)
    subprocess.run(['cc', '-O1', '-Wall', '-Wextra', '-Wno-unused-function', '-fsanitize=address,undefined', '-I', str(ROOT),
                    str(c), '-o', str(exe)], check=True)
    assert subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.strip() == 'ok'
print('PASS: 8-bit palette textures keep every colour, fall back past 256 colours, and swizzle in 16x8 byte blocks')
