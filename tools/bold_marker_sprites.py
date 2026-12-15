#!/usr/bin/env python3
"""Thicken the "Save" / "Event" markers that float over save points.

The markers are one-colour pixel lettering, kept at the PC's full size in
the event atlas and drawn at half size with linear filtering. Their 2-texel
strokes then land either on one pixel or half on two, so on most positions
the word came out faint. Each stroke is grown by one texel right and down
(3 texels), which keeps a fully lit pixel in every stroke at half size.
A marker is a 48x48 detail sprite (events.bin flag 4) whose drawn texels
all have one colour; its three animation frames are treated alike.
A grown frame is tagged in its last, see-through texel, so a second run
changes nothing.
Usage: python3 tools/bold_marker_sprites.py GAME/assets
"""
from __future__ import annotations

import re
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

EVENTS_HEADER = 14
TRANSFER_BYTES = 20
SPRITE_BYTES = 16


def marker_rects(events: bytes):
    w, h, tc, sc = struct.unpack_from('<HHHH', events, 4)
    o = EVENTS_HEADER + w * h * 5 + tc * TRANSFER_BYTES
    for i in range(sc):
        x, y, sx, sy, sw, sh = struct.unpack_from('<6H', events, o + i * SPRITE_BYTES)
        flags = events[o + i * SPRITE_BYTES + 13]
        if sw == 48 and sh == 48 and flags & 4:
            yield sx >> 12, sx & 0xFFF, sy


TAG = (0x5A, 0xA5, 0x3C)   # in the frame's last, see-through texel: done


def bold(cell: np.ndarray) -> bool:
    op = cell[..., 3] > 0
    n = int(op.sum())
    if n < 20 or n > op.size // 4:
        return False
    cols = cell[op][:, :3]
    colour = cols[0]
    if (np.abs(cols.astype(int) - colour).sum(1) > 0).mean() > 0.02:
        return False
    if tuple(cell[47, 47, :3]) == TAG or op[47, 47]:
        return False
    grow = op.copy()
    grow[:, 1:] |= op[:, :-1]
    grow[1:, :] |= op[:-1, :]
    grow[1:, 1:] |= op[:-1, :-1]
    new = grow & ~op
    cell[new, :3] = colour
    cell[new, 3] = 255
    cell[47, 47] = (*TAG, 0)
    return True


def main() -> int:
    assets = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('assets')
    done = 0
    for ev in sorted(assets.glob('map*_events.bin')):
        m = re.match(r'map(\d+)_events\.bin', ev.name)
        rects = list(marker_rects(ev.read_bytes()))
        if not m or not rects:
            continue
        atlases = {}
        for page, sx, sy in rects:
            stem = 'map%s_event_atlas%s.rgba8888' % (m.group(1), '' if page == 0 else page)
            path = assets / (stem + '.z') if (assets / (stem + '.z')).exists() else assets / stem
            if not path.exists():
                continue
            if path not in atlases:
                data = path.read_bytes()
                raw = zlib.decompress(data) if path.suffix == '.z' else data
                atlases[path] = [np.frombuffer(raw, np.uint8).reshape(-1, 512, 4).copy(), False]
            tex = atlases[path][0]
            for k in range(3):
                x0 = sx + k * 48
                cell = tex[sy:sy + 48, x0:x0 + 48]
                if cell.shape[:2] == (48, 48) and bold(cell):
                    atlases[path][1] = True
                    done += 1
        for path, (tex, changed) in atlases.items():
            if changed:
                out = tex.tobytes()
                path.write_bytes(zlib.compress(out, 9) if path.suffix == '.z' else out)
    print(f'{done} marker frames made bolder')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
