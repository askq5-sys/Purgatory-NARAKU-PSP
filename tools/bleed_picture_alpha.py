#!/usr/bin/env python3
"""Give the see-through texels of the pictures the colour of their edge.

Portraits and other pictures with transparency were converted with white
in their fully transparent texels. The EBOOT draws portraits scaled with
linear filtering, which blends an edge texel with its transparent neighbour,
so characters showed a thin white outline on the PSP. Each transparent texel
now takes the average colour of the nearest drawn texels around it (spread
out a few texels), the rest turn black; alpha is left alone, so nothing
changes where the picture is drawn, only what filtering mixes in.
A second run changes nothing.
Usage: python3 tools/bleed_picture_alpha.py GAME/assets
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np

SPREAD = 4
WIDE_MARK = 0x0A5A      # tools/widen_pictures.py's tag in the last texel


def bleed(tex: np.ndarray) -> np.ndarray:
    """tex: 512x512 uint16 RGBA4444 (R in the low nibble). Returns a copy."""
    out = tex.copy()
    alpha = (tex >> 12) & 15
    rgb = np.stack([tex & 15, (tex >> 4) & 15, (tex >> 8) & 15], -1).astype(np.float32)
    known = alpha > 0
    if known.all() or not known.any():
        return out
    fill = np.where(known[..., None], rgb, 0.0)
    have = known.astype(np.float32)
    for _ in range(SPREAD):
        s = np.zeros_like(fill)
        c = np.zeros_like(have)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)):
            s += np.roll(np.roll(fill * have[..., None], dy, 0), dx, 1)
            c += np.roll(np.roll(have, dy, 0), dx, 1)
        new = (~(have > 0)) & (c > 0)
        fill[new] = s[new] / c[new][:, None]
        have = np.where(new, 1.0, have)
    q = np.clip(np.rint(fill), 0, 15).astype(np.uint16)
    v = q[..., 0] | (q[..., 1] << 4) | (q[..., 2] << 8)
    out[~known] = v[~known]                     # alpha stays 0
    return out


def process(path: Path) -> bool:
    data = bytearray(path.read_bytes())
    magic = bytes(data[:4])
    if magic not in (b'NP50', b'NGO1', b'NPR1'):
        return False
    off = 8 + (12 if magic == b'NPR1' else 0)
    if len(data) < off + 512 * 512 * 2:
        return False
    tex = np.frombuffer(bytes(data[off:off + 512 * 512 * 2]), '<u2').reshape(512, 512)
    mark = tex[511, 511] == WIDE_MARK
    new = bleed(tex)
    if mark:
        new[511, 511] = WIDE_MARK
    if np.array_equal(new, tex):
        return False
    data[off:off + 512 * 512 * 2] = new.astype('<u2').tobytes()
    path.write_bytes(bytes(data))
    return True


def main() -> int:
    assets = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('assets')
    files = sorted(assets.glob('pic_*.p44'))
    changed = sum(process(p) for p in files)
    print(f'{changed} of {len(files)} pictures: transparent texels now take their edge colour')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
