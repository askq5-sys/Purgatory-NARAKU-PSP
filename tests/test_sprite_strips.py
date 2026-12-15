"""Wide textured sprites are sent to the GE as 32-texel strips
(runtime/graphics.inc). The strips must cover exactly the sprite's screen
area edge to edge, and every screen x must map to the same texture u as in
the single sprite, so the picture is unchanged; narrow sprites stay one
sprite with the old vertices. On a scaled sprite the strips meet on whole
pixels."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
graphics = (ROOT / 'runtime' / 'graphics.inc').read_text()


def fn(name):
    m = re.search(r'^static [^\n]*\b' + name + r'\(', graphics, re.M)
    return graphics[m.start():graphics.index('\n}\n', m.start()) + 3]


defines = ''.join(l + '\n' for l in graphics.splitlines() if l.startswith('#define SPRITE_SLICE'))
C = r'''
#include <math.h>
#include <stdio.h>
''' + defines + fn('sprite_strip_count') + fn('sprite_strip_edge') + fn('sprite_strip') + r'''
static int fails;
static void check(float sx, float sw, float dx, float dw)
{
    int n = sprite_strip_count(sw, dw), i;
    float prev = dx;
    if (sw <= 64.0f && n != 1) ++fails;
    for (i = 0; i < n; ++i) {
        float u0, u1, x0, x1;
        sprite_strip(i, n, sx, sw, dx, dw, &u0, &u1, &x0, &x1);
        if (x0 != prev) ++fails;                       /* strips meet exactly */
        if (i && dw != sw && dw * 4.0f >= sw && x0 != floorf(x0)) ++fails;  /* on a whole pixel */
        if (n > 1 && u1 - u0 > 32.0f + 2.0f * sw / dw) ++fails;  /* edges on whole pixels */
        /* the strip interpolates the same u as the whole sprite */
        if (x1 > x0) {
            float xm = (x0 + x1) * 0.5f;
            float whole = sx + (xm - dx) * sw / dw;
            float strip = u0 + (xm - x0) * (u1 - u0) / (x1 - x0);
            if (fabsf(whole - strip) > 2e-3f) ++fails;
        }
        prev = x1;
    }
    if (prev != dx + dw) ++fails;                      /* and end at the edge */
    {
        float u0, u1, x0, x1;
        sprite_strip(0, n, sx, sw, dx, dw, &u0, &u1, &x0, &x1);
        if (u0 != sx || x0 != dx) ++fails;
        sprite_strip(n - 1, n, sx, sw, dx, dw, &u0, &u1, &x0, &x1);
        if (u1 != sx + sw) ++fails;
    }
}
int main(void)
{
    check(0, 480, 0, 480); check(0, 512, 0, 480); check(16, 640, -12.5f, 480);
    check(0, 24, 100, 18); check(0, 64, 0, 64); check(0, 65, 3, 130); check(0, -96, 0, 96);
    check(0, 100, 0, 0); check(7.25f, 333, 0.5f, 271.75f);
    printf("%d\n", fails);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    c, exe = Path(d) / 's.c', Path(d) / 's'
    c.write_text(C)
    subprocess.run(['cc', '-O1', '-Wall', str(c), '-o', str(exe), '-lm'], check=True)
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.strip()
assert out == '0', f'{out} strip checks failed'
print('PASS: wide sprites are split into 32-texel strips that meet edge to edge and map '
      'every screen x to the same texture u; narrow sprites stay one sprite')
