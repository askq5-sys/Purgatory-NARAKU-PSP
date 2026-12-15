#!/usr/bin/env python3
"""Map092's "Event" marker in Russian, drawn at the PSP's own resolution.

The marker over the shop's story event is pixel lettering at the PC's size,
drawn at half size; "Событие" in it (tools/russian_art.py) is too fine for
that and came out a blur. Its three frames in map092_event_atlas1_ru are
redrawn here at 1:1 screen pixels, which the runtime draws at full size and
NEAREST for this sprite in Russian (world_draw.inc): СОБЫТИЕ in a 5-pixel
capital font where the half-size word stood, with the frame's 1-3 arrows
below, in each frame's own colour. Running it again changes nothing.

Usage: python3 tools/event_marker_ru.py GAME/assets
"""
from __future__ import annotations

import sys
import zlib
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bold_marker_sprites as B  # noqa: E402

FONT = {
    'С': [".###", "#...", "#...", "#...", ".###"],
    'О': [".##.", "#..#", "#..#", "#..#", ".##."],
    'Б': ["####", "#...", "###.", "#..#", "###."],
    'Ы': ["#...#", "#...#", "###.#", "#.#.#", "###.#"],
    'Т': ["###", ".#.", ".#.", ".#.", ".#."],
    'И': ["#..#", "#..#", "#.##", "##.#", "#..#"],
    'Е': ["###", "#..", "##.", "#..", "###"],
}
ARROW = ["#####", ".###.", "..#.."]
WORD = 'СОБЫТИЕ'
TEXT_ROW, ARROW_ROW = 27, 34     # in the 48x48 cell, drawn above the foot


def frame(colour) -> np.ndarray:
    cell = np.zeros((48, 48, 4), np.uint8)
    width = sum(len(FONT[ch][0]) for ch in WORD) + len(WORD) - 1
    x = 24 - width // 2
    for ch in WORD:
        for r, row in enumerate(FONT[ch]):
            for i, v in enumerate(row):
                if v == '#':
                    cell[TEXT_ROW + r, x + i] = (*colour, 255)
        x += len(FONT[ch][0]) + 1
    return cell


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    assets = Path(sys.argv[1])
    path = assets / 'map092_event_atlas1_ru.rgba8888.z'
    if not path.exists():
        path = path.with_suffix('')
    events = assets / 'map092_events.bin'
    if not path.exists() or not events.exists():
        print('map092: no Russian event marker')
        return 0
    rects = [r for r in B.marker_rects(events.read_bytes()) if r[0] == 1]
    raw = path.read_bytes()
    packed = path.suffix == '.z'
    tex = np.frombuffer(zlib.decompress(raw) if packed else raw, np.uint8).reshape(512, 512, 4).copy()
    for _, sx, sy in set(rects):
        for k in range(3):
            cell = tex[sy:sy + 48, sx + 48 * k:sx + 48 * (k + 1)]
            op = cell[..., 3] > 0
            if not op.any():
                continue
            colours, counts = np.unique(cell[op][:, :3], axis=0, return_counts=True)
            colour = tuple(int(c) for c in colours[counts.argmax()])
            new = frame(colour)
            for j in range(k + 1):
                for r, row in enumerate(ARROW):
                    for i, v in enumerate(row):
                        if v == '#':
                            new[ARROW_ROW + 4 * j + r, 22 + i] = (*colour, 255)
            tex[sy:sy + 48, sx + 48 * k:sx + 48 * (k + 1)] = new
    path.write_bytes(zlib.compress(tex.tobytes(), 9) if packed else tex.tobytes())
    print('map092: Russian event marker redrawn at 1:1')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
