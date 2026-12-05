#!/usr/bin/env python3
"""Write assets/assets.pak: every asset the EBOOT loads, in one file.

Opening a file in the assets folder of a memory stick takes 10-50 ms (and
about 80 ms for a name that is not there); the EBOOT opens the pack once and
reads each asset from it with a seek (runtime/asset_pack.h). The loose files
stay as they are and are still used for anything the pack does not hold, so
an EBOOT without pack support, or a folder without a pack, works as before.

Run it again after changing any asset: the pack is the copy the game reads.

Layout (little endian): "NPK1", u32 count, u32 names_bytes, count entries
{u32 name offset, u32 data offset, u32 size} sorted by name (bytes), the
NUL-terminated names, then the files, each starting on a 64-byte boundary.

Usage: python3 tools/build_asset_pack.py GAME/assets [--remove-loose]
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runtime_assets import asset_pattern, is_runtime_asset  # noqa: E402

PACK_NAME = 'assets.pak'
ALIGN = 64


def pack_files(assets: Path) -> list[Path]:
    used = asset_pattern()
    return sorted((p for p in assets.iterdir()
                   if p.is_file() and p.name != PACK_NAME and is_runtime_asset(p.name, used, assets)),
                  key=lambda p: p.name.encode())


def build(assets: Path, files: list[Path] | None = None) -> tuple[int, int]:
    files = pack_files(assets) if files is None else sorted(files, key=lambda p: p.name.encode())
    names = bytearray()
    name_offsets = []
    for f in files:
        name_offsets.append(len(names))
        names += f.name.encode() + b'\0'
    data_start = 12 + 12 * len(files) + len(names)
    offset = (data_start + ALIGN - 1) // ALIGN * ALIGN
    table = bytearray()
    layout = []
    for f, name_offset in zip(files, name_offsets):
        size = f.stat().st_size
        table += struct.pack('<III', name_offset, offset, size)
        layout.append((f, offset))
        offset = (offset + size + ALIGN - 1) // ALIGN * ALIGN
    tmp = assets / (PACK_NAME + '.tmp')
    with tmp.open('wb') as out:
        out.write(b'NPK1' + struct.pack('<II', len(files), len(names)) + bytes(table) + bytes(names))
        for f, at in layout:
            out.write(bytes(at - out.tell()))
            with f.open('rb') as src:
                while True:
                    chunk = src.read(1 << 20)
                    if not chunk:
                        break
                    out.write(chunk)
    tmp.replace(assets / PACK_NAME)
    return len(files), (assets / PACK_NAME).stat().st_size


def read_index(pack: Path) -> dict[str, tuple[int, int]]:
    data = pack.read_bytes()
    assert data[:4] == b'NPK1'
    count, names_len = struct.unpack_from('<II', data, 4)
    names = data[12 + 12 * count:12 + 12 * count + names_len]
    out = {}
    for i in range(count):
        n, off, size = struct.unpack_from('<III', data, 12 + 12 * i)
        out[names[n:names.index(b'\0', n)].decode()] = (off, size)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('assets', type=Path)
    ap.add_argument('--remove-loose', action='store_true',
                    help='delete the loose files that went into the pack (release folders)')
    args = ap.parse_args()
    files = pack_files(args.assets)
    count, size = build(args.assets, files)
    print(f'asset pack: {count} files, {size / 1048576:.1f} MB in {args.assets / PACK_NAME}')
    if args.remove_loose:
        for f in files:
            f.unlink()
        print(f'removed {len(files)} loose files')
    return 0


if __name__ == '__main__':
    sys.exit(main())
