"""tools/level_audio.py evens out loudness through the NAUD header gain:
quiet music is raised and loud music lowered to one level, sound effects move
half way, nothing clips, aliases keep their own step, and a second run
changes nothing."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import struct
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
_sys.path.insert(0, str(ROOT / 'tools'))
import pack_audio as P  # noqa: E402
import level_audio as L  # noqa: E402


def write(path, frames):
    path.write_bytes(np.asarray(frames, dtype='<i2').tobytes())


def gain(path):
    return struct.unpack('<H', path.read_bytes()[12:14])[0]


with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    t = np.arange(44100 * 6)
    tone = np.sin(t * 2 * np.pi * 440 / 44100) * (0.6 + 0.4 * np.sin(t * 0.0003))
    loud = np.stack([tone, tone * 0.9], axis=1) * 30000
    write(d / 'bgm_exact_1000.pcm', loud)
    write(d / 'bgm_exact_1001.pcm', loud * 0.05)                   # about 26 dB quieter
    write(d / 'bgm_exact_1002.pcm', np.clip((loud.astype(np.int64) * 2048 + 2048) >> 12, -32768, 32767))
    write(d / 'se_exact_1000.pcm', loud[:30000] * 0.02)
    bass = np.sin(t * 2 * np.pi * 70 / 44100) * (0.6 + 0.4 * np.sin(t * 0.0003)) * 3000
    write(d / 'bgm_exact_1004.pcm', np.stack([bass, bass], axis=1))
    P.convert(d, report=lambda *_: None)
    assert (d / 'bgm_exact_1002.nau').read_bytes()[14] & 1, 'half-volume copy is an alias'
    alias_before = (d / 'bgm_exact_1002.nau').read_bytes()

    loud_lufs = L.loudness(P.load(d / 'bgm_exact_1000.pcm'))
    quiet_lufs = L.loudness(P.load(d / 'bgm_exact_1001.pcm'))
    assert abs((loud_lufs - quiet_lufs) - 26.0) < 0.5, (loud_lufs, quiet_lufs)

    lines = []
    L.level(d, report=lines.append)
    g_loud, g_quiet = gain(d / 'bgm_exact_1000.nau'), gain(d / 'bgm_exact_1001.nau')
    assert g_loud < 4096 < g_quiet, (g_loud, g_quiet)
    # Both end at the music target, within the rounding of the gain.
    for name, lufs, g in (('loud', loud_lufs, g_loud), ('quiet', quiet_lufs, g_quiet)):
        assert abs(lufs + 20 * np.log10(g / 4096) - L.LEVELS['bgm'][0]) < 0.1, name
    # No sample goes above the ceiling.
    for name, g in (('bgm_exact_1000', g_loud), ('bgm_exact_1001', g_quiet)):
        peak = np.abs(P.load(d / (name + '.pcm')).astype(np.int64)).max()
        assert peak * g / 4096 <= 32768 * 10 ** (L.CEILING_DB / 20) + 1, name
    # Music that is all bass aims BASS_ONLY_DB higher; the tone does not.
    bass_lufs = L.loudness(P.load(d / 'bgm_exact_1004.pcm'))
    assert L.bass_only(P.load(d / 'bgm_exact_1004.pcm')) and not L.bass_only(P.load(d / 'bgm_exact_1000.pcm'))
    bass_db = 20 * np.log10(gain(d / 'bgm_exact_1004.nau') / 4096)
    assert abs(bass_lufs + bass_db - (L.LEVELS['bgm'][0] + L.BASS_ONLY_DB)) < 0.1, (bass_lufs, bass_db)
    # Sound effects move half way to their target.
    se_lufs = L.loudness(P.load(d / 'se_exact_1000.pcm'))
    se_db = 20 * np.log10(gain(d / 'se_exact_1000.nau') / 4096)
    want = min((L.LEVELS['se'][0] - se_lufs) * 0.5, L.LEVELS['se'][2])
    assert abs(se_db - want) < 0.05, (se_db, want)
    # The alias keeps its step relative to the levelled file.
    assert (d / 'bgm_exact_1002.nau').read_bytes() == alias_before
    assert L.level(d, report=lambda *_: None) == 0, 'a second run changes nothing'
    assert L.level(d, check=True, report=lambda *_: None) == 0
print('PASS: audio levelling sets the NAUD gain so music meets one loudness (all-bass music a little higher) '
      'and sound effects move half way, without clipping; aliases keep their step and a second run changes nothing')
