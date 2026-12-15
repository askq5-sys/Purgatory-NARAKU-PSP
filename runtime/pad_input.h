/* Pad reading with the movement setting (Options > Controls > Movement).
 *
 * Every pad read of the game goes through pad_peek (sceCtrlPeekBufferPositive
 * is redefined to it below), which returns the directions the game should
 * see as the d-pad bits:
 *   MOVE_BOTH   the d-pad and the analog stick both move;
 *   MOVE_DPAD   only the d-pad moves; the stick's four directions become
 *               buttons (PAD_STICK_*) that can be given to an action;
 *   MOVE_STICK  only the stick moves; the d-pad's four directions become
 *               buttons (PAD_DPAD_*).
 * The extra buttons use bits the PSP does not report. */
#ifndef NARAKU_PAD_INPUT_H
#define NARAKU_PAD_INPUT_H
#include <pspctrl.h>
#include <stdint.h>

enum { MOVE_BOTH, MOVE_DPAD, MOVE_STICK, MOVE_MODES };
static int g_move_mode = MOVE_DPAD;

#define PAD_DIRS (PSP_CTRL_UP | PSP_CTRL_RIGHT | PSP_CTRL_DOWN | PSP_CTRL_LEFT)
#define PAD_STICK_UP    0x10000000u
#define PAD_STICK_RIGHT 0x20000000u
#define PAD_STICK_DOWN  0x40000000u
#define PAD_STICK_LEFT  0x80000000u
#define PAD_DPAD_UP     0x04000000u
#define PAD_DPAD_RIGHT  0x08000000u
#define PAD_DPAD_DOWN   0x00000002u
#define PAD_DPAD_LEFT   0x00000004u
#define PAD_STICK_DEAD  56          /* of 128 from the centre */

/* Options > Controls > Analog stick. The defaults are the stick as it always
 * read: each axis on its own past PAD_STICK_DEAD (a cross), diagonals
 * allowed, no running by tilt, the centre where the PSP reports it. */
enum { STICK_CROSS, STICK_CIRCLE };
static int g_stick_dead = PAD_STICK_DEAD;   /* 8..120 */
static int g_stick_shape = STICK_CROSS;
static int g_stick_diag = 1;                /* both axes at once */
static int g_stick_run = 0;                 /* 0 off, else 64..124: Dash past it */
static int g_stick_cx, g_stick_cy;          /* the stick's resting point, -40..40 */
/* The Dash button's bits, for running by tilt (input.inc sets it). */
static uint32_t (*g_pad_dash_bits)(void);

static void stick_defaults(void)
{
    g_stick_dead = PAD_STICK_DEAD; g_stick_shape = STICK_CROSS; g_stick_diag = 1;
    g_stick_run = 0; g_stick_cx = g_stick_cy = 0;
}

/* The stick's tilt from its resting point, -128..127 each way. */
static void pad_stick_tilt(const SceCtrlData *pad, int *dx, int *dy)
{
    *dx = (int)pad->Lx - 128 - g_stick_cx;
    *dy = (int)pad->Ly - 128 - g_stick_cy;
}

/* The stick as d-pad bits. */
static uint32_t pad_stick_dirs(const SceCtrlData *pad)
{
    int dx, dy, ax, ay;
    uint32_t h = 0, v = 0;
    pad_stick_tilt(pad, &dx, &dy);
    ax = dx < 0 ? -dx : dx; ay = dy < 0 ? -dy : dy;
    if (g_stick_shape == STICK_CIRCLE) {
        if (dx * dx + dy * dy < g_stick_dead * g_stick_dead) return 0;
        /* Eight sectors of 45 degrees: an axis counts within 67.5 degrees
         * of it (tan 22.5 = 0.4142 = 53/128). */
        if (ax * 128 >= ay * 53) h = dx < 0 ? PSP_CTRL_LEFT : PSP_CTRL_RIGHT;
        if (ay * 128 >= ax * 53) v = dy < 0 ? PSP_CTRL_UP : PSP_CTRL_DOWN;
    } else {
        if (ax >= g_stick_dead) h = dx < 0 ? PSP_CTRL_LEFT : PSP_CTRL_RIGHT;
        if (ay >= g_stick_dead) v = dy < 0 ? PSP_CTRL_UP : PSP_CTRL_DOWN;
    }
    if (h && v && !g_stick_diag) {
        if (ax >= ay) v = 0; else h = 0;
    }
    return h | v;
}

/* Tilted past the running ring. */
static int pad_stick_running(const SceCtrlData *pad)
{
    int dx, dy;
    if (!g_stick_run) return 0;
    pad_stick_tilt(pad, &dx, &dy);
    return dx * dx + dy * dy >= g_stick_run * g_stick_run;
}

/* d-pad bits moved to the extra bits of the stick or of the d-pad. */
static uint32_t pad_dirs_as(uint32_t dirs, int stick)
{
    uint32_t out = 0;
    if (dirs & PSP_CTRL_UP)    out |= stick ? PAD_STICK_UP : PAD_DPAD_UP;
    if (dirs & PSP_CTRL_RIGHT) out |= stick ? PAD_STICK_RIGHT : PAD_DPAD_RIGHT;
    if (dirs & PSP_CTRL_DOWN)  out |= stick ? PAD_STICK_DOWN : PAD_DPAD_DOWN;
    if (dirs & PSP_CTRL_LEFT)  out |= stick ? PAD_STICK_LEFT : PAD_DPAD_LEFT;
    return out;
}

/* The buttons as the game sees them under a movement mode. */
static uint32_t pad_buttons_for(uint32_t raw, uint32_t stick, int mode)
{
    uint32_t dpad = raw & PAD_DIRS, rest = raw & ~PAD_DIRS;
    if (mode == MOVE_DPAD) return rest | dpad | pad_dirs_as(stick, 1);
    if (mode == MOVE_STICK) return rest | stick | pad_dirs_as(dpad, 0);
    return rest | dpad | stick;
}

static int pad_peek(SceCtrlData *pad, int count)
{
    int got = sceCtrlPeekBufferPositive(pad, count);
    if (got > 0) {
        uint32_t stick = pad_stick_dirs(pad);
        pad->Buttons = pad_buttons_for(pad->Buttons, stick, g_move_mode);
        if (stick && g_move_mode != MOVE_DPAD && g_pad_dash_bits && pad_stick_running(pad))
            pad->Buttons |= g_pad_dash_bits();
    }
    return got;
}
#define sceCtrlPeekBufferPositive pad_peek
#endif
