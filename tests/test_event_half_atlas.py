"""School people (Maps 012/030/039) are drawn 1:1 from a half-size copy of
the event atlas: 2x2 blocks from (1,1), so a 48x78 frame at odd (x,y) is the
24x39 frame at ((x-1)/2,(y-1)/2), alpha-weighted as the player's atlas."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from source_util import main_source
from pathlib import Path
import subprocess, tempfile

r = Path(__file__).resolve().parents[1]
s = main_source(r)
a = s.index('#define EVENT_HALF_W 256')
b = s.index('/* A character\'s drawn-size atlas', a)
pre = r'''#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define memalign(a,n) malloc(n)
static void sceKernelDcacheWritebackRange(void*p,unsigned n){(void)p;(void)n;}
static void *texture_swizzle_loaded(void*t,int w,int h){(void)w;(void)h;return t;}
'''
post = r'''
int main(void){
 static uint32_t src[512*512];
 /* a frame at (49,79): opaque red, its left column half transparent blue */
 for(int y=79;y<79+78;++y)for(int x=49;x<49+48;++x)src[y*512+x]=0xFF0000FFu;
 for(int y=79;y<79+78;++y)src[y*512+49]=0x80FF0000u;
 uint32_t *h=event_half_atlas(src);
 assert(h);
 assert(h[(39+0)*256+24]>>24==0xFF);                 /* (24,39) = ((49-1)/2,(79-1)/2) */
 assert((h[39*256+24]&0xFF)>0x50 && ((h[39*256+24]>>16)&0xFF)>0x50); /* weighted mix */
 assert(h[(39+38)*256+24+23]==0xFF0000FFu);
 assert(h[38*256+24]==0 && h[39*256+23]==0 && h[(39+39)*256+24]==0 && h[39*256+48]==0);
 assert(event_half_people_map(30) && !event_half_people_map(31));
 return 0;}
'''
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    (t / 'x.c').write_text(pre + s[a:b] + post)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Werror', str(t / 'x.c'), '-o', str(t / 'x')], check=True)
    subprocess.run([str(t / 'x')], check=True)
print('PASS: school people half atlas aligned to their frames, alpha-weighted')
