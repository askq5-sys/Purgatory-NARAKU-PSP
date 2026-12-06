"""tools/speaker_audio.py and the speaker choice in runtime/compressed_assets.h:
a track with no sound in the speaker's range gets NAME_spk.nau with its bass
partials at exact overtones, as loud on the speaker as the target and with
the track's gain; other tracks get none; levelling leaves the speaker file
alone; the EBOOT plays it only for the speaker, also through an alias."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import struct
import subprocess
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
_sys.path.insert(0, str(ROOT / 'tools'))
import pack_audio as P  # noqa: E402
import level_audio as L  # noqa: E402
import speaker_audio as S  # noqa: E402
import runtime_assets as R  # noqa: E402

RATE = 44100


def write(path, frames):
    path.write_bytes(np.asarray(frames, dtype='<i2').tobytes())


def gain(path):
    return struct.unpack('<H', path.read_bytes()[12:14])[0]


# Overtones land on exact multiples of each bass partial, nothing between.
t = np.arange(RATE * 4) / RATE
for hz in (61.0, 90.0, 127.0):
    x = 8000 * np.sin(2 * np.pi * hz * t) * (1 + 0.5 * np.sin(2 * np.pi * 0.5 * t))
    h = S.overtones(x)[RATE:-RATE]
    spec = np.abs(np.fft.rfft(h)) ** 2
    f = np.fft.rfftfreq(len(h), 1 / RATE)
    near = np.zeros(len(f), bool)
    for m in S.OVERTONES:
        near |= np.abs(f - hz * m) < 3
    assert spec[near].sum() / spec.sum() > 0.999, hz
    assert spec[f < hz * 2.5].sum() / spec.sum() < 1e-4, hz

C_TEST = r'''
#include "runtime/compressed_assets.h"
#include <stdlib.h>
int main(int argc, char **argv)
{
    PcmReader r;
    int16_t buf[2048];
    if (argc != 3 || !pcm_reader_open_for(&r, argv[1], atoi(argv[2]))) return 3;
    printf("%d %s %ld\n", r.naud_gain, strrchr(r.naud_path, '/') + 1,
           (long)pcm_reader_read(&r, buf, sizeof buf));
    for (int i = 0; i < 4; ++i) printf("%d\n", buf[i * 300]);
    pcm_reader_close(&r);
    return 0;
}
'''

with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    t = np.arange(RATE * 12) / RATE
    bass = 9000 * np.sin(2 * np.pi * 80 * t) * (0.7 + 0.3 * np.sin(2 * np.pi * 0.3 * t))
    bright = 9000 * np.sin(2 * np.pi * 660 * t)
    write(d / 'bgm_title.pcm', np.stack([bass, bass], 1))
    write(d / 'bgm_exact_1003.pcm', np.stack([bright, bright * 0.8], 1))
    write(d / 'bgm_low.pcm', np.clip((np.stack([bass, bass], 1).astype(np.int64) * 2048 + 2048) >> 12, -32768, 32767))
    P.convert(d, report=lambda *_: None)
    L.level(d, report=lambda *_: None)
    assert (d / 'bgm_low.nau').read_bytes()[14] & 1, 'half-volume copy is an alias'

    assert S.make(d, report=lambda *_: None) == 1
    spk = d / 'bgm_title_spk.nau'
    assert spk.exists() and not (d / 'bgm_exact_1003_spk.nau').exists()
    # The speaker file has the plain levelled gain; the original is raised
    # further for headphones (level_audio.BASS_ONLY_DB).
    assert gain(d / 'bgm_title.nau') > gain(spk) * 2.3
    with tempfile.TemporaryDirectory() as wd:
        exe = P.build_driver(Path(wd))
        orig = L.samples_at_unity(exe, d / 'bgm_title.nau', Path(wd))
        mix = L.samples_at_unity(exe, spk, Path(wd))
    g = gain(spk) / 4096
    assert len(mix) == len(orig)
    assert abs(S.speaker_loudness(mix, g) - S.SPEAKER_TARGET_LUFS) < 0.3
    assert L.bass_only(orig)
    assert np.abs(mix.astype(np.int64)).max() * g <= 32768 * 10 ** (L.CEILING_DB / 20) + 1
    # The original part is still there, unchanged in level.
    f = np.fft.rfftfreq(len(mix), 1 / RATE)
    at80 = np.abs(f - 80) < 2
    a, b = np.abs(np.fft.rfft(orig[:, 0].astype(float))), np.abs(np.fft.rfft(mix[:, 0].astype(float)))
    assert abs(b[at80].sum() / a[at80].sum() - 1) < 0.01

    assert S.make(d, report=lambda *_: None) == 0, 'a second run changes nothing'
    before = spk.read_bytes()
    assert L.level(d, report=lambda *_: None) == 0 and spk.read_bytes() == before
    assert R.is_runtime_asset('bgm_title_spk.nau', __import__('re').compile(r'^bgm_title\.pcm$'))

    # The EBOOT: speaker file only for the speaker, alias gain on top.
    src = d / 't.c'
    src.write_text(C_TEST)
    exe = d / 't'
    subprocess.run(['cc', '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I', str(ROOT), str(src), '-o', str(exe)],
                   check=True)
    def run(name, speaker):
        out = subprocess.run([str(exe), str(d / name), str(speaker)], check=True,
                             capture_output=True, text=True).stdout.split()
        return int(out[0]), out[1], [int(v) for v in out[3:]]
    g_title, g_low, g_spk = gain(d / 'bgm_title.nau'), gain(d / 'bgm_low.nau'), gain(spk)
    assert run('bgm_title.pcm', 0)[:2] == (g_title, 'bgm_title.nau')
    assert run('bgm_title.pcm', 1)[:2] == (g_spk, 'bgm_title_spk.nau')
    assert run('bgm_title.pcm', 1)[2] != run('bgm_title.pcm', 0)[2]
    assert run('bgm_low.pcm', 0)[:2] == ((g_low * g_title + 2048) >> 12, 'bgm_title.nau')
    assert run('bgm_low.pcm', 1)[:2] == ((g_low * g_spk + 2048) >> 12, 'bgm_title_spk.nau')
    assert run('bgm_exact_1003.pcm', 1)[1] == 'bgm_exact_1003.nau'
print('PASS: bass-only music gets a speaker version with exact overtones at the target loudness and the '
      'plain levelled gain; the EBOOT plays it only without headphones, also through an alias')
