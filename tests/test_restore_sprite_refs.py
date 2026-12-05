"""tools/restore_sprite_refs.py gives an installed VM without sprite
references (Map055: every lever-pull pose of Enri was drawn at once) one
record per page with a picture, in page order, and leaves maps whose
records do not follow the pages alone."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
_sys.path.insert(0, str(ROOT / 'tools'))
import restore_sprite_refs as R  # noqa: E402


def page(picture=True, tile=0):
    return {'image': {'characterName': 'x' if picture and not tile else '', 'tileId': tile}}


def vm_file(events):
    """events: [(id, page count)] -> NV40 bytes without references."""
    pages = sum(n for _, n in events)
    raw = bytearray(struct.pack('<4sHHIII', b'NV40', len(events), pages, 0, 0, 0))
    first = 0
    for eid, n in events:
        raw += struct.pack('<HHHHBB', eid, 0, 0, first, n, 0)
        first += n
    for i in range(pages):
        raw += struct.pack('<BBBBHHBBHII', 0, 0, 1, 0, 0, 0, 0, 1, 0, i, 1)
    return bytes(raw)


def events_file(record_events):
    raw = bytearray(struct.pack('<4s5H', b'NE10', 1, 1, 0, len(record_events), 0)) + bytes(5)
    for eid in record_events:
        raw += struct.pack('<6H2BH', 0, 0, 0, 0, 48, 48, 1, 0, eid)
    return bytes(raw)


# Map055 as installed: the lever (event 1) has three VM pages but four
# pictures (a fourth page was added later), the shutter (2) has a picture on
# pages 0-7 and an open doorway on page 8, the lever scene (3) none, and the
# lever-pulling Enri (5) an empty page 0 and five poses.
data = [None,
        {'id': 1, 'pages': [page() for _ in range(4)]},
        {'id': 2, 'pages': [page() for _ in range(8)] + [page(False)]},
        {'id': 3, 'pages': [page(False), page(False)]},
        {'id': 5, 'pages': [page(False)] + [page() for _ in range(5)]}]
vm = vm_file([(1, 3), (2, 9), (3, 2), (5, 6)])
records = R.sprite_record_events(events_file([1] * 4 + [2] * 8 + [5] * 5))
refs = R.sprite_refs(data, vm, records)
want = [1, 2, 3] + list(range(5, 13)) + [0] + [0, 0] + [0] + list(range(13, 18))
assert [refs[i] for i in range(len(want))] == want, refs
out = R.patched_vm(vm, refs)
_, base, pages, flags = R.vm_tables(out)
assert flags & 1
assert [struct.unpack_from('<H', out, base + i * 20 + 10)[0] for i in range(pages)] == want
assert out[:16] == vm[:16] and len(out) == len(vm)
# A tile picture counts as a picture too.
assert R.page_has_picture(page(tile=135))
# Records that do not follow the pages leave the map alone.
assert R.sprite_refs(data, vm, records[:-1]) is None
assert R.sprite_refs(data, vm, [5] + records[1:]) is None
assert R.sprite_refs(data, vm_file([(1, 5)]), records) is None, 'more VM pages than the map has'
print('PASS: sprite references come back one per picture page in page order; '
      'maps whose records do not match are left alone')
