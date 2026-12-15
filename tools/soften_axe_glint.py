#!/usr/bin/env python3
"""Soften the glint around the cleaver lying in Map013.

The item's three animation frames outline it in white, light grey and grey
(255, 203, 126). At full PC resolution that is a thin line; drawn at the
PSP's half size with linear filtering it becomes a pale halo that stands
out. The outline keeps its glint but at 55 percent of the brightness.
Outline texels already softened are not touched again.
Usage: python3 tools/soften_axe_glint.py GAME/assets
"""
from __future__ import annotations

import sys
import zlib
from pathlib import Path

import numpy as np

NAME = 'map013_event_atlas.rgba8888'
REGION = (1, 1, 48 * 3, 96)          # x, y, w, h: the three frames
GLINT = (255, 203, 126)
SCALE = 0.55


def soften(rgba: np.ndarray) -> int:
    x, y, w, h = REGION
    reg = rgba[y:y + h, x:x + w]
    opaque = reg[..., 3] > 0
    pad = np.pad(opaque, 1)
    edge = opaque & ~(pad[:-2, 1:-1] & pad[2:, 1:-1] & pad[1:-1, :-2] & pad[1:-1, 2:])
    grey = (reg[..., 0] == reg[..., 1]) & (reg[..., 1] == reg[..., 2])
    glint = np.isin(reg[..., 0], GLINT)
    m = edge & grey & glint
    reg[m, :3] = (reg[m, :3].astype(float) * SCALE).astype(np.uint8)
    return int(m.sum())


def main() -> int:
    assets = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('assets')
    plain, packed = assets / NAME, assets / (NAME + '.z')
    path = packed if packed.exists() else plain
    if not path.exists():
        print(f'{NAME}: not found, skipped')
        return 0
    data = path.read_bytes()
    raw = zlib.decompress(data) if path is packed else data
    rgba = np.frombuffer(raw, np.uint8).reshape(-1, 512, 4).copy()
    n = soften(rgba)
    if n:
        out = rgba.tobytes()
        path.write_bytes(zlib.compress(out, 9) if path is packed else out)
    print(f'{path.name}: {n} outline texels softened')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
