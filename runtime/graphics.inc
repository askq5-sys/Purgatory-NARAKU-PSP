/* GU setup, texture binding and drawing primitives.
 * Part of main.c: included there in order, not a standalone unit. */

/* ------------------------------------------------------------------------- */
/* Graphics                                                                  */
/* ------------------------------------------------------------------------- */

static void init_gu(void)
{
    sceGuInit();
    sceGuStart(GU_DIRECT, gu_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_W);
    sceGuDispBuffer(SCREEN_W, SCREEN_H, (void *)0x88000, BUF_W);
    sceGuOffset(2048 - SCREEN_W / 2, 2048 - SCREEN_H / 2);
    sceGuViewport(2048, 2048, SCREEN_W, SCREEN_H);
    sceGuScissor(0, 0, SCREEN_W, SCREEN_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuClearColor(0xFF000000);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

#ifdef NARAKU_SWIZZLE_TEXTURES
#define TEXTURE_SWIZZLE_FLAG(texture) (texture_is_swizzled(texture) ? GU_TRUE : GU_FALSE)
#else
#define TEXTURE_SWIZZLE_FLAG(texture) GU_FALSE
#endif

static void bind_texture_8888(void *texture, int width, int height)
{
    sceGuTexMode(GU_PSM_8888, 0, 0, TEXTURE_SWIZZLE_FLAG(texture));
    sceGuTexImage(0, width, height, width, texture);
}

/* Pixel-art/world textures must never inherit filtering/wrap state from a
 * previously drawn layer.  PSP GU state persists across draw calls AND across
 * display lists, so the LINEAR filter used by Fog A1/detail pictures could
 * leak into the first map/player draw of the next frame.  On atlas sprites
 * that produces a one-frame dark/light halo around every opaque edge -- most
 * visible exactly when a message box is dismissed before the next one opens. */
static void set_pixel_art_texture_state(void)
{
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuColor(0xFFFFFFFF);
}

/* Wide textured sprites go to the GE as strips SPRITE_SLICE_TEXELS texels
 * wide. The GE texture cache holds a few small blocks of the texture; one
 * sprite across the whole screen makes it fetch every row again for each
 * scanline, which on a real PSP made one full-screen picture cost about
 * 40 ms per frame (PPSSPP does not show this). Strips keep each fetch inside
 * a narrow column. The strips meet exactly and interpolate the same
 * coordinates, so the picture is unchanged; narrow sprites (tiles,
 * characters, glyphs) are sent as one sprite as before. */
#define SPRITE_SLICE_TEXELS 32
#define SPRITE_SLICE_MIN 64.0f

static int sprite_strip_count(float src_w, float dst_w)
{
    if (!(src_w > SPRITE_SLICE_MIN) || !(dst_w > 0.0f)) return 1;
    return (int)((src_w + (float)(SPRITE_SLICE_TEXELS - 1)) / (float)SPRITE_SLICE_TEXELS);
}

/* Where the strip boundary after texel t lies: on a scaled sprite it is
 * moved to the nearest whole pixel (and its texel with it), since strips
 * meeting inside a pixel left a faint line there with linear filtering. */
static void sprite_strip_edge(float t, float src_x, float src_w, float dst_x, float dst_w,
                              float *u, float *x)
{
    float xe = dst_x + t * dst_w / src_w;
    if (dst_w != src_w && dst_w * 4.0f >= src_w) {
        xe = floorf(xe + 0.5f);
        *u = src_x + (xe - dst_x) * src_w / dst_w;
    } else *u = src_x + t;
    *x = xe;
}

/* Left and right edge of strip i in texels and on screen. */
static void sprite_strip(int i, int n, float src_x, float src_w, float dst_x, float dst_w,
                         float *u0, float *u1, float *x0, float *x1)
{
    if (i == 0) { *u0 = src_x; *x0 = dst_x; }
    else sprite_strip_edge((float)(i * SPRITE_SLICE_TEXELS), src_x, src_w, dst_x, dst_w, u0, x0);
    if (i + 1 == n) { *u1 = src_x + src_w; *x1 = dst_x + dst_w; }
    else sprite_strip_edge((float)((i + 1) * SPRITE_SLICE_TEXELS), src_x, src_w, dst_x, dst_w, u1, x1);
}

static void draw_bound_rect(
    float src_x, float src_y, float src_w, float src_h,
    float dst_x, float dst_y, float dst_w, float dst_h)
{
    int i, n = sprite_strip_count(src_w, dst_w);
    TextureVertex *v = (TextureVertex *)sceGuGetMemory((size_t)n * 2u * sizeof(TextureVertex));
    for (i = 0; i < n; ++i) {
        float u0, u1, x0, x1;
        sprite_strip(i, n, src_x, src_w, dst_x, dst_w, &u0, &u1, &x0, &x1);
        v[2 * i].u = u0;
        v[2 * i].v = src_y;
        v[2 * i].x = x0;
        v[2 * i].y = dst_y;
        v[2 * i].z = 0.0f;

        v[2 * i + 1].u = u1;
        v[2 * i + 1].v = src_y + src_h;
        v[2 * i + 1].x = x1;
        v[2 * i + 1].y = dst_y + dst_h;
        v[2 * i + 1].z = 0.0f;
    }

    sceGuDrawArray(
        GU_SPRITES,
        GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        2 * n, NULL, v
    );
}

#ifdef NARAKU_HALF_TILES
/* Find which texel of each 2x2 block the GE samples when a sprite is drawn
 * at half size with nearest filtering, as map tiles are. A 8x8 texture whose
 * texels encode their own x and y is drawn into 4x4 pixels of the (not yet
 * shown) draw buffer and read back. Any unexpected answer leaves the phase at
 * -1, and maps then keep full-size atlases. Runs once after init_gu. */
static void ge_probe_half_phase(void)
{
    static uint32_t __attribute__((aligned(16))) probe[8 * 8];
    volatile uint32_t *fb;
    uint32_t p00, p11;
    int x, y, px, py;
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 8; ++x)
            probe[y * 8 + x] = 0xFF000000u | ((uint32_t)(y * 16 + 1) << 8) | (uint32_t)(x * 16 + 1);
    sceKernelDcacheWritebackRange(probe, sizeof(probe));
    sceGuStart(GU_DIRECT, gu_list);
    sceGuDisable(GU_BLEND);
    set_pixel_art_texture_state();
    bind_texture_8888(probe, 8, 8);
    sceGuTexFlush();
    draw_bound_rect(0.0f, 0.0f, 8.0f, 8.0f, 0.0f, 0.0f, 4.0f, 4.0f);
    sceGuEnable(GU_BLEND);
    sceGuFinish();
    sceGuSync(0, 0);
    fb = (volatile uint32_t *)(0x44000000u | (uintptr_t)g_draw_buffer);
    p00 = fb[0];
    p11 = fb[BUF_W + 1];
    px = (int)(p00 & 0xFF) - 1;
    py = (int)((p00 >> 8) & 0xFF) - 1;
    if ((px == 0 || px == 16) && (py == 0 || py == 16) &&
        (int)(p11 & 0xFF) - 1 == px + 32 && (int)((p11 >> 8) & 0xFF) - 1 == py + 32) {
        g_tile_half_phase_x = px / 16;
        g_tile_half_phase_y = py / 16;
    }
    DIAG_LOG("half tiles: GE samples texel phase x %d y %d (probe %08x %08x)",
             g_tile_half_phase_x, g_tile_half_phase_y, (unsigned)p00, (unsigned)p11);
}
#endif

static void draw_bound_rect_color(
    float src_x, float src_y, float src_w, float src_h,
    float dst_x, float dst_y, float dst_w, float dst_h,
    uint32_t color)
{
    int i, n = sprite_strip_count(src_w, dst_w);
    TextureColorVertex *v =
        (TextureColorVertex *)sceGuGetMemory((size_t)n * 2u * sizeof(TextureColorVertex));
    for (i = 0; i < n; ++i) {
        float u0, u1, x0, x1;
        sprite_strip(i, n, src_x, src_w, dst_x, dst_w, &u0, &u1, &x0, &x1);
        v[2 * i].u = u0;
        v[2 * i].v = src_y;
        v[2 * i].color = color;
        v[2 * i].x = x0;
        v[2 * i].y = dst_y;
        v[2 * i].z = 0.0f;

        v[2 * i + 1].u = u1;
        v[2 * i + 1].v = src_y + src_h;
        v[2 * i + 1].color = color;
        v[2 * i + 1].x = x1;
        v[2 * i + 1].y = dst_y + dst_h;
        v[2 * i + 1].z = 0.0f;
    }

    sceGuDrawArray(
        GU_SPRITES,
        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        2 * n, NULL, v
    );
}

static void draw_texture_alpha(
    void *texture, int tex_w, int tex_h,
    float src_w, float src_h,
    float x, float y, float w, float h, int alpha)
{
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;

    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    bind_texture_8888(texture, tex_w, tex_h);

    draw_bound_rect_color(0.0f, 0.0f, src_w, src_h, x, y, w, h,
                          ((uint32_t)alpha << 24) | 0x00FFFFFFu);

    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
}

/* A rectangle shaded from one colour at the top to another at the bottom
 * (MZ gradientFillRect, vertical). */
static void draw_vertical_gradient_rect(float x, float y, float w, float h,
                                        uint32_t top, uint32_t bottom)
{
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(4 * sizeof(ColorVertex));
    sceGuDisable(GU_TEXTURE_2D);
    sceGuShadeModel(GU_SMOOTH);
    v[0].color = top;    v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
    v[1].color = top;    v[1].x = x + w; v[1].y = y;     v[1].z = 0.0f;
    v[2].color = bottom; v[2].x = x;     v[2].y = y + h; v[2].z = 0.0f;
    v[3].color = bottom; v[3].x = x + w; v[3].y = y + h; v[3].z = 0.0f;
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

static void draw_solid_rect(float x, float y, float w, float h, int r, int g, int b, int a)
{
    sceGuDisable(GU_TEXTURE_2D);
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(2 * sizeof(ColorVertex));
    uint32_t color = GU_RGBA(r, g, b, a);

    v[0].color = color;
    v[0].x = x;
    v[0].y = y;
    v[0].z = 0.0f;

    v[1].color = color;
    v[1].x = x + w;
    v[1].y = y + h;
    v[1].z = 0.0f;

    sceGuDrawArray(
        GU_SPRITES,
        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        2, NULL, v
    );
    sceGuEnable(GU_TEXTURE_2D);
}
