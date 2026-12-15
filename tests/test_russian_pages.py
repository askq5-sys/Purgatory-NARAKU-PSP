"""Russian messages: a form feed opens a new window and is never drawn (it
used to stick to the next word and show as "?"), a newline starts a line,
and three lines fill a window (vm_wait_text)."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from source_util import main_source
from pathlib import Path
import subprocess, tempfile

r = Path(__file__).resolve().parents[1]
s = main_source(r)
a = s.index('static char *strip_message_font_controls(')
b = s.index('\n}\n', s.index('static void vm_wait_text(')) + 3
pre = r'''#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct MapState MapState;
#define MESSAGE_BOX_W 260
static int g_language = 4, g_runtime_message_centred, g_runtime_message_transparent, g_runtime_message_background;
static int russian_lookup(const char **t, size_t *n) { (void)t; (void)n; return 0; }
static uint8_t rec[8] = {0,0,0,0,0,0,0,12};
static const uint8_t *font_find_glyph(uint32_t cp) { (void)cp; return rec; }
static uint32_t utf8_next_cp(const char **p, const char *end) { (void)end; return (unsigned char)*(*p)++; }
static char pages[8][256]; static int npages;
static void vm_wait_text_page(const MapState *m, void *c, int x, int y, int d, const char *s, size_t sl,
                              const char *t, size_t n, int cont)
{ (void)m;(void)c;(void)x;(void)y;(void)d;(void)s;(void)sl;(void)cont;
  memcpy(pages[npages], t, n); pages[npages++][n] = 0; }
'''
post = r'''
int main(void){
 const char *t = "One two.\n2. Three.\f3. Four five.";
 vm_wait_text(0,0,0,0,0,"",0,t,strlen(t),0);
 assert(npages == 2);
 assert(!strcmp(pages[0], "One two.\n2. Three."));
 assert(!strcmp(pages[1], "3. Four five."));
 for (int i = 0; i < npages; ++i) assert(!strchr(pages[i], '\f'));
 return 0;}
'''
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    (t / 'x.c').write_text(pre + s[a:b] + post)
    subprocess.run(['cc', '-std=gnu11', str(t / 'x.c'), '-o', str(t / 'x')], check=True)
    subprocess.run([str(t / 'x')], check=True)
print('PASS: Russian form feed opens a window and is not drawn')
