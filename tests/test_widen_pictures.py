"""tools/widen_pictures.py: the opening cards become 480x312 with their
original 408 pixels untouched in the middle, cards of the same background
get the same sides, and a second run changes nothing."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
_sys.path.insert(0, str(ROOT / 'tools'))
import widen_pictures as W  # noqa: E402

rng = np.random.default_rng(1)
y, x = np.mgrid[0:312, 0:408]
base = np.stack([128 + 60 * np.sin(x / 13.0 + y / 29.0) + rng.normal(0, 20, x.shape),
                 30 + 20 * np.cos(y / 17.0) + rng.normal(0, 8, x.shape),
                 40 + rng.normal(0, 8, x.shape)], -1)
base = (np.clip(base, 0, 255).astype(np.uint8) >> 4) * 17
twin = base.copy()
twin[130:170, 60:340] = 255          # other "text" in the middle
with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    W.write_p44(d / 'pic_087.p44', b'NP50', base)
    W.write_p44(d / 'pic_086.p44', b'NP50', twin)
    assert W.widen(d, report=lambda *_: None) == 2
    m87, w87 = W.read_p44(d / 'pic_087.p44')
    m86, w86 = W.read_p44(d / 'pic_086.p44')
    assert m87 == m86 == b'NP50'
    assert w87.shape == w86.shape == (312, 480, 3)
    k0, k1 = 36 + W.EDGE_FREE, 444 - W.EDGE_FREE          # kept untouched
    assert (w87[:, k0:k1] == base[:, W.EDGE_FREE:408 - W.EDGE_FREE]).all()
    assert (w86[:, k0:k1] == twin[:, W.EDGE_FREE:408 - W.EDGE_FREE]).all()
    assert (w87[:, :k0] == w86[:, :k0]).all() and (w87[:, k1:] == w86[:, k1:]).all()
    # The new sides continue the picture: no hard step at the old edges.
    for inside, outside in ((k0, k0 - 1), (k1 - 1, k1)):
        step = np.abs(w87[:, inside].astype(int) - w87[:, outside].astype(int)).mean()
        typical = np.abs(np.diff(base.astype(int), axis=1)).mean()
        assert step < typical * 1.5, (step, typical)
    before = (d / 'pic_087.p44').read_bytes()
    assert W.widen(d, report=lambda *_: None) == 0
    assert (d / 'pic_087.p44').read_bytes() == before

    # A game-over card squeezed into 480x272 gets its shape back and sides.
    y2, x2 = np.mgrid[0:272, 0:480]
    over = ((np.stack([100 + 50 * np.sin(x2 / 9.0), 20 + 0 * y2, 30 + 10 * np.cos(y2 / 7.0)], -1)
             .clip(0, 255).astype(np.uint8)) >> 4) * 17
    W.write_p44(d / 'pic_090.p44', b'NGO1', over)
    assert W.widen(d, report=lambda *_: None) == 1
    m90, w90 = W.read_p44(d / 'pic_090.p44')
    assert m90 == b'NGO1' and w90.shape == (272, 480, 3) and W.is_marked(d / 'pic_090.p44')
    from PIL import Image
    narrow = (np.asarray(Image.fromarray(over).resize((W.FIT_W, 272), Image.LANCZOS)) >> 4) * 17
    k = W.FIT_SIDE + W.EDGE_FREE
    assert (w90[:, k:480 - k] == narrow[:, W.EDGE_FREE:W.FIT_W - W.EDGE_FREE]).all()
    before = (d / 'pic_090.p44').read_bytes()
    assert W.widen(d, report=lambda *_: None) == 0
    assert (d / 'pic_090.p44').read_bytes() == before
print('PASS: opening cards widened to 480x312 around the original (all but its outer 6 columns untouched), '
      'shared backgrounds get the same sides, a squeezed game-over card gets its shape back, '
      'a second run changes nothing')
