"""Font drawing: glyph runs bind the font page and set the tint state only
when the page changes, and the white palette is filled once. Every glyph
must still be drawn with the same GU state (texture, palette contents the GE
loads, filter, texture function) and the same vertices as before, and the
state left behind must match too (tests/font_runs_reference.inc)."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
font = (ROOT / 'runtime' / 'font_text.inc').read_text()
inventory = (ROOT / 'runtime' / 'inventory.inc').read_text()
graphics = (ROOT / 'runtime' / 'graphics.inc').read_text()


def fn(text, name):
    m = re.search(r'^static [^\n]*\b' + name + r'\(', text, re.M)
    a = m.start()
    return text[a:text.index('\n}\n', a) + 3]


def block(text, start, end_marker):
    a = text.index(start)
    return text[a:text.index(end_marker, a) + len(end_marker)]


current = '\n'.join([
    'static int32_t g_font_clut_rgb = -1;',
    'static int g_ui_text_alpha = 255;',
    'static float choice_text_scale(void) { return 0.55f; }',
    fn(font, 'font_find_glyph'), fn(font, 'utf8_next_cp'),
    block(font, 'static const uint8_t g_text_palette', '};\n'),
    fn(font, 'bind_font_page_color'),
    block(font, 'typedef struct { int started, page; } FontRun;', '\n'),
    fn(font, 'font_run_glyph'), fn(font, 'font_run_end'),
    fn(font, 'draw_glyph_cp_color'), fn(font, 'parse_text_color_escape'),
    fn(font, 'latin_word_cp'), fn(font, 'latin_word_width'),
    fn(font, 'draw_utf8_wrapped'), fn(font, 'draw_choice_text'),
    fn(inventory, 'ui_inventory_name'),
])

PRELUDE = r'''
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FONT_TEX_W 512
#define FONT_TEX_H 512
#define FONT_MAX_PAGES 8
#define FONT_CELL_W 24
#define FONT_CELL_H 28
#define SCREEN_H 272
#define FONT_COLS 21
#define FONT_MAP_HEADER_BYTES 12
#define FONT_GLYPH_BYTES 8
enum { GU_PSM_8888 = 3, GU_PSM_T8 = 5, GU_TFX_MODULATE = 0, GU_TFX_REPLACE = 3,
       GU_TCC_RGBA = 1, GU_NEAREST = 0, GU_LINEAR = 1, GU_FALSE = 0,
       GU_SPRITES = 6, GU_TEXTURE_32BITF = 3, GU_COLOR_8888 = 7 << 2,
       GU_VERTEX_32BITF = 3 << 7, GU_TRANSFORM_2D = 1 << 23 };
typedef struct { float u, v; uint32_t color; float x, y, z; } TextureColorVertex;
typedef struct {
    uint8_t *map_bin; size_t map_size; int glyph_count, page_count;
    void *pages[FONT_MAX_PAGES];
    uint32_t clut[256] __attribute__((aligned(16)));
} FontState;
static FontState g_font;
static uint16_t read_u16_le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t read_u32_le(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

/* GU model: the CPU writes the palette into its cache; the GE only sees
 * what was written back, at the moment the palette is loaded. */
static uint32_t g_memory_clut[256];
static struct {
    uint32_t clut_sum; int clut_mode, tex_mode; const void *tex; int tex_w, tex_h;
    int func, tcc, min_filter, mag_filter;
} gu;
static FILE *g_log;
static void sceKernelDcacheWritebackRange(const void *p, unsigned size)
{ if (p == g_font.clut) memcpy(g_memory_clut, g_font.clut, size); }
static void sceGuClutMode(int psm, int shift, int mask, int a) { gu.clut_mode = psm * 1000 + shift * 100 + mask + a; }
static void sceGuClutLoad(int blocks, const void *p)
{ uint32_t s = 0; int i; (void)p; for (i = 0; i < blocks * 8; ++i) s = s * 31u + g_memory_clut[i]; gu.clut_sum = s; }
static void sceGuTexMode(int psm, int a, int b, int c) { gu.tex_mode = psm * 1000 + a * 100 + b * 10 + c; }
static void sceGuTexImage(int level, int w, int h, int stride, const void *p) { (void)level; (void)stride; gu.tex = p; gu.tex_w = w; gu.tex_h = h; }
static void sceGuTexFunc(int f, int c) { gu.func = f; gu.tcc = c; }
static void sceGuTexFilter(int a, int b) { gu.min_filter = a; gu.mag_filter = b; }
static void *sceGuGetMemory(size_t n) { static unsigned char pool[1 << 16]; static size_t at; if (at + n > sizeof(pool)) at = 0; at += n; return pool + at - n; }
static void log_state(const char *what)
{
    fprintf(g_log, "%s clut=%08x/%d tex=%d/%p %dx%d func=%d/%d filter=%d/%d\n", what,
            gu.clut_sum, gu.clut_mode, gu.tex_mode, gu.tex, gu.tex_w, gu.tex_h,
            gu.func, gu.tcc, gu.min_filter, gu.mag_filter);
}
static void sceGuDrawArray(int prim, int vtype, int count, const void *idx, const void *v)
{
    const TextureColorVertex *t = (const TextureColorVertex *)v; int i;
    (void)idx;
    log_state("draw");
    fprintf(g_log, "  prim=%d vtype=%d", prim, vtype);
    for (i = 0; i < count; ++i)
        fprintf(g_log, " (%a %a %08x %a %a %a)", t[i].u, t[i].v, t[i].color, t[i].x, t[i].y, t[i].z);
    fputc('\n', g_log);
}
static int g_language;
static const char *g_choice_labels[6];
static unsigned int g_choice_disabled;
static size_t g_choice_lengths[6];
'''

MAIN = r'''
static void reset(void)
{
    int i;
    memset(&gu, 0, sizeof(gu));
    memset(g_memory_clut, 0, sizeof(g_memory_clut));
    for (i = 0; i < 256; ++i) g_font.clut[i] = ((uint32_t)i << 24) | 0x00FFFFFFu;
    g_font_clut_rgb = -1;
}

static const char *texts[] = {
    "Hello, world! \\c[2]Red\\c[0] and \\c[18]more\\c[0] text.",
    "\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82 mixed \xd0\x9c\xd0\xb8\xd1\x80 pages AB\xd0\x96\xd0\x96" "C",
    "Line one\nLine two that is rather long and will need to wrap around\nthree",
    "\xe2\x82\xac missing glyph and \xe2\x82\xac again ?",
    "",
    " ",
    "\\c[3]",
};

static void run(int ref)
{
    int i;
    reset();
    for (g_language = 0; g_language <= 4; g_language += 4)
    for (i = 0; i < (int)(sizeof(texts) / sizeof(texts[0])); ++i) {
        size_t n = strlen(texts[i]);
        if (ref) ref_draw_utf8_wrapped(texts[i], n, 10.0f, 20.0f + i, 300.0f, 3);
        else draw_utf8_wrapped(texts[i], n, 10.0f, 20.0f + i, 300.0f, 3);
        log_state("after");
        g_choice_labels[0] = texts[i]; g_choice_lengths[0] = n;
        if (ref) ref_draw_choice_text(0, 5.0f, 7.0f); else draw_choice_text(0, 5.0f, 7.0f);
        log_state("after");
        if (ref) ref_ui_inventory_name(texts[i], n, 3.0f, 4.0f, 90.0f);
        else ui_inventory_name(texts[i], n, 3.0f, 4.0f, 90.0f);
        log_state("after");
    }
}

int main(int argc, char **argv)
{
    static uint8_t map[FONT_MAP_HEADER_BYTES + 200 * FONT_GLYPH_BYTES];
    static uint8_t pages[2][16];
    int n = 0;
    uint32_t cp;
    (void)argc;
    /* ASCII on page 0, Cyrillic on page 1; the euro sign is missing. */
    for (cp = 32; cp < 127; ++cp, ++n) {
        uint8_t *r = map + FONT_MAP_HEADER_BYTES + n * FONT_GLYPH_BYTES;
        r[0] = (uint8_t)cp; r[4] = 0; r[5] = (uint8_t)n; r[7] = (uint8_t)(10 + cp % 9);
    }
    for (cp = 0x410; cp < 0x450; ++cp, ++n) {
        uint8_t *r = map + FONT_MAP_HEADER_BYTES + n * FONT_GLYPH_BYTES;
        r[0] = (uint8_t)cp; r[1] = (uint8_t)(cp >> 8); r[4] = 1; r[5] = (uint8_t)(cp - 0x410); r[7] = 16;
    }
    g_font.map_bin = map; g_font.glyph_count = n; g_font.page_count = 2;
    g_font.pages[0] = pages[0]; g_font.pages[1] = pages[1];
    g_log = fopen(argv[1], "w"); run(1); fclose(g_log);
    g_log = fopen(argv[2], "w"); run(0); fclose(g_log);
    return 0;
}
'''

reference = (ROOT / 'tests' / 'font_runs_reference.inc').read_text()
draw_rect = ('#define SPRITE_SLICE_TEXELS 32\n#define SPRITE_SLICE_MIN 64.0f\n' +
             fn(graphics, 'sprite_strip_count') + fn(graphics, 'sprite_strip_edge') + fn(graphics, 'sprite_strip') +
             fn(graphics, 'draw_bound_rect_color'))
with tempfile.TemporaryDirectory() as d:
    c = Path(d) / 'font_runs.c'
    c.write_text(PRELUDE + draw_rect + current + reference + MAIN)
    exe = Path(d) / 'font_runs'
    subprocess.run(['cc', '-std=gnu99', '-O1', '-Wall', '-Wno-unused-function',
                    str(c), '-o', str(exe), '-lm'], check=True)
    old, new = Path(d) / 'old.txt', Path(d) / 'new.txt'
    subprocess.run([str(exe), str(old), str(new)], check=True)
    a, b = old.read_text(), new.read_text()
    draws = a.count('draw ')
    assert draws > 100 and 'clut=00000000' not in a, 'the test should draw real glyphs'
    assert a == b, 'glyph runs changed what the GE draws'
print(f'PASS: {draws} glyphs are drawn with the same GU state, palette and vertices '
      'as before glyph runs, and leave the same state behind')
