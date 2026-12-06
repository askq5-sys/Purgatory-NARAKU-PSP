/* LCD overdrive (Options > LCD overdrive).
 * Part of main.c: included there in order, not a standalone unit.
 *
 * The PSP-1000's screen is slow to change: a moving sprite leaves the old
 * picture showing through it for a frame or two (on screenshots it is
 * solid). Like the overdrive of a desktop monitor, each pixel is pushed a
 * little past its new value by how much it changed since the last frame:
 *     shown = new + k * (new - previous).
 * Pixels that did not change are left as they were. The GE does it in
 * three passes over the screen at the end of a world frame: the new frame
 * is copied to a 16-bit buffer (kept as "previous" for the next frame),
 * k * previous is subtracted from the frame and k * new is added back.
 * Both copies are quantized the same way, so a still pixel comes out
 * exactly as drawn. The two buffers use the free VRAM after the display
 * buffers. */

#define OVERDRIVE_BUF_A 0x110000u            /* 512 x 272 x 2 bytes each */
#define OVERDRIVE_BUF_B 0x154000u
static int g_overdrive_level;                /* 0 off, 1..3 stronger */
static int g_overdrive_current;              /* 0: A is "previous", 1: B */
static unsigned int g_overdrive_frame;       /* world frame of the last copy */
static int g_overdrive_have_previous;

static void overdrive_bind_5650(uint32_t offset)
{
    sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
    sceGuTexImage(0, 512, 512, 512, (void *)(0x04000000u + offset));
}

/* At the end of a world frame, before the HUD. */
static void overdrive_apply(void)
{
    static const unsigned int strength[4] = { 0, 51, 89, 128 };   /* k of 255 */
    uint32_t prev_buf = g_overdrive_current ? OVERDRIVE_BUF_B : OVERDRIVE_BUF_A;
    uint32_t next_buf = g_overdrive_current ? OVERDRIVE_BUF_A : OVERDRIVE_BUF_B;
    int use = g_overdrive_have_previous && g_overdrive_frame + 1 == g_world_render_frames;
    unsigned int k;
    if (g_overdrive_level <= 0 || g_overdrive_level > 3) {
        g_overdrive_have_previous = 0;
        return;
    }
    k = strength[g_overdrive_level];

    /* Copy the new frame to the other buffer: next frame's "previous". */
    sceGuDisable(GU_BLEND);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuDrawBufferList(GU_PSM_5650, (void *)next_buf, 512);
    bind_texture_8888((void *)(0x04000000u | (uintptr_t)g_draw_buffer), BUF_W, 512);
    draw_bound_rect(0, 0, SCREEN_W, SCREEN_H, 0, 0, SCREEN_W, SCREEN_H);
    sceGuDrawBufferList(GU_PSM_8888, g_draw_buffer, BUF_W);
    sceGuEnable(GU_BLEND);

    if (use) {
        uint32_t fix = k | (k << 8) | (k << 16);
        /* frame - k * previous (a pixel that got darker may go below
         * zero here and is lifted again by the next pass) ... */
        overdrive_bind_5650(prev_buf);
        sceGuBlendFunc(GU_REVERSE_SUBTRACT, GU_FIX, GU_FIX, fix, 0xFFFFFF);
        draw_bound_rect(0, 0, SCREEN_W, SCREEN_H, 0, 0, SCREEN_W, SCREEN_H);
        /* ... + k * new. */
        overdrive_bind_5650(next_buf);
        sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, fix, 0xFFFFFF);
        draw_bound_rect(0, 0, SCREEN_W, SCREEN_H, 0, 0, SCREEN_W, SCREEN_H);
    }
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    set_pixel_art_texture_state();
    g_overdrive_current ^= 1;
    g_overdrive_frame = g_world_render_frames;
    g_overdrive_have_previous = 1;
}
