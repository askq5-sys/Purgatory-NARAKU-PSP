#!/usr/bin/env python3
"""Russian lettering in the pictures, tiles and sprites (Russian language only).

The Russian fan translation of the PC game ("Нарака Remake", RPG Maker MZ)
redraws the pictures and the parts of tilesets and sprite sheets that carry
writing. This takes them from that translation and writes Russian copies of
the game's assets next to the originals; the EBOOT loads a copy instead of
the original when the language is Russian (runtime/world_draw.inc,
runtime/map_load.inc). Text in the game stays ours; only art is taken.

  pic_NNN_ru.p44          pictures, converted as the originals were (half
                          size; the opening and game-over cards widened to
                          16:9 with the sides of the original card); two
                          credits the translation kept in English get their
                          headings set in Russian
  mapNNN_atlasK_ru        tile atlases: each 48x48 cell showing a tile that
                          the translation changed gets the Russian tile over
                          what lies under it
  mapNNN_event_atlas*_ru  event atlases: the consoles of the key machine,
                          the switch tiles, and the "Save" / "Event" markers
                          (thickened as tools/bold_marker_sprites.py does,
                          or at half size where the atlas keeps them so)

Both games' images are decrypted with their System.json keys. A tile or
sprite is found in an atlas by its original pixels, so only cells that show
it change. Prints the map numbers that got Russian atlases (the EBOOT lists
them in runtime/map_load.inc).

Usage: python3 tools/russian_art.py RU_GAME PC_GAME GAME/assets
"""
from __future__ import annotations

import json
import re
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import widen_pictures as W            # noqa: E402
import bleed_picture_alpha as B       # noqa: E402
import bold_marker_sprites as M       # noqa: E402

# picture resource -> the translation's picture
_CREDIT = 'エンドクレジット%d【日本語】'
PICTURES = {
    25: _CREDIT % 10, 26: _CREDIT % 11, 32: _CREDIT % 2, 34: _CREDIT % 4,
    36: _CREDIT % 6, 38: _CREDIT % 8,
    84: 'オープニング1', 87: 'オープニング2',
    90: 'ゲームオーバーA1', 91: 'ゲームオーバーA2', 92: 'ゲームオーバーA3',
    94: 'ゲームオーバーA5', 95: 'ゲームオーバーA6', 96: 'ゲームオーバーA7',
    98: 'ニュースペーパー', 105: 'フィニッシュA2', 107: 'フィニッシュB2',
    114: 'メニュー【EX1】', 128: '王国全土マップ2',
}
# Credits the translation left in English: the PC picture with its headings
# set again in Russian (top row, bottom row, baseline in the PC's 816x624),
# in the font of the translation's own credits when NARAKU_RU_FONT names it.
CREDIT_HEADINGS = {
    28: ('エンドクレジット13【翻訳】', 32, [((324, 351, 350), 'Перевод')]),
    29: ('エンドクレジット14【全対応】', 30, [((208, 233, 233), 'Китайская локализация'),
                                     ((316, 341, 341), 'Проверка китайской локализации'),
                                     ((424, 456, 448), 'Английский перевод')]),
}
# The switch plate on Map024 says ON in 11x4 pixels, white on red, drawn
# pixel by pixel; the translation's plate, halved, came out as noise. It is
# set again here in the same pixel letters: В, К, Л.
PLATE_EN = ('RRWWRRWRRWR',
            'RWRRWRWWRWR',
            'RWRRWRWRWWR',
            'RRWWRRWRRWR')
PLATE_RU = ('WWRRWRWRRWW',
            'WWRRWWRRWRW',
            'WRWRWWRRWRW',
            'WWRRWRWRWRW')
# a widened opening card takes its sides from the card with the same background
SIDES_FROM = {84: 85, 87: 87}
TILESETS = ('ロベリア地下', '屋内a1', '屋内a2', '死体集1', '2Dタイルセット')
KEY_MACHINE = 'keyの挿入装置'
MARKERS = ('セーブ案内チップ', 'アイコン▼')
SLOT, CELL = 50, 48


def decrypt(path: Path, key: bytes) -> Image.Image:
    data = path.read_bytes()[16:]
    data = bytes(b ^ key[i] for i, b in enumerate(data[:16])) + data[16:]
    from io import BytesIO
    return Image.open(BytesIO(data)).convert('RGBA')


