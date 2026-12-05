"""NAUD audio: the converter's files play back through the runtime's reader, losslessly."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import subprocess
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
_sys.path.insert(0, str(ROOT / 'tools'))
import pack_audio as P  # noqa: E402

HARNESS = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "runtime/compressed_assets.h"
/* Reads NAME.pcm through PcmReader in uneven pieces, twice (rewind), and
 * writes what it got to OUT. */
int main(int argc, char **argv)
{
    PcmReader r;
    static uint8_t buf[16384];
    FILE *out = fopen(argv[2], "wb");
    size_t sizes[] = {16384, 1000, 4, 7};
    long first = 0, second = 0;
    /* With a third argument the file stops reading after that many reads, as
     * open files do on a PSP that slept: the reader opens it again. */
    int fail_after = argc > 3 ? atoi(argv[3]) : -1, reads = 0;
    assert(pcm_reader_open(&r, argv[1]));
#ifdef NAUD_FILE_CACHE
    /* With the file cache the second open reads from memory. */
    pcm_reader_close(&r);
    assert(pcm_reader_open(&r, argv[1]));
#endif
    for (int pass = 0; pass < 2; ++pass) {
        size_t got, k = 0;
        while ((got = pcm_reader_read(&r, buf, sizes[k++ % 4])) > 0) {
            if (pass == 0) { fwrite(buf, 1, got, out); first += (long)got; }
            else second += (long)got;
            if (++reads == fail_after) { fclose(r.file); r.file = fopen("/dev/null", "rb"); }
        }
        assert(pcm_reader_finished(&r));
        assert(pcm_reader_rewind(&r));
        assert(!pcm_reader_finished(&r) || first == 0);
    }
    assert(first == second);
    pcm_reader_close(&r);
    return fclose(out) != 0;
}
'''


def write(path, frames):
    path.write_bytes(np.asarray(frames, dtype='<i2').tobytes())


with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    t = np.arange(44100 * 3 + 517)
    music = np.stack([8000 * np.sin(t * 0.031), 6000 * np.sin(t * 0.017 + 1)], axis=1).astype(np.int16)
    write(d / 'bgm_exact_1000.pcm', music)
    quiet = np.clip((music.astype(np.int64) * 2731 + 2048) >> 12, -32768, 32767)
    write(d / 'bgm_exact_1001.pcm', quiet)                       # 2/3 volume copy -> alias
    quieter = np.clip((quiet.astype(np.int64) * 2048 + 2048) >> 12, -32768, 32767)
    write(d / 'bgm_title.pcm', quieter)                           # copy of the copy: matches 1001 only
    mono = (9000 * np.sin(np.arange(20000) * 0.05)).astype(np.int16)
    write(d / 'se_exact_1000.pcm', np.stack([mono, mono], axis=1))  # mono in stereo
    rng = np.random.default_rng(7)
    noise = rng.integers(-20000, 20000, size=(3001, 2))
    write(d / 'se_noise.pcm', noise)                             # incompressible -> verbatim blocks
    write(d / 'se_plain.pcm', noise[:100])                       # no .nau: read as is
    clicks = np.zeros((5000, 2), dtype=np.int64)                 # near-silence with full-scale clicks:
    clicks[::97] = [32767, -32768]                               # Rice runs far longer than 32 bits
    clicks[1::389] = [-32768, 32767]
    clicks[2000:2100] = rng.integers(-3, 3, size=(100, 2))
    write(d / 'se_clicks.pcm', clicks)
    lines = []
    P.convert(d, report=lines.append)
    assert P.convert(d, report=lines.append) == 0, 'converting again does nothing'
    # The EBOOT follows one alias: every alias points at a file with samples.
    for nau in d.glob('*.nau'):
        data = nau.read_bytes()
        if data[14] & 1:
            assert P.is_sample_file(d / data[16:].split(b'\0')[0].decode()), nau.name
    # An alias of an alias left by the first version is redone.
    (d / 'bgm_title.nau').write_bytes(P.alias_bytes('bgm_exact_1001.nau', 2048))
    redo = []
    P.convert(d, check=True, report=redo.append)
    assert redo[-1] == '1 files to convert', redo
    P.convert(d, report=lines.append)
    assert P.up_to_date(d / 'bgm_title.pcm')
    (d / 'se_plain.nau').unlink()

    head = lambda name: (d / name).read_bytes()[:16]
    assert head('bgm_exact_1000.nau')[:4] == b'NAUD' and head('bgm_exact_1000.nau')[5] == 2
    assert head('bgm_exact_1001.nau')[14] & 1, 'quiet copy is an alias'
    assert (d / 'bgm_exact_1001.nau').stat().st_size < 64
    assert head('se_exact_1000.nau')[5] == 1, 'identical channels stored mono'
    assert (d / 'bgm_exact_1000.nau').stat().st_size * 2 < (d / 'bgm_exact_1000.pcm').stat().st_size
    assert (d / 'se_noise.nau').stat().st_size <= (d / 'se_noise.pcm').stat().st_size + 64, 'noise falls back to verbatim'

    c, exe = d / 'h.c', d / 'h'
    c.write_text(HARNESS)
    subprocess.run(['cc', '-std=c99', '-O0', '-Wall', '-Werror', '-I', str(ROOT), str(c), '-o', str(exe)], check=True)

    cached = d / 'h_cached'
    subprocess.run(['cc', '-std=c99', '-O0', '-Wall', '-Werror', '-DNAUD_FILE_CACHE',
                    '-D_POSIX_C_SOURCE=200809L', '-I', str(ROOT), str(c), '-o', str(cached)], check=True)

    def play(name, *extra):
        out = d / (name + '.out')
        subprocess.run([str(exe), str(d / (name + '.pcm')), str(out), *extra], check=True)
        got = P.load(out)
        # The same through the in-memory file cache of small audio files.
        subprocess.run([str(cached), str(d / (name + '.pcm')), str(out), *extra], check=True)
        assert np.array_equal(P.load(out), got), name + ' differs through the file cache'
        return got

    assert np.array_equal(play('bgm_exact_1000'), music), 'lossless'
    got_title = play('bgm_title')
    assert got_title.shape == quieter.shape and np.abs(got_title - quieter).max() <= 1
    got_quiet = play('bgm_exact_1001')
    assert got_quiet.shape == quiet.shape and np.abs(got_quiet - quiet).max() <= 1
    assert np.array_equal(play('se_exact_1000'), np.stack([mono, mono], axis=1))
    assert np.array_equal(play('se_noise'), noise)
    assert np.array_equal(play('se_clicks'), clicks), 'long Rice runs decode exactly'
    assert np.array_equal(play('se_plain'), noise[:100]), '.pcm without .nau still plays'
    # Music longer than 10 s streams through a large stdio buffer and, when
    # its file stops reading, continues from a fresh open at the same place.
    long_t = np.arange(44100 * 12 + 33)
    long_music = np.stack([7000 * np.sin(long_t * 0.013), 5000 * np.sin(long_t * 0.029)], axis=1).astype(np.int16)
    write(d / 'bgm_exact_1002.pcm', long_music)
    P.convert(d, report=lines.append)
    assert np.array_equal(play('bgm_exact_1002'), long_music)
    for fail in ('1', '5', '77'):
        assert np.array_equal(play('bgm_exact_1002', fail), long_music), 'reopened at the same place'
    # Extreme values and mid/side: full-scale opposite channels stay exact.
    edge = np.array([[32767, -32768], [-32768, 32767], [0, -1], [-1, 0]] * 700, dtype=np.int16)
    write(d / 'se_edge.pcm', edge)
    P.convert(d, report=lines.append)
    assert np.array_equal(play('se_edge'), edge)
print('PASS: NAUD audio is lossless (stereo, mid/side, mono, verbatim), also through the in-memory file cache; aliases are within one step, loops, continues after its file stops reading and falls back to .pcm')
