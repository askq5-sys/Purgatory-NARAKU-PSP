#!/usr/bin/env python3
"""Widen the opening warning and author cards to the PSP's 16:9 screen.

The cards shown when a new game starts (the content warning, pictures 84,
85, 88 and 89 by language, and "Author : Nama", 86 and 87) fill the PC
game's 816x624 screen; on the PSP (408x312, cropped to 480x272) they left
black bars at the sides. This fills a 36-pixel strip on each side so the
pictures are 480x312, by image quilting: overlapping 24-pixel patches of
the same picture (away from the text) are laid out row by row from the
edge outwards, each row shifted by a random amount so the joins do not
line up, each patch chosen to match what is already there and joined along
the cheapest seam, which may cross the picture's outermost 6 columns so the
old edge is no straight line; the step in light and colour left there is
then evened out row by row, fading away from the edge.
Pictures with the same background (the Chinese warnings and the Japanese
author card) take the sides of their English card, so every language looks
the same. The EBOOT draws a 480x312 picture 36 pixels further left
(runtime/world_frame.inc), so its middle stays where it was.

Game-over cards were squeezed from the PC's 4:3 picture into 480x272, so
they looked stretched sideways; those listed in FIT are brought back to
their shape (356x272) and widened the same way, 62 pixels each side (the
last texel of the texture, never drawn, marks them as done).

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
EDGE_FREE = 6       # original columns at each edge the joins may cross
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


WIDE_MARK = 0x0A5A          # in the texture's last texel, never drawn


def is_marked(path: Path) -> bool:
    data = path.read_bytes()
    return len(data) >= 8 + 512 * 512 * 2 and struct.unpack_from('<H', data, 8 + (512 * 512 - 1) * 2)[0] == WIDE_MARK


def write_p44(path: Path, magic: bytes, rgb: np.ndarray, mark: bool = False) -> None:
    q = rgb.astype(np.uint16) >> 4
    v = q[..., 0] | (q[..., 1] << 4) | (q[..., 2] << 8) | (15 << 12)
    buf = np.zeros((512, 512), np.uint16)
    buf[:rgb.shape[0], :rgb.shape[1]] = v
    if mark:
        buf[511, 511] = WIDE_MARK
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


def quilt_sides(src: np.ndarray, exclude, seed: int = 7, side: int = SIDE) -> np.ndarray:
    rng = np.random.default_rng(seed)
    a = src.astype(float)
    h, w, _ = a.shape
    W = w + 2 * side
    out = np.zeros((h, W, 3))
    known = np.zeros((h, W), bool)
    out[:, side:side + w] = a
    known[:, side:side + w] = True
    # The original is kept except its outermost EDGE_FREE columns, where
    # the joins may wander so the old edge is no straight line.
    fixed = np.zeros((h, W), bool)
    fixed[:, side + EDGE_FREE:side + w - EDGE_FREE] = True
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

    # Row by row from the top, each row from the picture outwards, every
    # row shifted by a random amount (like bricks) so the joins between
    # patches do not line up into vertical lines.
    for ty in range(0, h, step):
        ty = min(ty, h - PATCH)
        r = int(rng.integers(0, EDGE_FREE + 1))
        tx = side - step + r
        while True:
            place(ty, max(tx, 0))
            if tx <= 0:
                break
            tx -= step
    for ty in range(0, h, step):
        ty = min(ty, h - PATCH)
        r = int(rng.integers(0, EDGE_FREE + 1))
        tx = side + w - OVERLAP - r
        while True:
            place(ty, min(tx, W - PATCH))
            if tx + PATCH >= W:
                break
            tx += step
    return _smooth_seams(out, a, side)


def _smooth_seams(o: np.ndarray, src: np.ndarray, side: int = SIDE, sigma: float = 4.0, reach: float = 12.0) -> np.ndarray:
    """Make each new side meet the kept picture without a step: the
    difference between the kept edge (three columns averaged) and the column
    next to it, lightly smoothed down the column, is added outside and fades
    out away from the edge. The kept part is not changed."""
    h, W, _ = o.shape
    w = src.shape[1]
    ys = np.arange(h)
    k = np.exp(-0.5 * ((ys[:, None] - ys[None, :]) / sigma) ** 2)
    k /= k.sum(1, keepdims=True)
    s = src.astype(float)
    lo, hi = side + EDGE_FREE, side + w - EDGE_FREE      # the kept part
    for edge, first, xs in ((s[:, EDGE_FREE:EDGE_FREE + 3].mean(1), o[:, lo - 1], range(lo - 1, -1, -1)),
                            (s[:, w - EDGE_FREE - 3:w - EDGE_FREE].mean(1), o[:, hi], range(hi, W))):
        step = k @ (edge - first)
        for i, x in enumerate(xs):
            o[:, x] += step * np.exp(-i / reach)
    o[:, lo:hi] = s[:, EDGE_FREE:w - EDGE_FREE]
    return np.clip(np.rint(o), 0, 255).astype(np.uint8)


# Game-over cards stored squeezed into 480x272 from the PC's 4:3 picture
# (stretched sideways by a third): picture -> text box, in the unstretched
# 356x272 picture, to keep out of the patches.
FIT = {
    90: (215, 0, 356, 40),
}
FIT_W = 356
FIT_SIDE = (WIDE_W - FIT_W) // 2


def widen(assets: Path, report=print) -> int:
    done = 0
    for rid, exclude in FIT.items():
        path = assets / f'pic_{rid:03d}.p44'
        if not path.exists() or is_marked(path):
            continue
        magic, rgb = read_p44(path)
        if rgb.shape != (272, WIDE_W, 3):
            report(f'  {path.name}: unexpected size {rgb.shape[1]}x{rgb.shape[0]}, skipped')
            continue
        from PIL import Image
        narrow = np.asarray(Image.fromarray(rgb).resize((FIT_W, 272), Image.LANCZOS))
        narrow = (narrow >> 4) * 17
        write_p44(path, magic, quilt_sides(narrow, exclude, side=FIT_SIDE), mark=True)
        done += 1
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
            out[:, SIDE + EDGE_FREE:SIDE + SRC_W - EDGE_FREE] = orgb[:, EDGE_FREE:SRC_W - EDGE_FREE]
            write_p44(opath, omagic, out)
            done += 1
    report(f'widened pictures: {done}')
    return done


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    widen(Path(sys.argv[1]))