def game_image(game: Path, kind: str, name: str) -> Image.Image:
    key = bytes.fromhex(json.loads((game / 'data' / 'System.json').read_text(encoding='utf-8'))['encryptionKey'])
    for ext in ('.png_', '.png'):
        p = game / 'img' / kind / (name + ext)
        if p.exists():
            return decrypt(p, key) if ext == '.png_' else Image.open(p).convert('RGBA')
    raise FileNotFoundError(f'{kind}/{name}')


def read_asset(assets: Path, name: str) -> bytes | None:
    if (assets / name).exists():
        return (assets / name).read_bytes()
    if (assets / (name + '.z')).exists():
        return zlib.decompress((assets / (name + '.z')).read_bytes())
    return None


def p44_rgba(data: bytes):
    magic, w, h = struct.unpack_from('<4sHH', data)
    a = np.frombuffer(data[8:8 + 512 * 512 * 2], '<u2').reshape(512, 512)
    rgba = np.dstack([(a & 15) * 17, ((a >> 4) & 15) * 17, ((a >> 8) & 15) * 17, ((a >> 12) & 15) * 17])
    return magic, w, h, rgba.astype(np.uint8)


def p44_bytes(magic: bytes, w: int, h: int, rgba: np.ndarray) -> bytes:
    sheet = np.zeros((512, 512, 4), np.uint16)
    sheet[:h, :w] = rgba[:h, :w] >> 4
    v = (sheet[..., 0] | (sheet[..., 1] << 4) | (sheet[..., 2] << 8) | (sheet[..., 3] << 12)).astype('<u2')
    return struct.pack('<4sHH', magic, w, h) + v.tobytes()


def pictures(ru: Path, assets: Path) -> int:
    done = 0
    for rid, name in PICTURES.items():
        orig = read_asset(assets, f'pic_{rid:03d}.p44')
        if orig is None:
            continue
        magic, w, h, _ = p44_rgba(orig)
        half = game_image(ru, 'pictures', name).resize((W.SRC_W, W.SRC_H), Image.LANCZOS)
        out = assets / f'pic_{rid:03d}_ru.p44'
        if (w, h) == (W.SRC_W, W.SRC_H):
            out.write_bytes(p44_bytes(magic, w, h, np.asarray(half)))
        elif (w, h) == (W.WIDE_W, W.SRC_H):
            sides = p44_rgba(read_asset(assets, f'pic_{SIDES_FROM[rid]:03d}.p44'))[3][:h, :w, :3].copy()
            mid = (np.asarray(half.convert('RGB')) >> 4) * 17
            sides[:, W.SIDE + W.EDGE_FREE:W.SIDE + W.SRC_W - W.EDGE_FREE] = mid[:, W.EDGE_FREE:W.SRC_W - W.EDGE_FREE]
            W.write_p44(out, magic, sides)
        elif (w, h) == (W.WIDE_W, 272) and rid in W.FIT:
            narrow = (np.asarray(half.convert('RGB').resize((W.FIT_W, 272), Image.LANCZOS)) >> 4) * 17
            W.write_p44(out, magic, W.darken(rid, W.quilt_sides(narrow, W.FIT[rid], side=W.FIT_SIDE)), mark=True)
        else:
            print(f'  pic_{rid:03d}: {w}x{h} not handled, skipped')
            continue
        B.process(out)
        done += 1
    return done


def credit_headings(pc: Path, assets: Path) -> int:
    import os
    from PIL import ImageDraw, ImageFont
    font_path = os.environ.get('NARAKU_RU_FONT') or '/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf'
    done = 0
    for rid, (name, size, lines) in CREDIT_HEADINGS.items():
        orig = read_asset(assets, f'pic_{rid:03d}.p44')
        if orig is None:
            continue
        magic, w, h, _ = p44_rgba(orig)
        if (w, h) != (W.SRC_W, W.SRC_H):
            print(f'  pic_{rid:03d}: {w}x{h} not handled, skipped')
            continue
        a = np.array(game_image(pc, 'pictures', name))
        for (top, bottom, _), _ in lines:
            a[top - 2:bottom + 3, :, 3] = 0
        im = Image.fromarray(a)
        draw, font = ImageDraw.Draw(im), ImageFont.truetype(font_path, size)
        for (_, _, base), text in lines:
            draw.text((408, base + 1), text, font=font, fill=(255, 255, 255, 255), anchor='ms')
        out = assets / f'pic_{rid:03d}_ru.p44'
        out.write_bytes(p44_bytes(magic, w, h, np.asarray(im.resize((W.SRC_W, W.SRC_H), Image.LANCZOS))))
        B.process(out)
        done += 1
    return done


