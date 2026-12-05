"""assets/assets.pak (tools/build_asset_pack.py, runtime/asset_pack.h): the
runtime reads every packed file byte for byte through stdio (fread, fseek,
ftell, getc) from several FILEs at once, finds every name, falls back for
names it lacks, and ignores a truncated or damaged pack."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import random
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
_sys.path.insert(0, str(ROOT / 'tools'))
import build_asset_pack as B  # noqa: E402

C = r'''
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include "runtime/asset_pack.h"
static long file_size(const char *p) { FILE *f = fopen(p, "rb"); long n; fseek(f, 0, SEEK_END); n = ftell(f); fclose(f); return n; }
int main(int argc, char **argv)
{
    char prefix[512], path[1024];
    unsigned i, count;
    static unsigned char a[1 << 20], b[1 << 20];
    snprintf(prefix, sizeof prefix, "%s/", argv[1]);
    count = pack_init(prefix);
    if (argc > 2) { printf("%u\n", count); return 0; }
    assert(count == g_pack_count && count > 0);
    for (i = 0; i < count; ++i) {
        const char *name = g_pack_names + g_pack_entries[i].name;
        FILE *p, *q, *loose;
        long size, n;
        snprintf(path, sizeof path, "%s%s", prefix, name);
        p = pack_open_entry(path, "rb");
        q = pack_open_entry(path, "rb");                 /* two readers of one file */
        loose = fopen(path, "rb");
        assert(p && q && loose);
        size = file_size(path);
        assert(fseek(p, 0, SEEK_END) == 0 && ftell(p) == size && fseek(p, 0, SEEK_SET) == 0);
        n = (long)fread(a, 1, sizeof a, p);
        assert(n == (size < (long)sizeof a ? size : (long)sizeof a));
        assert((long)fread(b, 1, sizeof b, loose) == n && !memcmp(a, b, (size_t)n));
        while ((n = (long)fread(a, 1, sizeof a, p)) > 0)        /* the rest of a large file */
            assert((long)fread(b, 1, (size_t)n, loose) == n && !memcmp(a, b, (size_t)n));
        assert(fgetc(loose) == EOF);
        if (size <= (long)sizeof b) { rewind(loose); assert((long)fread(b, 1, sizeof b, loose) == size); }
        if (size > 3 && size <= (long)sizeof b) {        /* small reads, seeks back and getc */
            assert(fseek(q, size / 2, SEEK_SET) == 0 && getc(q) == b[size / 2]);
            assert(fseek(q, -2, SEEK_CUR) == 0 && getc(q) == b[size / 2 - 1]);
            assert(fseek(q, -1, SEEK_END) == 0 && getc(q) == b[size - 1] && getc(q) == EOF);
            assert(fseek(q, size + 1, SEEK_SET) != 0);
        }
        fclose(p); fclose(q); fclose(loose);
        assert(!pack_lacks(path));
    }
    {   /* after a sleep the open pack cannot be read: it is opened again */
        FILE *p, *loose;
        long n;
        snprintf(path, sizeof path, "%s%s", prefix, g_pack_names + g_pack_entries[count - 1].name);
        p = pack_open_entry(path, "rb");
        loose = fopen(path, "rb");
        assert(p && loose);
        close(g_pack_fd);                                 /* the descriptor goes dead */
        n = (long)fread(a, 1, sizeof a, p);
        assert(n == file_size(path) || n == (long)sizeof a);
        assert((long)fread(b, 1, (size_t)n, loose) == n && !memcmp(a, b, (size_t)n));
        fclose(p); fclose(loose);
        g_pack_fd = 9999;                                 /* not a descriptor at all */
        p = pack_open_entry(path, "rb");
        assert(p && fgetc(p) == b[0]);
        fclose(p);
    }
    snprintf(path, sizeof path, "%snot_there.bin", prefix);
    assert(!pack_open_entry(path, "rb") && pack_lacks(path));
    snprintf(path, sizeof path, "%s%s", prefix, g_pack_names + g_pack_entries[0].name);
    assert(!pack_open_entry(path, "wb") && !pack_open_entry(path, "r+b"));
    assert(!pack_open_entry("/elsewhere/x", "rb") && !pack_lacks("/elsewhere/x"));
    pack_close();
    assert(!pack_lacks(path));
    puts("ok");
    return 0;
}
'''

with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    assets = d / 'assets'
    assets.mkdir()
    rnd = random.Random(7)
    files = []
    for i, size in enumerate([0, 1, 63, 64, 65, 1000, 4096, 70000, 1500000]):
        p = assets / f'map{i:03d}_vm.bin'
        p.write_bytes(bytes(rnd.getrandbits(8) for _ in range(size)))
        files.append(p)
    (assets / 'se_exact_1000.nau').write_bytes(b'NAUD' + bytes(500))
    files.append(assets / 'se_exact_1000.nau')
    count, _ = B.build(assets, files)
    assert count == len(files)
    index = B.read_index(assets / B.PACK_NAME)
    assert sorted(index) == sorted(p.name for p in files)
    raw = (assets / B.PACK_NAME).read_bytes()
    for name, (off, size) in index.items():
        assert off % B.ALIGN == 0 and raw[off:off + size] == (assets / name).read_bytes()
    exe = d / 't'
    (d / 't.c').write_text(C)
    subprocess.run(['cc', '-O1', '-Wall', '-Wextra', '-Wno-unused-function', '-fsanitize=address,undefined',
                    '-I', str(ROOT), str(d / 't.c'), '-o', str(exe)], check=True)
    assert subprocess.run([str(exe), str(assets)], check=True, capture_output=True, text=True).stdout.strip() == 'ok'
    # A pack cut short, or with a damaged index, is not used at all.
    good = raw
    for bad in (good[:-1], b'NPK2' + good[4:], good[:12] + bytes(12) + good[24:]):
        (assets / B.PACK_NAME).write_bytes(bad)
        assert subprocess.run([str(exe), str(assets), 'count'], check=True, capture_output=True,
                              text=True).stdout.strip() == '0'
    # The builder picks only files the EBOOT loads.
    (assets / 'leftover_dialog_page.png').write_bytes(b'x')
    names = [p.name for p in B.pack_files(assets)]
    assert 'leftover_dialog_page.png' not in names and B.PACK_NAME not in names
print('PASS: the asset pack serves every file byte for byte through stdio, from several readers at once, '
      'opens itself again when its descriptor stops working, falls back for missing names and ignores a damaged pack')
