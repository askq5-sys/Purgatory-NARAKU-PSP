/* Font drawing as it was in 1.7.14, before glyph runs: every glyph
 * refilled and bound the palette and set its own tint state.
 * tests/test_font_runs.py checks that the current code draws every glyph
 * with the same GU state. */
static void ref_bind_font_page_color(int page, int r, int g, int b)
{
    int i;
    if (page < 0 || page >= g_font.page_count || !g_font.pages[page]) return;
    for (i = 0; i < 256; ++i)
        g_font.clut[i] = ((uint32_t)i << 24) |
                         ((uint32_t)(b & 255) << 16) |
                         ((uint32_t)(g & 255) << 8) |
                         (uint32_t)(r & 255);
    /* Recolouring the CLUT happens in cached CPU memory.  Flush it before
     * handing the palette to the GU; otherwise the PSP can keep using the
     * previous white palette and \\c[n] escapes look uncoloured. */
    sceKernelDcacheWritebackRange(g_font.clut, sizeof(g_font.clut));
    sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
    sceGuClutLoad(32, g_font.clut);
    sceGuTexMode(GU_PSM_T8, 0, 0, GU_FALSE);
    sceGuTexImage(0, FONT_TEX_W, FONT_TEX_H, FONT_TEX_W, g_font.pages[page]);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
}

static float ref_draw_glyph_cp_color(uint32_t cp, float x, float y, int r, int g, int b)
{
    const uint8_t *rec = font_find_glyph(cp);
    int page;
    int slot;
    int sx;
    int sy;
    int adv;

    if (!rec) rec = font_find_glyph((uint32_t)'?');
    if (!rec) return 7.5f;

    page = (int)rec[4];
    slot = (int)read_u16_le(rec + 5);
    adv = (int)rec[7];
    sx = (slot % FONT_COLS) * FONT_CELL_W;
    sy = (slot / FONT_COLS) * FONT_CELL_H;

    /* Keep the indexed font palette white/alpha-only and tint the glyph with
     * a vertex colour.  Re-loading a recoloured CLUT for every character was
     * unreliable on real PSP/GU and PPSSPP: \c[n] escapes parsed correctly,
     * but the cached white palette could still win.  Vertex modulation is the
     * same colour path used by the rest of the renderer and is deterministic. */
    ref_bind_font_page_color(page, 255, 255, 255);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    draw_bound_rect_color(
        (float)sx, (float)sy, (float)adv, (float)FONT_CELL_H,
        x, y + 3.5f, adv * 0.75f, FONT_CELL_H * 0.75f,
        0xFF000000u | ((uint32_t)(b & 255) << 16) |
        ((uint32_t)(g & 255) << 8) | (uint32_t)(r & 255)
    );
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    return adv * 0.75f;
}

static void ref_draw_utf8_wrapped(
    const char *text, size_t len,
    float start_x, float start_y, float max_x, int max_lines)
{
    const char *p = text;
    const char *end = text + len;
    float x = start_x;
    float y = start_y;
    int line = 0;
    int color_index = 0;
    int in_word = 0;

    while (p < end && line < max_lines) {
        const char *before = p;
        uint32_t cp;
        const uint8_t *rec;
        float adv;
        int parsed_color;

        parsed_color = color_index;
        if (parse_text_color_escape(&p, end, &parsed_color)) {
            color_index = parsed_color;
            continue;
        }

        cp = utf8_next_cp(&p, end);
        if (latin_word_cp(cp) && !in_word) {
            float width = latin_word_width(before, end) * 0.75f;
            if (width <= max_x - start_x && x + width > max_x && x > start_x) {
                x = start_x; y += 25; ++line;
                if (line >= max_lines) break;
            }
        }
        in_word = latin_word_cp(cp);
        if (cp == '\r') continue;
        if (cp == '\n') {
            x = start_x;
            y += 25.0f;
            line++;
            continue;
        }

        rec = font_find_glyph(cp);
        if (!rec) rec = font_find_glyph((uint32_t)'?');
        adv = (rec ? (int)rec[7] : 10) * 0.75f;

        if (x + adv > max_x && x > start_x) {
            x = start_x;
            y += 25.0f;
            line++;
            if (line >= max_lines) break;
        }

        if (cp == ' ') {
            x += adv;
        } else {
            const uint8_t *rgb = g_text_palette[color_index];
            x += (float)ref_draw_glyph_cp_color(cp, x, y, rgb[0], rgb[1], rgb[2]);
        }

        if (p == before) break;
    }
}

static void ref_draw_choice_text(int index, float x, float y)
{
    const char *p = g_choice_labels[index], *end = p + g_choice_lengths[index];
    int color = 0;
    while (p < end) {
        const uint8_t *rec;
        int slot, adv;
        uint32_t tint;
        if (parse_text_color_escape(&p, end, &color)) continue;
        rec = font_find_glyph(utf8_next_cp(&p, end));
        if (!rec) rec = font_find_glyph('?');
        if (!rec) continue;
        slot = read_u16_le(rec + 5); adv = rec[7];
        ref_bind_font_page_color(rec[4], 255, 255, 255);
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        tint = 0xff000000u | g_text_palette[color][0] |
            (g_text_palette[color][1] << 8) | (g_text_palette[color][2] << 16);
        draw_bound_rect_color((slot % FONT_COLS) * FONT_CELL_W,
            (slot / FONT_COLS) * FONT_CELL_H, adv, FONT_CELL_H,
            x, y, adv * 0.55f, FONT_CELL_H * 0.55f, tint);
        x += (int)(adv * 0.55f);
    }
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
}

static void ref_ui_inventory_name(const char *text, size_t len, float x, float y, float width)
{
    const char *p = text, *end = text + len;
    int total = 0, color = 0;
    float scale;
    while (p < end) {
        const uint8_t *rec;
        if (parse_text_color_escape(&p, end, &color)) continue;
        rec = font_find_glyph(utf8_next_cp(&p, end));
        if (rec) total += rec[7];
    }
    scale = 0.75f;
    if (total > 0 && total * scale > width) scale = width / total;
    /* y is the row top: center the complete scaled glyph cell vertically. */
    y += (32.0f - FONT_CELL_H * scale) * 0.5f;
    p = text; color = 0;
    while (p < end) {
        const uint8_t *rec;
        int slot, adv;
        uint32_t tint;
        if (parse_text_color_escape(&p, end, &color)) continue;
        rec = font_find_glyph(utf8_next_cp(&p, end));
        if (!rec) rec = font_find_glyph('?');
        if (!rec) continue;
        slot = read_u16_le(rec + 5); adv = rec[7];
        ref_bind_font_page_color(rec[4], 255, 255, 255);
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        tint = 0xff000000u | g_text_palette[color][0] |
            (g_text_palette[color][1] << 8) | (g_text_palette[color][2] << 16);
        draw_bound_rect_color((slot % FONT_COLS) * FONT_CELL_W,
            (slot / FONT_COLS) * FONT_CELL_H, adv, FONT_CELL_H,
            x, y, adv * scale, FONT_CELL_H * scale, tint);
        x += adv * scale;
    }
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
}