def changed_cells(pc: Image.Image, ru: Image.Image):
    """48x48 cells of a sheet the translation redrew: (original, Russian)."""
    a = np.asarray(pc).astype(int)
    b = np.asarray(ru).astype(int)
    pa = a[..., :3] * a[..., 3:] // 255
    pb = b[..., :3] * b[..., 3:] // 255
    diff = (np.abs(pa - pb).max(2) > 40) | (np.abs(a[..., 3] - b[..., 3]) > 40)
    for y in range(0, a.shape[0], CELL):
        for x in range(0, a.shape[1], CELL):
            if diff[y:y + CELL, x:x + CELL].sum() > 8:
                yield a[y:y + CELL, x:x + CELL].astype(np.float32), b[y:y + CELL, x:x + CELL].astype(np.float32)


def shows(cell: np.ndarray, tile: np.ndarray) -> bool:
    """The atlas cell shows this tile on top: all its solid texels match."""
    solid = tile[..., 3] > 200
    if solid.sum() < 40:
        return False
    return (np.abs(cell[..., :3] - tile[..., :3]).max(2) < 14)[solid].mean() > 0.97


def repaint(cell: np.ndarray, old: np.ndarray, new: np.ndarray) -> np.ndarray:
    """What the cell shows with `new` instead of `old` on top."""
    import cv2
    free = old[..., 3] == 0
    if free.any() and (cell[..., 3] < 10)[free].mean() > 0.5:
        # a tile over nothing: clear what the old one covered, lay the new one on
        base = cell.copy()
        base[old[..., 3] > 0] = 0
        an = new[..., 3:] / 255.0
        out = base.copy()
        out[..., :3] = new[..., :3] * an + base[..., :3] * (1 - an)
        out[..., 3] = new[..., 3] + base[..., 3] * (1 - an[..., 0])
        return np.clip(out, 0, 255)
    ao = old[..., 3:] / 255.0
    an = new[..., 3:] / 255.0
    under = cell[..., :3].copy()
    part = (ao[..., 0] > 0) & (ao[..., 0] < 0.99)
    under[part] = ((cell[..., :3] - old[..., :3] * ao) / np.maximum(1 - ao, 1e-3))[part]
    hidden = (ao[..., 0] >= 0.99) & (an[..., 0] < 0.99)
    if hidden.any():   # what the old tile covered and the new one does not
        under = cv2.inpaint(np.clip(under, 0, 255).astype(np.uint8), hidden.astype(np.uint8), 3,
                            cv2.INPAINT_TELEA).astype(np.float32)
    out = cell.copy()
    out[..., :3] = new[..., :3] * an + under * (1 - an)
    out[..., 3] = np.maximum(cell[..., 3], new[..., 3])
    return np.clip(out, 0, 255)


def gutter(tex: np.ndarray, x: int, y: int) -> None:
    tex[y - 1, x:x + CELL] = tex[y, x:x + CELL]
    tex[y + CELL, x:x + CELL] = tex[y + CELL - 1, x:x + CELL]
    tex[y - 1:y + CELL + 1, x - 1] = tex[y - 1:y + CELL + 1, x]
    tex[y - 1:y + CELL + 1, x + CELL] = tex[y - 1:y + CELL + 1, x + CELL - 1]


def find(tex: np.ndarray, sprite: np.ndarray, limit: float = 2.0):
    """Places in an atlas where a sprite's solid texels appear unchanged."""
    import cv2
    solid = (sprite[..., 3] > 220).astype(np.float32)
    if solid.sum() < 20:
        return []
    pre = lambda t: (t[..., :3] * (t[..., 3:] / 255.0)).astype(np.float32)
    score = cv2.matchTemplate(pre(tex), pre(sprite), cv2.TM_SQDIFF,
                              mask=np.dstack([solid] * 3)) / (solid.sum() * 3)
    ys, xs = np.where(score < limit)
    return list(zip(xs.tolist(), ys.tolist()))


