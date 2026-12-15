"""The save-slot preview of the player is cut from the player's (half-size) atlas,
which is kept swizzled for the GE: the preview must hold the same texels
as one cut from the plain atlas (it showed a smear of noise before)."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "runtime/texture_swizzle.h"
#define ASSET_ROOT ""
#define CHAR_ATLAS_W 256
#define CHAR_ATLAS_H 512
#define CHAR_ATLAS_BYTES (256*512*4)
#define CHAR_SLOT_W 50
#define CHAR_SRC_W 48
#define CHAR_SRC_H 78
#define CHAR_HALF_W 128
#define CHAR_HALF_H 256
#define CHAR_HALF_BYTES (128*256*4)
#define CHAR_HALF_SLOT_W 25
#define CHAR_DST_W 24
#define CHAR_DST_H 39
#define texture_free free
static void *g_ui_char_atlas;
static void *load_char_half(const char *p) { (void)p; return NULL; }
static void sceKernelDcacheWritebackInvalidateAll(void) {}
#include "runtime/save_previews.h"
int main(void)
{
    uint32_t *plain = malloc(CHAR_HALF_BYTES), *swz = malloc(CHAR_HALF_BYTES);
    uint32_t *a, *b;
    for (int i = 0; i < CHAR_HALF_W * CHAR_HALF_H; ++i) plain[i] = 0x9E3779B9u * (uint32_t)(i + 1);
    g_ui_char_atlas = plain;
    a = save_preview_texture(1);
    clear_save_previews();
    swizzle_8888(swz, plain, CHAR_HALF_W, CHAR_HALF_H);
    texture_mark_swizzled(swz);
    g_ui_char_atlas = swz;
    b = save_preview_texture(1);
    assert(a && b && !memcmp(a, b, 32 * 64 * 4));
    assert(a[1 * 32 + 1] == plain[0 * CHAR_HALF_W + CHAR_HALF_SLOT_W]);
    assert(a[CHAR_DST_H * 32 + CHAR_DST_W] == plain[(CHAR_DST_H - 1) * CHAR_HALF_W + CHAR_HALF_SLOT_W + CHAR_DST_W - 1]);
    puts("ok");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    c = Path(td) / 't.c'
    c.write_text(SRC)
    exe = Path(td) / 't'
    subprocess.run(['cc', '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                    '-I', str(ROOT), str(c), '-o', str(exe)], check=True)
    assert subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.strip() == 'ok'
print('PASS: the save-slot preview reads the swizzled player atlas block by block, '
      'giving the same texels as the plain atlas')
