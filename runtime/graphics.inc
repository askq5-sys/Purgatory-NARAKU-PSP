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

/* Left and right edge of strip i in texels and on screen. */
static void sprite_strip(int i, int n, float src_x, float src_w, float dst_x, float dst_w,
                         float *u0, float *u1, float *x0, float *x1)
{
    float a = (float)(i * SPRITE_SLICE_TEXELS);
    float b = i + 1 == n ? src_w : (float)((i + 1) * SPRITE_SLICE_TEXELS);
    *u0 = src_x + a;
    *u1 = src_x + b;
    *x0 = i == 0 ? dst_x : dst_x + a * dst_w / src_w;
    *x1 = i + 1 == n ? dst_x + dst_w : dst_x + b * dst_w / src_w;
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
