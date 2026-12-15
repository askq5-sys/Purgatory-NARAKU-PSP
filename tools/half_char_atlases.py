#!/usr/bin/env python3
"""Player atlases at the size they are drawn.

The player's frames (48x78 in NAME_atlas.rgba8888, 256x512) are drawn at
24x39. This makes NAME_half.rgba8888 (128x256) with the arithmetic of
char_half_atlas() in runtime/files.inc: each 2x2 block keeps its most opaque
texel's alpha and the alpha-weighted colour (integer division), frame p of
row r at (p * 25, r * 40). The EBOOT loads only the half atlas, so the full
one is removed (an EBOOT finding no half atlas makes it from the full one).

Usage: python3 tools/half_char_atlases.py GAME/assets
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

ATLAS_W, ATLAS_H = 256, 512
SLOT_W, SLOT_H = 50, 80
SRC_W, SRC_H = 48, 78
HALF_W, HALF_H = 128, 256
HALF_SLOT_W, HALF_SLOT_H = 25, 40


def half_atlas(raw: bytes) -> bytes:
    src = np.frombuffer(raw, '<u4').reshape(ATLAS_H, ATLAS_W).astype(np.uint64)
    out = np.zeros((HALF_H, HALF_W), np.uint64)
    for r in range(ATLAS_H // SLOT_H):
        for p in range(3):
            sx, sy = p * SLOT_W + 1, r * SLOT_H + 1
            blk = src[sy:sy + SRC_H, sx:sx + SRC_W].reshape(SRC_H // 2, 2, SRC_W // 2, 2)
            a = blk >> 24
            sum_a = a.sum(axis=(1, 3))
            max_a = a.max(axis=(1, 3))
            chan = [((blk >> s) & 0xFF) * a for s in (0, 8, 16)]
            safe = np.maximum(sum_a, 1)
            cr, cg, cb = (c.sum(axis=(1, 3)) // safe for c in chan)
            px = (max_a << 24) | (cb << 16) | (cg << 8) | cr
            px[sum_a == 0] = 0
            y0, x0 = r * HALF_SLOT_H, p * HALF_SLOT_W
            out[y0:y0 + SRC_H // 2, x0:x0 + SRC_W // 2] = px
    return out.astype('<u4').tobytes()


def main() -> int:
    assets = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('assets')
    done = 0
    for path in sorted(assets.glob('*_atlas.rgba8888')):
        if not (path.name == 'enri_atlas.rgba8888' or path.name.startswith('actor')):
            continue
        raw = path.read_bytes()
        if len(raw) != ATLAS_W * ATLAS_H * 4:
            continue
        (assets / path.name.replace('_atlas.', '_half.')).write_bytes(half_atlas(raw))
        path.unlink()
        done += 1
    print(f'{done} player atlases made half size')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
