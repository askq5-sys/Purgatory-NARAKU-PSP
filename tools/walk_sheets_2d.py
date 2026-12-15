#!/usr/bin/env python3
"""Walking frames for the nun and the church knights of the 2D maps.

On Map128 (and its repeat, Map138) the Sphene nun and the church knights
walk on and off, but their event sprites hold one frame per direction, so
they slid without stepping. Here each one that walks gets a sheet of all
three patterns for the four directions, at the size they are drawn (half,
2x2 averaged with premultiplied alpha), in free space of the map's event
atlas, and its sprite record points at it: 24x39, flags 0x40|0x80 (direction
rows, event pattern), without 0x04 (half size). Only the pages where they
walk (the first); the other pages are poses, kept as they are.

Usage: python3 tools/walk_sheets_2d.py PC_GAME GAME/assets
"""
from __future__ import annotations

import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import prepare_world_v060 as P  # noqa: E402

# map: (atlas page, x, y of the first sheet), [(sprite record, character, index)]
SHEETS = {
    128: ((1, 100, 2), [(0, '!シスター', 0), (4, '!教会騎士', 0), (7, '!教会騎士', 1)]),
    138: ((0, 150, 2), [(7, '!シスター', 0), (8, '!教会騎士', 0)]),
}
FW, FH = 24, 39


def half(frame: np.ndarray) -> np.ndarray:
    f = frame.astype(np.float32)
    a = f[..., 3:] / 255.0
    pre = np.concatenate([f[..., :3] * a, f[..., 3:]], -1)
    h, w = pre.shape[0] // 2 * 2, pre.shape[1] // 2 * 2
    pre = pre[:h, :w].reshape(h // 2, 2, w // 2, 2, 4).mean((1, 3))
    alpha = pre[..., 3:]
    rgb = np.where(alpha > 0, pre[..., :3] / np.maximum(alpha / 255.0, 1e-6), 0)
    return np.clip(np.concatenate([rgb, alpha], -1) + 0.5, 0, 255).astype(np.uint8)


def character(game: Path, key: bytes, name: str) -> Image.Image:
    data = (game / 'img' / 'characters' / (name + '.png_')).read_bytes()[16:]
    data = bytes(a ^ b for a, b in zip(data[:16], key)) + data[16:]
    from io import BytesIO
    return Image.open(BytesIO(data)).convert('RGBA')


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    game, assets = Path(sys.argv[1]), Path(sys.argv[2])
    key = bytes.fromhex(P.read_json(game / 'data' / 'System.json')['encryptionKey'])
    for map_id, ((page, x0, y0), sprites) in SHEETS.items():
        events_path = assets / f'map{map_id:03d}_events.bin'
        atlas_path = assets / f'map{map_id:03d}_event_atlas{page or ""}.rgba8888.z'
        if not atlas_path.exists():
            atlas_path = atlas_path.with_suffix('')
        if not events_path.exists() or not atlas_path.exists():
            continue
        packed = atlas_path.suffix == '.z'
        raw = atlas_path.read_bytes()
        events = bytearray(events_path.read_bytes())
        w, h, tc, sc = struct.unpack_from('<4H', events, 4)
        base = 14 + w * h * 5 + tc * 20
        tex = np.frombuffer(zlib.decompress(raw) if packed else raw, np.uint8).reshape(512, 512, 4).copy()
        changed = False
        for k, (record, name, index) in enumerate(sprites):
            o = base + record * 16
            if events[o + 13] & 0x80:
                continue                                   # done already
            img = character(game, key, name)
            x, y = x0 + k * (3 * FW + 2), y0
            for row, direction in enumerate((2, 4, 6, 8)):
                for pattern in range(3):
                    frame = np.asarray(P.extract_character_frame(img, name, index, direction, pattern))
                    tex[y + row * FH:y + (row + 1) * FH, x + pattern * FW:x + (pattern + 1) * FW] = half(frame)
            struct.pack_into('<4H', events, o + 4, (page << 12) | x, y, FW, FH)
            events[o + 13] = (events[o + 13] & ~0x04 & 0xFF) | 0xC0
            changed = True
        if changed:
            atlas_path.write_bytes(zlib.compress(tex.tobytes(), 9) if packed else tex.tobytes())
            events_path.write_bytes(bytes(events))
            print(f'map{map_id:03d}: walking sheets for {len(sprites)} sprites')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
