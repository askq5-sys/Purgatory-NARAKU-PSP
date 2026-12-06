"""Options > Controls: each action keeps one button, a button taken from
another action swaps with it (Confirm and Cancel / Menu never get L or R,
which turn inventory pages), cycling skips the buttons an action cannot
use, and the settings file keeps the layout (zero bytes of older files and
a damaged layout give the defaults). The movement setting decides whether
the d-pad, the stick or both move, and the directions that do not move
become buttons an action can use."""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from pathlib import Path
import subprocess, tempfile

ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / 'runtime' / 'input.inc').read_text()
a = src.index('/* Button settings (Options > Controls).')
b = src.index('static void config_defaults(void)')
FAKE_PSPCTRL = r'''
#include <stdint.h>
enum { PSP_CTRL_SELECT = 1, PSP_CTRL_START = 8, PSP_CTRL_UP = 0x10, PSP_CTRL_RIGHT = 0x20,
       PSP_CTRL_DOWN = 0x40, PSP_CTRL_LEFT = 0x80, PSP_CTRL_LTRIGGER = 0x100, PSP_CTRL_RTRIGGER = 0x200,
       PSP_CTRL_TRIANGLE = 0x1000, PSP_CTRL_CIRCLE = 0x2000, PSP_CTRL_CROSS = 0x4000, PSP_CTRL_SQUARE = 0x8000 };
typedef struct { unsigned int TimeStamp, Buttons; unsigned char Lx, Ly, Rsrv[6]; } SceCtrlData;
static SceCtrlData g_fake_pad;
static int sceCtrlPeekBufferPositive(SceCtrlData *p, int n) { (void)n; *p = g_fake_pad; return 1; }
'''
C = r'''
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "runtime/pad_input.h"
''' + src[a:b] + r'''
int main(void)
{
    SceCtrlData pad;
    /* Movement: both, d-pad only (the stick gives its own buttons), stick
     * only (the d-pad gives its own buttons); the dead zone holds. */
    g_fake_pad.Buttons = PSP_CTRL_UP | PSP_CTRL_CROSS; g_fake_pad.Lx = 250; g_fake_pad.Ly = 128;
    g_move_mode = MOVE_BOTH; pad_peek(&pad, 1);
    assert(pad.Buttons == (PSP_CTRL_UP | PSP_CTRL_RIGHT | PSP_CTRL_CROSS));
    g_move_mode = MOVE_DPAD; pad_peek(&pad, 1);
    assert(pad.Buttons == (PSP_CTRL_UP | PAD_STICK_RIGHT | PSP_CTRL_CROSS));
    g_move_mode = MOVE_STICK; pad_peek(&pad, 1);
    assert(pad.Buttons == (PSP_CTRL_RIGHT | PAD_DPAD_UP | PSP_CTRL_CROSS));
    g_fake_pad.Buttons = 0; g_fake_pad.Lx = 128 + PAD_STICK_DEAD - 1; g_fake_pad.Ly = 128 - PAD_STICK_DEAD;
    pad_peek(&pad, 1);
    assert(pad.Buttons == PSP_CTRL_UP);
    /* Direction buttons can be given only when that control does not move. */
    g_move_mode = MOVE_BOTH;
    buttons_default();
    assert(!button_allowed(ACTION_CONFIRM, BUTTON_STICK_UP) && !button_allowed(ACTION_DASH, BUTTON_DPAD_LEFT));
    move_mode_set(MOVE_DPAD);
    assert(button_allowed(ACTION_CONFIRM, BUTTON_STICK_UP) && !button_allowed(ACTION_CONFIRM, BUTTON_DPAD_UP));
    button_assign(ACTION_DASH, BUTTON_STICK_DOWN);
    assert(g_button_map[ACTION_DASH] == BUTTON_STICK_DOWN);
    move_mode_set(MOVE_STICK);
    assert(g_button_map[ACTION_DASH] == BUTTON_R);       /* back to its default */
    button_assign(ACTION_CONFIRM, BUTTON_DPAD_LEFT);
    assert(g_button_map[ACTION_CONFIRM] == BUTTON_DPAD_LEFT);
    move_mode_set(MOVE_BOTH);
    assert(!memcmp(g_button_map, g_button_defaults, sizeof g_button_map));

    unsigned char cfg[3];
    buttons_default();
    assert(g_button_map[ACTION_CONFIRM] == BUTTON_CROSS && g_button_map[ACTION_CANCEL] == BUTTON_CIRCLE &&
           g_button_map[ACTION_DASH] == BUTTON_R);
    /* Swap: Confirm takes Circle, Cancel gets Cross. */
    button_assign(ACTION_CONFIRM, BUTTON_CIRCLE);
    assert(g_button_map[ACTION_CONFIRM] == BUTTON_CIRCLE && g_button_map[ACTION_CANCEL] == BUTTON_CROSS);
    /* Confirm and Cancel cannot take L or R. */
    button_assign(ACTION_CANCEL, BUTTON_L);
    assert(g_button_map[ACTION_CANCEL] == BUTTON_CROSS);
    for (int i = 0; i < 20; ++i) {
        int c = button_cycle(ACTION_CONFIRM, 1);
        assert(c != BUTTON_L && c != BUTTON_R);
        button_assign(ACTION_CONFIRM, c);
        assert(g_button_map[0] != g_button_map[1] && g_button_map[1] != g_button_map[2] && g_button_map[0] != g_button_map[2]);
    }
    /* Dash on L; Cancel takes Dash's old place? Dash -> Circle-holder swap
     * would give Cancel L, which it cannot use: it gets a free button. */
    buttons_default();
    button_assign(ACTION_DASH, BUTTON_L);
    button_assign(ACTION_DASH, BUTTON_CIRCLE);
    assert(g_button_map[ACTION_DASH] == BUTTON_CIRCLE);
    assert(g_button_map[ACTION_CANCEL] != BUTTON_L && g_button_map[ACTION_CANCEL] != BUTTON_R &&
           g_button_map[ACTION_CANCEL] != BUTTON_CROSS && g_button_map[ACTION_CANCEL] != BUTTON_CIRCLE);
    /* Every action in turn through every button stays a valid layout. */
    for (int act = 0; act < ACTION_COUNT; ++act)
        for (int k = 0; k < BUTTON_COUNT * 2; ++k) {
            button_assign(act, button_cycle(act, k & 1 ? 1 : -1));
            for (int x = 0; x < ACTION_COUNT; ++x) {
                assert(button_allowed(x, g_button_map[x]));
                for (int y = x + 1; y < ACTION_COUNT; ++y) assert(g_button_map[x] != g_button_map[y]);
            }
        }
    /* Settings file bytes. */
    buttons_default();
    button_assign(ACTION_CANCEL, BUTTON_START);
    button_assign(ACTION_DASH, BUTTON_SQUARE);
    for (int x = 0; x < ACTION_COUNT; ++x) cfg[x] = (unsigned char)(g_button_map[x] + 1);
    buttons_default();
    buttons_from_config(cfg);
    assert(g_button_map[ACTION_CANCEL] == BUTTON_START && g_button_map[ACTION_DASH] == BUTTON_SQUARE);
    memset(cfg, 0, sizeof cfg);
    buttons_from_config(cfg);
    assert(!memcmp(g_button_map, g_button_defaults, sizeof g_button_map));
    cfg[0] = BUTTON_TRIANGLE + 1; cfg[1] = BUTTON_TRIANGLE + 1; cfg[2] = 0;
    buttons_from_config(cfg);
    assert(!memcmp(g_button_map, g_button_defaults, sizeof g_button_map));
    cfg[0] = BUTTON_L + 1; cfg[1] = 0; cfg[2] = 0;
    buttons_from_config(cfg);
    assert(g_button_map[ACTION_CONFIRM] == BUTTON_CROSS);
    puts("ok");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    c = Path(td) / 't.c'
    c.write_text(C)
    (Path(td) / 'pspctrl.h').write_text(FAKE_PSPCTRL)
    exe = Path(td) / 't'
    subprocess.run(['cc', '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-Wno-unused-const-variable',
                    '-I', td, '-I', str(ROOT), str(c), '-o', str(exe)], check=True)
    assert subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.strip() == 'ok'
print('PASS: button settings keep one distinct allowed button per action, swap on conflict, '
      'and survive the settings file; movement by d-pad, stick or both, the free directions usable as buttons')
