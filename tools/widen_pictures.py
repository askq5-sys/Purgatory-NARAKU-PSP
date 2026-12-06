#!/usr/bin/env python3
"""Widen the opening warning and author cards to the PSP's 16:9 screen.

The cards shown when a new game starts (the content warning, pictures 84,
85, 88 and 89 by language, and "Author : Nama", 86 and 87) fill the PC
game's 816x624 screen; on the PSP (408x312, cropped to 480x272) they left
black bars at the sides. This fills a 36-pixel strip on each side so the
pictures are 480x312, by image quilting: overlapping 24-pixel patches of
the same picture (away from the text) are laid out from the edge outwards,
each chosen to match what is already there and joined along the cheapest
seam; the step in light and colour left at the old edge is then evened
out row by row, fading away from the edge.
Pictures with the same background (the Chinese warnings and the Japanese
author card) take the sides of their English card, so every language looks
the same. The EBOOT draws a 480x312 picture 36 pixels further left
(runtime/world_frame.inc), so its middle stays where it was.

The result is the same every run (a fixed random seed); widened pictures
are left as they are.
Usage: python3 tools/widen_pictures.py GAME/assets
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np

SIDE = 36
SRC_W, SRC_H, WIDE_W = 408, 312, 480
PATCH, OVERLAP = 24, 8
# picture -> (text box to keep out of the patches, pictures sharing its background)
GROUPS = {
    84: ((30, 105, 380, 185), (88, 89)),
    85: ((30, 105, 385, 190), ()),
    87: ((40, 120, 345, 195), (86,)),
}


def read_p44(path: Path):
    data = path.read_bytes()
    magic, w, h = struct.unpack_from('<4sHH', data)
    a = np.frombuffer(data[8:8 + 512 * 512 * 2], '<u2').reshape(512, 512)[:h, :w]
    rgb = np.stack([(a & 15) * 17, ((a >> 4) & 15) * 17, ((a >> 8) & 15) * 17], -1).astype(np.uint8)
    return magic, rgb


def write_p44(path: Path, magic: bytes, rgb: np.ndarray) -> None:
    q = rgb.astype(np.uint16) >> 4
    v = q[..., 0] | (q[..., 1] << 4) | (q[..., 2] << 8) | (15 << 12)
    buf = np.zeros((512, 512), np.uint16)
    buf[:rgb.shape[0], :rgb.shape[1]] = v
    path.write_bytes(struct.pack('<4sHH', magic, rgb.shape[1], rgb.shape[0]) + buf.astype('<u2').tobytes())


def _cut_path(err: np.ndarray) -> np.ndarray:
    """Cheapest top-to-bottom path through err (one column per row)."""
    h, w = err.shape
    acc = err.copy()
    for y in range(1, h):
        for x in range(w):
            acc[y, x] += acc[y - 1, max(0, x - 1):x + 2].min()
    path = np.zeros(h, int)
    path[-1] = int(np.argmin(acc[-1]))
    for y in range(h - 2, -1, -1):
        x = path[y + 1]
        lo = max(0, x - 1)
        path[y] = lo + int(np.argmin(acc[y, lo:x + 2]))
    return path


def quilt_sides(src: np.ndarray, exclude, seed: int = 7) -> np.ndarray:
    rng = np.random.default_rng(seed)
    a = src.astype(float)
    h, w, _ = a.shape
    W = w + 2 * SIDE
    out = np.zeros((h, W, 3))
    known = np.zeros((h, W), bool)
    out[:, SIDE:SIDE + w] = a
    known[:, SIDE:SIDE + w] = True
    fixed = known.copy()          # the original picture is never changed
    x0, y0, x1, y1 = exclude
    cands = [(y, x) for y in range(0, h - PATCH, 3) for x in range(0, w - PATCH, 3)
             if not (x < x1 and x + PATCH > x0 and y < y1 and y + PATCH > y0)]
    patches = np.stack([a[y:y + PATCH, x:x + PATCH] for y, x in cands])
    step = PATCH - OVERLAP

    def place(ty: int, tx: int) -> None:
        tgt = out[ty:ty + PATCH, tx:tx + PATCH]
        kn = known[ty:ty + PATCH, tx:tx + PATCH]
        if kn.any():
            d = ((patches - tgt[None]) ** 2).sum(-1) * kn[None]
            cost = d.reshape(len(patches), -1).sum(1) / kn.sum()
            p = patches[rng.choice(np.argsort(cost)[:6])]
        else:
            p = patches[rng.integers(len(patches))]
        err = ((p - tgt) ** 2).sum(-1)
        new = np.ones(kn.shape, bool)
        cols = np.where(kn.all(0))[0]
        if len(cols):
            path = _cut_path(np.where(kn, err, 0)[:, cols])
            for y in range(PATCH):
                c = cols[path[y]]
                if cols[0] == 0:
                    new[y, :c + 1] = False
                else:
                    new[y, c:] = False
        rows = np.where(kn.all(1))[0]
        if len(rows):
            path = _cut_path(np.where(kn, err, 0)[rows, :].T)
            for x in range(PATCH):
                r = rows[path[x]]
                if rows[0] == 0:
                    new[:r + 1, x] = False
                else:
                    new[r:, x] = False
        new &= ~fixed[ty:ty + PATCH, tx:tx + PATCH]
        tgt[new] = p[new]
        known[ty:ty + PATCH, tx:tx + PATCH] = True

    for tx in range(SIDE - step, -step, -step):
        for ty in range(0, h, step):
            place(min(ty, h - PATCH), max(tx, 0))
    for tx in range(SIDE + w - OVERLAP, W, step):
        for ty in range(0, h, step):
            place(min(ty, h - PATCH), min(tx, W - PATCH))
    return _smooth_seams(out, a)


def _smooth_seams(o: np.ndarray, src: np.ndarray, sigma: float = 4.0, reach: float = 12.0) -> np.ndarray:
    """Make each new side meet the picture without a step: the difference
    between the picture's edge (three columns averaged) and the side next
    to it, lightly smoothed down the column, is added to the side and fades
    out away from the edge. The picture itself is not changed."""
    h, W, _ = o.shape
    w = src.shape[1]
    ys = np.arange(h)
    k = np.exp(-0.5 * ((ys[:, None] - ys[None, :]) / sigma) ** 2)
    k /= k.sum(1, keepdims=True)
    s = src.astype(float)
    for edge, first, xs in ((s[:, :3].mean(1), o[:, SIDE - 1], range(SIDE - 1, -1, -1)),
                            (s[:, -3:].mean(1), o[:, SIDE + w], range(SIDE + w, W))):
        step = k @ (edge - first)
        for i, x in enumerate(xs):
            o[:, x] += step * np.exp(-i / reach)
    o[:, SIDE:SIDE + w] = s
    return np.clip(np.rint(o), 0, 255).astype(np.uint8)


def widen(assets: Path, report=print) -> int:
    done = 0
    for base, (exclude, same) in GROUPS.items():
        path = assets / f'pic_{base:03d}.p44'
        if not path.exists():
            report(f'  {path.name}: not found, skipped')
            continue
        magic, rgb = read_p44(path)
        if rgb.shape[1] == WIDE_W:
            continue
        if rgb.shape != (SRC_H, SRC_W, 3):
            report(f'  {path.name}: unexpected size {rgb.shape[1]}x{rgb.shape[0]}, skipped')
            continue
        wide = quilt_sides(rgb, exclude)
        sides = wide.copy()
        write_p44(path, magic, wide)
        done += 1
        for other in same:
            opath = assets / f'pic_{other:03d}.p44'
            if not opath.exists():
                continue
            omagic, orgb = read_p44(opath)
            if orgb.shape != (SRC_H, SRC_W, 3):
                continue
            out = sides.copy()
            out[:, SIDE:SIDE + SRC_W] = orgb
            write_p44(opath, omagic, out)
            done += 1
    report(f'widened pictures: {done}')
    return done


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    widen(Path(sys.argv[1]))
