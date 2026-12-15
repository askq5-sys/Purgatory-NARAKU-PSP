#!/usr/bin/env python3
"""Even out the loudness of a game folder's audio (NAUD files).

The original tracks were mastered at very different levels: the quietest
music is about 25 dB below the loudest, and the title theme is so quiet that
on a PSP speaker it seems not to play. Every NAUD file holds a gain that the
EBOOT applies while decoding (runtime/naraku_audio.h), so levelling only
rewrites that gain in the header; the samples stay as they are.

* Loudness is measured like EBU R128 (K-weighted mean square in 400 ms
  windows, gated at -70 LUFS and 10 LU below the average).
* Music (bgm_*) is brought to TARGET_BGM; sound effects (se_*) are moved
  half way towards TARGET_SE, so quiet sounds such as footsteps stay
  quieter than a door or a scream.
* A gain never makes a sample louder than CEILING, so nothing clips, and
  never raises a sound by more than the MAX_BOOST of its kind.
* Aliases (a quieter copy of another file) keep their own gain on top of
  the levelled file, so the original volume steps between them stay.
* Music is aimed about 2.6 dB (35%) above -20 LUFS: on the PSP speaker it
  was too quiet next to the sound effects.
* Music that is all bass (its sound above SPEAKER_HZ more than
  BASS_ONLY_SHARE_DB below the whole) is aimed BASS_ONLY_DB higher: the ear
  is far less sensitive to low notes at a quiet volume than the K-weighting
  assumes, and such a track sounded like a tenth of the others even in
  headphones. (8 dB at first made the speaker crackle; now 3.5.)
* A sound effect that is all bass (the terminals' hum) is aimed
  BASS_ONLY_SE_DB higher and all the way to its target; SE_EXTRA_DB raises
  a few effects by hand.

The gain is computed from the samples alone, so running this again changes
nothing. Usage: python3 tools/level_audio.py GAME/assets [--check]
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack_audio  # noqa: E402

RATE = 44100
GAIN_ONE = 4096
GAIN_MAX = 65535
CEILING_DB = -1.0
# kind: (target LUFS, share of the distance to the target, largest boost dB)
LEVELS = {
    'bgm': (-17.4, 1.0, 20.0),
    'se': (-16.0, 0.5, 12.0),
}


SPEAKER_HZ = 400.0
BASS_ONLY_SHARE_DB = -20.0
BASS_ONLY_DB = 3.5
# A sound effect that is all bass (the terminals' hum) goes all the way to
# the target, this much higher; and a few effects are raised by hand.
BASS_ONLY_SE_DB = 8.0
SE_EXTRA_DB = {
    'se_exact_1076.nau': 6.0,   # the elevator's switch and indicator
    'se_exact_1062.nau': 4.0,   # Map072: the spider's roar (as far as the ceiling allows)
    'se_exact_1015.nau': -3.5,  # Map072: its stomps, which hid the roar
}


def kind_of(name: str):
    prefix = name.split('_', 1)[0]
    return prefix if prefix in LEVELS else None


def loudness(samples: np.ndarray) -> float:
    """Gated K-weighted loudness (LUFS) of int16 stereo frames."""
    x = samples.astype(np.float64) / 32768.0
    n, hop = int(0.4 * RATE), int(0.1 * RATE)
    if len(x) < n:
        x = np.pad(x, ((0, n - len(x)), (0, 0)))
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    # K-weighting as a power response: the +4 dB high shelf and the 38 Hz
    # high pass of ITU-R BS.1770, applied per window in the frequency domain.
    shelf = 1.0 + (10 ** 0.4 - 1.0) / (1.0 + (1681.97 / np.maximum(f, 1.0)) ** 2)
    high = (f / 38.13) ** 4 / (1.0 + (f / 38.13) ** 4)
    weight = (shelf * high)[:, None]
    starts = range(0, len(x) - n + 1, hop)
    power = np.array([(np.abs(np.fft.rfft(x[s:s + n], axis=0)) ** 2 * weight).sum() * 2 / (n * n)
                      for s in starts])
    power = power[power > 10 ** (-70 / 10)]
    if not len(power):
        return -99.0
    gated = power[10 * np.log10(power) > 10 * np.log10(power.mean()) - 10]
    return -0.691 + 10 * np.log10(gated.mean())


def highpass(x: np.ndarray, hz: float) -> np.ndarray:
    """Steep high pass (24 dB per octave below hz), along the first axis."""
    f = np.fft.rfftfreq(len(x), 1.0 / RATE)
    r = (f / hz) ** 4
    resp = r / (1.0 + r)
    if x.ndim > 1:
        resp = resp[:, None]
    return np.fft.irfft(np.fft.rfft(x, axis=0) * resp, len(x), axis=0)


def bass_only(samples: np.ndarray, lufs: float | None = None) -> bool:
    """True when the frames have almost nothing a PSP speaker can play."""
    if lufs is None:
        lufs = loudness(samples)
    high = loudness(highpass(samples.astype(np.float64), SPEAKER_HZ))
    return high - lufs < BASS_ONLY_SHARE_DB


def level_gain(kind: str, lufs: float, peak: int, share=None, extra=0.0) -> int:
    target, kind_share, boost = LEVELS[kind]
    db = min((target - lufs) * (kind_share if share is None else share) + extra, boost)
    if peak:
        db = min(db, CEILING_DB - 20 * np.log10(peak / 32768.0))
    return int(min(GAIN_MAX, max(1, round(GAIN_ONE * 10 ** (db / 20)))))


def samples_at_unity(exe: Path, nau: Path, work: Path) -> np.ndarray:
    """Decoded samples of a sample file with its gain set to 1."""
    data = bytearray(nau.read_bytes())
    data[12:14] = struct.pack('<H', GAIN_ONE)
    tmp, out = work / 'unity.nau', work / 'unity.pcm'
    tmp.write_bytes(bytes(data))
    subprocess.run([str(exe), 'dec', str(tmp), str(out)], check=True)
    return pack_audio.load(out)


def level(assets: Path, check: bool = False, report=print) -> int:
    changed = 0
    with tempfile.TemporaryDirectory() as td:
        work = Path(td)
        exe = pack_audio.build_driver(work)
        for nau in sorted(assets.glob('*.nau')):
            kind = kind_of(nau.name)
            if not kind or not pack_audio.is_sample_file(nau):
                continue
            samples = samples_at_unity(exe, nau, work)
            peak = int(np.abs(samples.astype(np.int32)).max(initial=0))
            lufs = loudness(samples)
            bass = bass_only(samples, lufs)
            if kind == 'bgm':
                gain = level_gain(kind, lufs - BASS_ONLY_DB if bass else lufs, peak)
            elif bass:
                gain = level_gain(kind, lufs - BASS_ONLY_SE_DB, peak, share=1.0)
            else:
                gain = level_gain(kind, lufs, peak, extra=SE_EXTRA_DB.get(nau.name, 0.0))
            with nau.open('rb') as f:
                old = struct.unpack('<H', f.read(16)[12:14])[0]
            if gain == old:
                continue
            changed += 1
            report(f'  {nau.name:28} {lufs:6.1f} LUFS  gain {old / GAIN_ONE:5.2f} -> {gain / GAIN_ONE:5.2f}')
            if not check:
                with nau.open('r+b') as f:
                    f.seek(12)
                    f.write(struct.pack('<H', gain))
    report(f'audio levels: {changed} files {"to change" if check else "changed"}')
    return changed


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('assets', type=Path)
    ap.add_argument('--check', action='store_true', help='only list the gains that would change')
    args = ap.parse_args()
    level(args.assets, args.check)
    return 0


if __name__ == '__main__':
    sys.exit(main())
