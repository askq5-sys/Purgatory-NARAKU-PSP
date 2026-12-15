#!/usr/bin/env python3
"""Write assets/se_piano_note.pcm, the note the piano in Will's house
(Map135) plays when the action button is pressed facing it.

The original game has no sound there and no piano sample, so the note
(E4, about 2 seconds) is made here from decaying partials, slightly
stretched as a piano's are, with a short hammer noise. The result is the
same every run; an existing file is left as it is.
Usage: python3 tools/make_piano_note.py GAME/assets
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

RATE = 44100
NAME = 'se_piano_note.pcm'


def note() -> bytes:
    t = np.arange(int(RATE * 2.2)) / RATE
    f0, stretch = 329.63, 0.0004
    sig = np.zeros_like(t)
    for n in range(1, 12):
        fn = n * f0 * np.sqrt(1 + stretch * n * n)
        amp = (1.0 / n ** 1.3) * (1.0 if n < 6 else 0.6)
        sig += amp * np.exp(-(1.2 + 0.9 * n) * t) * np.sin(2 * np.pi * fn * t + 0.3 * n)
    sig *= np.minimum(1, t / 0.004)
    sig += np.random.default_rng(1).standard_normal(len(t)) * np.exp(-t * 80) * 0.05
    sig *= np.exp(-0.4 * t)
    tail = int(0.15 * RATE)
    sig[-tail:] *= np.linspace(1, 0, tail)
    pcm = (sig / np.abs(sig).max() * 0.45 * 32767).astype('<i2')
    return np.stack([pcm, pcm], 1).tobytes()


def main() -> int:
    assets = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('assets')
    out = assets / NAME
    if out.exists() or out.with_suffix('.nau').exists():
        return 0
    out.write_bytes(note())
    print(f'{NAME} written')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
