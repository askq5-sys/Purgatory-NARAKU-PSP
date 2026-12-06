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
static int g_move_mode = MOVE_BOTH;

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

/* The stick as d-pad bits. */
static uint32_t pad_stick_dirs(const SceCtrlData *pad)
{
    int dx = (int)pad->Lx - 128, dy = (int)pad->Ly - 128;
    uint32_t dirs = 0;
    if (dx <= -PAD_STICK_DEAD) dirs |= PSP_CTRL_LEFT;
    if (dx >= PAD_STICK_DEAD) dirs |= PSP_CTRL_RIGHT;
    if (dy <= -PAD_STICK_DEAD) dirs |= PSP_CTRL_UP;
    if (dy >= PAD_STICK_DEAD) dirs |= PSP_CTRL_DOWN;
    return dirs;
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
    if (got > 0)
        pad->Buttons = pad_buttons_for(pad->Buttons, pad_stick_dirs(pad), g_move_mode);
    return got;
}
#define sceCtrlPeekBufferPositive pad_peek
#endif
