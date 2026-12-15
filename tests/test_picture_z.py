"""Pictures in a release are NAME.p44.z: picture_read() inflates them into
the header, portrait header and texture, using only its fixed arena, and
still reads a plain NAME.p44 when no .z is there."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from source_util import main_source
from pathlib import Path
import struct, subprocess, tempfile, zlib, random

r = Path(__file__).resolve().parents[1]
s = main_source(r)
a = s.index('static int picture_header_ok(')
b = s.index('\n}\n', a) + 3
c = s.index('#ifdef NARAKU_COMPRESSED_ASSETS\n/* A picture file')
d = s.index('static int picture_prefetch_thread(', c)
pre = r'''#define NARAKU_COMPRESSED_ASSETS 1
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
static unsigned read_u16_le(const unsigned char *p){return p[0]|p[1]<<8;}
static size_t read_chunked(void *d,size_t n,FILE *f){return fread(d,1,n,f);}
static int pack_lacks(const char *p){(void)p;return 0;}
'''
post = r'''
int main(int argc,char**argv){(void)argc;
 unsigned char h[8],ph[12]; static unsigned char tex[512*512*2],want[512*512*2];
 FILE*f=fopen(argv[3],"rb");assert(fread(want,1,sizeof want,f)==sizeof want);fclose(f);
 memset(ph,0,12);assert(picture_read(argv[1],h,ph,tex)==1);
 assert(!memcmp(h,"NPR1",4)&&ph[0]==7&&ph[11]==9&&!memcmp(tex,want,sizeof tex));
 memset(tex,0,sizeof tex);assert(picture_read(argv[2],h,ph,tex)==1);
 assert(!memcmp(h,"NP50",4)&&!memcmp(tex,want,sizeof tex));
 assert(picture_read("/nonexistent/pic.p44",h,ph,tex)==0);
 return 0;}
'''
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    rnd = random.Random(5)
    tex = bytearray(512 * 512 * 2)
    for y in range(390):
        for x in range(200):
            tex[(y * 512 + x) * 2] = rnd.randrange(256)
            tex[(y * 512 + x) * 2 + 1] = rnd.randrange(256)
    (t / 'tex.bin').write_bytes(tex)
    portrait = struct.pack('<4sHH', b'NPR1', 200, 390) + bytes([7] + [0] * 10 + [9]) + tex
    (t / 'a.p44.z').write_bytes(zlib.compress(portrait, 9))
    (t / 'a.p44').write_bytes(b'stale plain copy')   # the .z is read first
    (t / 'b.p44').write_bytes(struct.pack('<4sHH', b'NP50', 75, 18) + tex)
    (t / 'x.c').write_text(pre + s[a:b] + s[c:d] + post)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    str(t / 'x.c'), '-o', str(t / 'x'), '-lz'], check=True)
    subprocess.run([str(t / 'x'), str(t / 'a.p44'), str(t / 'b.p44'), str(t / 'tex.bin')], check=True)
print('picture .z read: ok')
