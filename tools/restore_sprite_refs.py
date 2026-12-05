#!/usr/bin/env python3
"""Give installed event scripts their sprite references back.

Since 0.6.4 every VM page points at the sprite record of its own page
(map###_vm.bin flag 1), so a switch-driven cutscene shows one pose at a
time. A few installed maps still carry a VM compiled without those
references (Map055 among them); the EBOOT then draws every sprite record of
the map at once, which left a frozen copy of Enri pulling the lever next to
the player.

The records in map###_events.bin follow the event pages in order, one for
every page with a picture (a character sheet or a tile). Reading which pages
have one from the PC data gives each page its record again; nothing else in
the file changes. A map is only touched when the records match the pages
event by event.

Usage: python3 tools/restore_sprite_refs.py PC_GAME_DIR GAME_DIR/assets [--check]
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

VM_FLAG_SPRITE_REFS = 1


def page_has_picture(page) -> bool:
    image = page.get('image') or {}
    return int(image.get('tileId', 0) or 0) > 0 or bool(str(image.get('characterName', '')))


def sprite_record_events(events_bin: bytes) -> list[int]:
    magic, w, h, transfers, sprites, _ = struct.unpack_from('<4s5H', events_bin)
    if magic != b'NE10':
        raise ValueError('not an NE10 events file')
    base = 14 + w * h * 5 + transfers * 20
    return [struct.unpack_from('<6H2BH', events_bin, base + i * 16)[8] for i in range(sprites)]


def vm_tables(vm: bytes):
    magic, events, pages, _, _, flags = struct.unpack_from('<4sHHIII', vm)
    if magic != b'NV40':
        raise ValueError('not an NV40 file')
    ev = [struct.unpack_from('<HHHHBB', vm, 20 + i * 10) for i in range(events)]
    return ev, 20 + events * 10, pages, flags


def sprite_refs(data_events, vm: bytes, record_events: list[int]):
    """{vm page index: one-based record} for a VM without references, or None
    when the records do not follow the map's pages exactly."""
    by_id = {int(e.get('id', 0)): e for e in data_events if e}
    expected = []                      # (event id, page index) per record
    for event in data_events:
        if not event:
            continue
        for index, page in enumerate(event.get('pages', [])):
            if page_has_picture(page):
                expected.append((int(event['id']), index))
    if [eid for eid, _ in expected] != record_events:
        return None
    record_of = {key: i + 1 for i, key in enumerate(expected)}
    events, _, _, _ = vm_tables(vm)
    refs = {}
    for event_id, _, _, first, count, _ in events:
        pages = by_id.get(event_id, {}).get('pages', [])
        if count > len(pages):
            return None
        for j in range(count):
            refs[first + j] = record_of.get((event_id, j), 0)
    return refs


def patched_vm(vm: bytes, refs) -> bytes:
    events, page_base, pages, flags = vm_tables(vm)
    out = bytearray(vm)
    for index, ref in refs.items():
        struct.pack_into('<H', out, page_base + index * 20 + 10, ref)
    struct.pack_into('<I', out, 16, flags | VM_FLAG_SPRITE_REFS)
    return bytes(out)


def restore(game: Path, assets: Path, check: bool = False, report=print) -> int:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import refresh_vm_text  # noqa: E402  (needs the PC data's map adaptations)
    fixed = 0
    for vm_path in sorted(assets.glob('map*_vm.bin')):
        vm = vm_path.read_bytes()
        if vm_tables(vm)[3] & VM_FLAG_SPRITE_REFS:
            continue
        map_id = int(vm_path.name[3:6])
        events_path = assets / f'map{map_id:03d}_events.bin'
        source = game / 'data' / f'Map{map_id:03d}.json'
        if not events_path.exists() or not source.exists():
            continue
        records = sprite_record_events(events_path.read_bytes())
        if not records:
            continue
        data = refresh_vm_text.adapted_map(game, map_id)
        refs = sprite_refs(data.get('events', []), vm, records)
        if refs is None:
            report(f'  map{map_id:03d}: sprite records do not follow the pages; left as is')
            continue
        fixed += 1
        report(f'  map{map_id:03d}: {sum(1 for r in refs.values() if r)} pages get their sprite')
        if not check:
            vm_path.write_bytes(patched_vm(vm, refs))
    report(f'sprite references: {fixed} maps {"to restore" if check else "restored"}')
    return fixed


def main(argv) -> int:
    check = '--check' in argv
    args = [a for a in argv if a != '--check']
    if len(args) != 2:
        print(__doc__)
        return 2
    game, assets = Path(args[0]), Path(args[1])
    if not (game / 'data').is_dir() and (game / 'www' / 'data').is_dir():
        game = game / 'www'
    restore(game, assets, check)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
