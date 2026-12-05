#!/usr/bin/env python3
"""Speaker versions of the music tracks that are all bass (NAME_spk.nau).

A PSP's built-in speaker plays almost nothing below a few hundred hertz.
Some tracks (the title theme, the music of the first rooms) have no sound
above 300 Hz at all, so without headphones they seem not to play. For each
such track this writes NAME_spk.nau: the same track with its low partials
added again at 3 to 8 times their frequency. The ear hears a tone's
overtones as the tone itself (the "missing fundamental"), so the bass line
keeps its notes and becomes audible on the speaker. With headphones the
EBOOT plays the original file (runtime/compressed_assets.h).

* The overtones are made with a phase vocoder: every partial below
  BASS_MAX_HZ moves to exactly n times its frequency, so nothing new is
  added between the harmonics (no distortion products).
* Their level is set so the track sounds on the speaker (above 400 Hz) as
  loud as SPEAKER_TARGET_LUFS, near the other tracks; the file keeps the
  gain of the original, and no sample goes over -1 dBFS.
* A track is treated when its sound above 400 Hz is quieter than
  SPEAKER_QUIET_LUFS after its gain.

Run after tools/level_audio.py: it reads the levelled gains. A file that is
up to date (newer than its original) is skipped.
Usage: python3 tools/speaker_audio.py GAME/assets [--check]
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
from level_audio import CEILING_DB, GAIN_ONE, RATE, loudness, samples_at_unity  # noqa: E402

SUFFIX = '_spk'
BASS_MAX_HZ = 300.0
SPEAKER_HZ = 400.0
OVERTONES = (3, 4, 5, 6, 7, 8)
OVERTONE_WEIGHTS = (1.0, 0.8, 0.6, 0.45, 0.35, 0.25)
SPEAKER_TARGET_LUFS = -27.0
SPEAKER_QUIET_LUFS = -40.0
FFT_SIZE = 8192
HOP = 1024


def highpass(x: np.ndarray, hz: float) -> np.ndarray:
    """Steep high pass (24 dB per octave below hz), along the first axis."""
    f = np.fft.rfftfreq(len(x), 1.0 / RATE)
    r = (f / hz) ** 4
    resp = r / (1.0 + r)
    if x.ndim > 1:
        resp = resp[:, None]
    return np.fft.irfft(np.fft.rfft(x, axis=0) * resp, len(x), axis=0)


def overtones(x: np.ndarray) -> np.ndarray:
    """Partials of the mono signal x below BASS_MAX_HZ, each copied to the
    OVERTONES multiples of its frequency (phase vocoder)."""
    n, hop = FFT_SIZE, HOP
    win = np.hanning(n)
    pad = np.concatenate([np.zeros(n), x.astype(np.float64), np.zeros(n)])
    frames = (len(pad) - n) // hop + 1
    kmax = int(BASS_MAX_HZ * n / RATE) + 1
    omega = 2 * np.pi * np.arange(kmax) / n
    out = np.zeros(len(pad))
    norm = np.zeros(len(pad))
    prev = np.zeros(kmax)
    phase = np.zeros((len(OVERTONES), kmax))
    for t in range(frames):
        s = t * hop
        spec = np.fft.rfft(pad[s:s + n] * win)[:kmax]
        mag, ph = np.abs(spec), np.angle(spec)
        dev = ph - prev - omega * hop
        dev = (dev + np.pi) % (2 * np.pi) - np.pi
        inst = omega + dev / hop          # true frequency of each bin, rad/sample
        prev = ph
        y = np.zeros(n // 2 + 1, complex)
        for i, (mult, weight) in enumerate(zip(OVERTONES, OVERTONE_WEIGHTS)):
            phase[i] += mult * inst * hop
            target = np.rint(inst * n / (2 * np.pi) * mult).astype(int)
            ok = (target > 0) & (target < len(y))
            np.add.at(y, target[ok], weight * mag[ok] * np.exp(1j * phase[i][ok]))
        out[s:s + n] += np.fft.irfft(y, n) * win
        norm[s:s + n] += win ** 2
    out /= np.maximum(norm, 1e-3)
    return out[n:n + len(x)]


def speaker_loudness(samples: np.ndarray, gain: float) -> float:
    return loudness(highpass(samples.astype(np.float64) * gain, SPEAKER_HZ))


def speaker_mix(samples: np.ndarray, gain: float) -> np.ndarray:
    """The track with its overtones at the level that brings it to
    SPEAKER_TARGET_LUFS on the speaker, as int16 frames at unity gain."""
    x = samples.astype(np.float64)
    channels = 1 if np.array_equal(samples[:, 0], samples[:, 1]) else 2
    h = np.stack([highpass(overtones(x[:, c]), SPEAKER_HZ * 0.75) for c in range(channels)], 1)
    if channels == 1:
        h = np.repeat(h, 2, axis=1)
    level = speaker_loudness(h, gain)
    scale = 10 ** ((SPEAKER_TARGET_LUFS - level) / 20) if level > -90 else 0.0
    ceiling = 32768.0 * 10 ** (CEILING_DB / 20) / gain
    peak = np.abs(x + scale * h).max(initial=0)
    if peak > ceiling:
        # Lower the overtones only: the original part keeps its level.
        lo, hi = 0.0, scale
        for _ in range(30):
            mid = (lo + hi) / 2
            if np.abs(x + mid * h).max(initial=0) > ceiling:
                hi = mid
            else:
                lo = mid
        scale = lo
    return np.clip(np.rint(x + scale * h), -32768, 32767).astype('<i2')


def candidates(assets: Path):
    for nau in sorted(assets.glob('bgm_*.nau')):
        if nau.stem.endswith(SUFFIX) or not pack_audio.is_sample_file(nau):
            continue
        yield nau


def gain_of(nau: Path) -> int:
    with nau.open('rb') as f:
        return struct.unpack('<H', f.read(16)[12:14])[0]


def make(assets: Path, check: bool = False, report=print) -> int:
    made = 0
    with tempfile.TemporaryDirectory() as td:
        work = Path(td)
        exe = pack_audio.build_driver(work)
        for nau in candidates(assets):
            out = nau.with_name(nau.stem + SUFFIX + '.nau')
            if out.exists() and out.stat().st_mtime >= nau.stat().st_mtime and gain_of(out) == gain_of(nau):
                continue
            gain = gain_of(nau)
            samples = samples_at_unity(exe, nau, work)
            quiet = speaker_loudness(samples, gain / GAIN_ONE)
            if quiet >= SPEAKER_QUIET_LUFS:
                continue
            made += 1
            report(f'  {nau.name:28} {quiet:6.1f} LUFS on the speaker -> {out.name}')
            if check:
                continue
            mix = speaker_mix(samples, gain / GAIN_ONE)
            pcm = work / 'speaker.pcm'
            pcm.write_bytes(mix.tobytes())
            mono = np.array_equal(mix[:, 0], mix[:, 1])
            tmp = out.with_suffix('.nau.tmp')
            subprocess.run([str(exe), 'enc', str(pcm), str(tmp), '1' if mono else '2'], check=True)
            data = bytearray(tmp.read_bytes())
            data[12:14] = struct.pack('<H', gain)
            tmp.write_bytes(bytes(data))
            tmp.replace(out)
    report(f'speaker music: {made} tracks {"to make" if check else "made"}')
    return made


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('assets', type=Path)
    parser.add_argument('--check', action='store_true', help='only list the tracks')
    args = parser.parse_args()
    make(args.assets, args.check)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