def atlases(ru: Path, pc: Path, assets: Path) -> list[int]:
    tiles = []
    for name in TILESETS:
        tiles += list(changed_cells(game_image(pc, 'tilesets', name), game_image(ru, 'tilesets', name)))
    # The key machine: whole frames, 12x8 per sheet.
    machine = []
    a, b = (np.asarray(game_image(g, 'characters', KEY_MACHINE)).astype(np.float32) for g in (pc, ru))
    fw, fh = a.shape[1] // 12, a.shape[0] // 8
    for r in range(8):
        for c in range(12):
            o, n = a[r * fh:(r + 1) * fh, c * fw:(c + 1) * fw], b[r * fh:(r + 1) * fh, c * fw:(c + 1) * fw]
            if o[..., 3].max() and np.abs(o - n).max() > 40:
                ys, xs = np.where(o[..., 3] > 0)
                box = (ys.min(), ys.max() + 1, xs.min(), xs.max() + 1)
                machine.append((o[box[0]:box[1], box[2]:box[3]], n[box[0]:box[1], box[2]:box[3]]))
    near = lambda c: np.asarray(Image.fromarray(c.astype(np.uint8), 'RGBA')
                                .resize((CELL // 2, CELL // 2), Image.NEAREST)).astype(np.float32)
    def boldened(c):
        c = c.astype(np.uint8).copy()
        M.bold(c)
        return c.astype(np.float32)
    # The markers animate through three frames side by side in the atlas:
    # wherever one frame is found, all three are replaced, at full size
    # (thickened) or at half size.
    strips = []          # (old frames, new frames, frame width)
    for name in MARKERS:
        a, b = (np.asarray(game_image(g, 'characters', name)).astype(np.float32) for g in (pc, ru))
        for by in range(0, a.shape[0], CELL * 4):
            for bx in range(0, a.shape[1], CELL * 3):
                for row in range(4):
                    y = by + row * CELL
                    old = [a[y:y + CELL, bx + k * CELL:bx + (k + 1) * CELL] for k in range(3)]
                    new = [b[y:y + CELL, bx + k * CELL:bx + (k + 1) * CELL] for k in range(3)]
                    if not any(o[..., 3].any() for o in old) or max(np.abs(o - n).max() for o, n in zip(old, new)) <= 40:
                        continue
                    strips.append(([boldened(o) for o in old], [boldened(n) for n in new], CELL))
                    strips.append(([near(o) for o in old], [near(n) for n in new], CELL // 2))
    halves = [(near(o), near(n)) for o, n in tiles]
    maps = set()
    for path in sorted(list(assets.glob('map*_atlas[0-9].rgba8888*')) + list(assets.glob('map*_event_atlas*.rgba8888*'))):
        if '_ru' in path.name:
            continue
        name = path.name[:-2] if path.name.endswith('.z') else path.name
        tex = np.frombuffer(read_asset(assets, name), np.uint8).reshape(512, 512, 4).astype(np.float32)
        changed = False
        if '_event_' not in name:
            for s in range(100):
                x, y = (s % 10) * SLOT + 1, (s // 10) * SLOT + 1
                cell = tex[y:y + CELL, x:x + CELL]
                if not cell[..., 3].any():
                    continue
                for old, new in tiles:
                    if shows(cell, old):
                        tex[y:y + CELL, x:x + CELL] = repaint(cell, old, new)
                        gutter(tex, x, y)
                        changed = True
                        break
        else:
            for old, new in tiles + machine:
                for x, y in find(tex, old):
                    h, w = old.shape[:2]
                    region = tex[y:y + h, x:x + w]
                    tex[y:y + h, x:x + w] = np.where(new[..., 3:] > 0, new, np.where(old[..., 3:] > 0, 0, region))
                    changed = True
            for olds, news, fw in strips:
                for k, old in enumerate(olds):
                    ys, xs = np.where(old[..., 3] > 0)
                    if not len(ys):
                        continue
                    for x, y in find(tex, old[ys.min():ys.max() + 1, xs.min():xs.max() + 1], 1.0):
                        x0, y0 = x - xs.min() - k * fw, y - ys.min()
                        if x0 < 0 or y0 < 0 or x0 + 3 * fw > 512 or y0 + fw > 512:
                            continue
                        for j, (o, n) in enumerate(zip(olds, news)):
                            region = tex[y0:y0 + fw, x0 + j * fw:x0 + (j + 1) * fw]
                            tex[y0:y0 + fw, x0 + j * fw:x0 + (j + 1) * fw] = np.where(
                                n[..., 3:] > 0, n, np.where(o[..., 3:] > 0, 0, region))
                        w = 3 * fw
                        if x0 > 0 and y0 > 0 and x0 + w < 512 and y0 + fw < 512:   # the 1 px gutter
                            tex[y0 - 1, x0:x0 + w] = tex[y0, x0:x0 + w]
                            tex[y0 + fw, x0:x0 + w] = tex[y0 + fw - 1, x0:x0 + w]
                            tex[y0 - 1:y0 + fw + 1, x0 - 1] = tex[y0 - 1:y0 + fw + 1, x0]
                            tex[y0 - 1:y0 + fw + 1, x0 + w] = tex[y0 - 1:y0 + fw + 1, x0 + w - 1]
                        changed = True
            for old, new in halves:
                ys, xs = np.where(old[..., 3] > 0)
                if not len(ys):
                    continue
                by, bx = ys.min(), xs.min()
                for x, y in find(tex, old[by:ys.max() + 1, bx:xs.max() + 1], 1.0):
                    x0, y0 = x - bx, y - by
                    if x0 < 0 or y0 < 0:
                        continue
                    h, w = new.shape[:2]
                    region = tex[y0:y0 + h, x0:x0 + w]
                    tex[y0:y0 + h, x0:x0 + w] = np.where(new[..., 3:] > 0, new, np.where(old[..., 3:] > 0, 0, region))
                    if x0 > 0 and y0 > 0 and y0 + h < 512 and x0 + w < 512:   # the 1 px gutter
                        tex[y0 - 1, x0:x0 + w] = tex[y0, x0:x0 + w]
                        tex[y0 + h, x0:x0 + w] = tex[y0 + h - 1, x0:x0 + w]
                        tex[y0 - 1:y0 + h + 1, x0 - 1] = tex[y0 - 1:y0 + h + 1, x0]
                        tex[y0 - 1:y0 + h + 1, x0 + w] = tex[y0 - 1:y0 + h + 1, x0 + w - 1]
                    changed = True
        if '_event_' in name:
            red = (tex[..., 0] > 150) & (tex[..., 1] < 100) & (tex[..., 3] > 0)
            white = (tex[..., 0] > 200) & (tex[..., 1] > 200) & (tex[..., 3] > 0)
            want = np.array([[c == 'W' for c in row] for row in PLATE_EN])
            for y, x in zip(*np.where(white)):
                if y + 4 > 512 or x < 1 or x + 10 > 512:
                    continue
                x0 = x - int(np.argmax(want[0]))
                if x0 < 0 or x0 + 11 > 512:
                    continue
                w, r = white[y:y + 4, x0:x0 + 11], red[y:y + 4, x0:x0 + 11]
                if w.shape == want.shape and (w == want).all() and (r == ~want).all():
                    white_px, red_px = tex[y, x].copy(), tex[y, x0].copy()
                    for ry, row in enumerate(PLATE_RU):
                        for rx, c in enumerate(row):
                            tex[y + ry, x0 + rx] = white_px if c == 'W' else red_px
                    changed = True
        if changed:
            (assets / name.replace('.rgba8888', '_ru.rgba8888')).write_bytes(np.clip(tex, 0, 255).astype(np.uint8).tobytes())
            maps.add(int(re.match(r'map(\d+)', name).group(1)))
    return sorted(maps)


def main() -> int:
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    ru, pc, assets = map(Path, sys.argv[1:])
    print('Russian pictures:', pictures(ru, assets) + credit_headings(pc, assets))
    print('Maps with Russian atlases:', atlases(ru, pc, assets))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
