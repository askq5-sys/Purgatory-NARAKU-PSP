/* Title, item, options and save/load menus.
 * Part of main.c: included there in order, not a standalone unit. */

/* ------------------------------------------------------------------------- */
/* Native PSP UI: original NARAKU menu/save/options bridge                  */
/* ------------------------------------------------------------------------- */


enum {
    UI_L_ITEMS = 0,
    UI_L_KEY_ITEMS = 1,
    UI_L_SAVE_PROMPT = 2,
    UI_L_LOAD_PROMPT = 3,
    UI_L_FILE = 4,
    UI_L_SETTINGS = 5,
    UI_L_NEW_GAME = 11,
    UI_L_CONTINUE = 12,
    UI_L_ALWAYS_DASH = 13,
    UI_L_BGM_VOLUME = 14,
    UI_L_SE_VOLUME = 15,
    UI_L_LANGUAGE = 17,
    UI_L_ON = 18,
    UI_L_OFF = 19,
    UI_L_EMPTY = 20,
    UI_L_OPTIONS_TITLE = 22,
    UI_L_SHUTDOWN = 24
};

static int init_ui_data(void)
{
    uint32_t item_off, label_off, blob_off;
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.data = (uint8_t *)load_whole_file(UI_DATA_PATH, &g_ui.size);
    if (!g_ui.data || g_ui.size < UI_HEADER_BYTES) return 0;
    if (memcmp(g_ui.data, "NU60", 4) != 0) return 0;
    g_ui.item_count = (int)read_u16_le(g_ui.data + 4);
    g_ui.label_count = (int)read_u16_le(g_ui.data + 6);
    item_off = read_u32_le(g_ui.data + 8);
    label_off = read_u32_le(g_ui.data + 12);
    blob_off = read_u32_le(g_ui.data + 16);
    if (g_ui.item_count < 1 || g_ui.item_count > MAX_ITEMS ||
        g_ui.label_count < 1 || g_ui.label_count > 128) return 0;
    if (item_off > g_ui.size || label_off > g_ui.size || blob_off > g_ui.size) return 0;
    if ((size_t)item_off + (size_t)g_ui.item_count * UI_ITEM_REC_BYTES > g_ui.size) return 0;
    if ((size_t)label_off + (size_t)g_ui.label_count * 4u > g_ui.size) return 0;
    g_ui.item_table = g_ui.data + item_off;
    g_ui.label_table = g_ui.data + label_off;
    g_ui.blob = g_ui.data + blob_off;
    g_ui.blob_size = g_ui.size - blob_off;
    g_ui.iconset = load_exact_file(UI_ICONSET_PATH, UI_ICONSET_BYTES);
    if (!g_ui.iconset) return 0;
    return 1;
}

static int ui_label_text(int id, int lang, const char **text, size_t *len)
{
    uint32_t off;
    const uint8_t *p;
    uint16_t lens[4];
    int i;
    if (!g_ui.data || id < 0 || id >= g_ui.label_count || lang < 0 || lang > 4) return 0;
    off = read_u32_le(g_ui.label_table + id * 4);
    if (off + 8u > g_ui.blob_size) return 0;
    p = g_ui.blob + off;
    for (i = 0; i < 4; ++i) lens[i] = read_u16_le(p + i * 2);
    p += 8;
    for (i = 0; i < 4; ++i) {
        if ((size_t)(p - g_ui.blob) + lens[i] > g_ui.blob_size) return 0;
        if (i == vm_text_language(lang)) {
            if (text) *text = (const char *)p;
            if (len) *len = lens[i];
            if(lang==4 && text && len)russian_lookup(text,len);
            return 1;
        }
        p += lens[i];
    }
    return 0;
}

static int ui_item_text(
    int item_id, int lang,
    const char **name, size_t *name_len,
    const char **desc, size_t *desc_len,
    int *icon, int *itype, int *occasion)
{
    const uint8_t *rec;
    uint32_t off, size;
    const uint8_t *p;
    uint16_t lens[8];
    int i;
    if (!g_ui.data || item_id < 0 || item_id >= g_ui.item_count || lang < 0 || lang > 4) return 0;
    rec = g_ui.item_table + item_id * UI_ITEM_REC_BYTES;
    off = read_u32_le(rec + 4);
    size = read_u32_le(rec + 8);
    if (!size || off + size > g_ui.blob_size || size < 16) return 0;
    if (icon) *icon = (int)read_u16_le(rec + 0);
    if (itype) *itype = (int)rec[2];
    if (occasion) *occasion = (int)rec[3];
    p = g_ui.blob + off;
    for (i = 0; i < 8; ++i) lens[i] = read_u16_le(p + i * 2);
    p += 16;
    for (i = 0; i < 4; ++i) {
        size_t nl = lens[i * 2 + 0];
        size_t dl = lens[i * 2 + 1];
        if ((size_t)(p - (g_ui.blob + off)) + nl + dl > size) return 0;
        if (i == vm_text_language(lang)) {
            if (name) *name = (const char *)p;
            if (name_len) *name_len = nl;
            if (desc) *desc = (const char *)(p + nl);
            if (desc_len) *desc_len = dl;
            if(lang==4) {
                if(name && name_len)russian_lookup(name,name_len);
                if(desc && desc_len)russian_lookup(desc,desc_len);
            }
            return 1;
        }
        p += nl + dl;
    }
    return 0;
}

static void ui_draw_label(int id, float x, float y, float max_x, int lines)
{
    const char *text = NULL;
    size_t len = 0;
    if (ui_label_text(id, g_language, &text, &len))
        draw_utf8_wrapped(text, len, x, y, max_x, lines);
}

static void ui_frame_begin(void)
{
    sceGuStart(GU_DIRECT, gu_list);
    sceGuClearColor(0xFF000000);
    sceGuClear(GU_COLOR_BUFFER_BIT);
}

static void ui_frame_end(void)
{
    leds_menu_frame_done();
    perf_hud_draw();
    sceGuFinish();
    PERF_GE_SYNC();
    perf_frame_done(0);
    sceDisplayWaitVblankStart();
    perf_after_vblank();
    g_draw_buffer = sceGuSwapBuffers();
    diag_shot_poll();
}

static void ui_panel(float x, float y, float w, float h)
{
    int alpha = WINDOW_OPACITY;
    if (alpha < 64) alpha = 64;
    if (alpha > 255) alpha = 255;
    draw_solid_rect(x, y, w, h, 8, 8, 12, alpha);
    draw_solid_rect(x + 2, y + 2, w - 4, 1, 210, 210, 220, 210);
}

#include "inventory.inc"

/* Settings values share one right edge in every language. */
static void ui_draw_settings_value(const char *text, size_t len, float y)
{
    const char *p=text,*end=text+len;
    float width=0;
    int color=0;
    while(p<end) {
        const uint8_t *rec;
        if(parse_text_color_escape(&p,end,&color))continue;
        rec=font_find_glyph(utf8_next_cp(&p,end));
        if(!rec)rec=font_find_glyph('?');
        width+=(rec?rec[7]:10)*0.75f;
    }
    draw_utf8_wrapped(text,len,444.0f-width,y,444.0f,1);
}

static void ui_draw_value_number(int value, float y)
{
    char buf[32];
    snprintf(buf,sizeof(buf),"%d",value);
    ui_draw_settings_value(buf,strlen(buf),y);
}

/* Save-deletion UI follows the same language order as the game. */
static const char *save_delete_label(int id)
{
    static const char *text[5][7]={
        {"Delete save files","Delete all save files?","Language and settings will be kept.","Cancel","Delete","Save files deleted.","Some save files could not be deleted."},
        {"セーブデータを消去","すべてのセーブデータを消去しますか？","言語と設定は保持されます。","キャンセル","消去","セーブデータを消去しました。","一部のセーブデータを消去できませんでした。"},
        {"清空存档","清空所有存档？","语言和设置将保留。","取消","清空","存档已清空。","部分存档无法清空。"},
        {"清空存檔","清空所有存檔？","語言和設定將保留。","取消","清空","存檔已清空。","部分存檔無法清空。"},
        {"Удалить сохранения","Удалить все сохранения?","Язык и настройки сохранятся.","Отмена","Удалить","Сохранения удалены.","Не удалось удалить часть сохранений."}
    };
    int lang=g_language>=0 && g_language<5?g_language:0;
    return text[lang][id>=0 && id<7?id:0];
}

/* One slot's save: asked before it is deleted (Triangle in the save and
 * load lists) or written over. %d is the slot. Only glyphs the game's font
 * has are used. */
static const char *slot_confirm_label(int id)
{
    static const char *text[5][4]={
        {"Delete file %d?","Overwrite file %d?","Delete","Overwrite"},
        {"スロット%dのセーブデータを消去しますか？","スロット%dに上書きしますか？","消去","上書き"},
        {"清空存档%d？","覆写存档%d？","清空","覆写"},
        {"清空存檔%d？","覆寫存檔%d？","清空","覆寫"},
        {"Удалить сохранение в слоте %d?","Перезаписать сохранение в слоте %d?","Удалить","Перезаписать"}
    };
    int lang=g_language>=0 && g_language<5?g_language:0;
    return text[lang][id>=0 && id<4?id:0];
}

static int ui_delete_save_files(void)
{
    char path[192];int slot,failed=0;
    if(game_remove(PROGRESS_PATH)!=0 && errno!=ENOENT)failed=1;
    slot_meta_forget(0);
    for(slot=1;slot<=SAVE_SLOT_COUNT;++slot) {
        save_slot_path(slot,path,sizeof(path));
        if(game_remove(path)!=0 && errno!=ENOENT)failed=1;
    }
    return !failed;
}

static int ui_cursor_blink_alpha(unsigned int frame, int microfarads);

/* Width of a line of UI text as draw_utf8_wrapped sets it. */
static float ui_text_width(const char *text)
{
    const char *p=text,*end=text+strlen(text);
    float width=0;int color=0;
    while(p<end) {
        const uint8_t *rec;
        if(parse_text_color_escape(&p,end,&color))continue;
        rec=font_find_glyph(utf8_next_cp(&p,end));
        if(!rec)rec=font_find_glyph('?');
        width+=(rec?rec[7]:10)*0.75f;
    }
    return width;
}

/* A button of the dialog: its label centred in the cell, the cell lit
 * (blinking) when chosen. */
static void ui_dialog_button(const char *label, float x, float y, float w, float h, int lit_alpha)
{
    if(lit_alpha>0)draw_solid_rect(x,y,w,h,160,0,0,lit_alpha);
    draw_utf8_wrapped(label,strlen(label),x+(w-ui_text_width(label))*0.5f,y+(h-25.0f)*0.5f,x+w,1);
}

static void ui_confirm_delete_saves(void)
{
    SceCtrlData pad;uint32_t prev;int yes=0,done=0,result=0,lit=0;
    unsigned int blink=0,shown=0;
    sceCtrlPeekBufferPositive(&pad,1);prev=pad.Buttons;
    while(!done) {
        /* Cancel blinks slowly (1500 uF), Delete fast (500 uF), each
         * starting from dark when the cursor moves onto it. */
        int alpha;
        if(yes!=lit){lit=yes;blink=0;}
        alpha=ui_cursor_blink_alpha(++blink,yes?500:1500);
        ui_frame_begin();ui_panel(30,70,420,130);
        draw_utf8_wrapped(save_delete_label(1),strlen(save_delete_label(1)),48,88,430,1);
        draw_utf8_wrapped(save_delete_label(2),strlen(save_delete_label(2)),48,118,430,1);
        ui_dialog_button(save_delete_label(3),48,151,170,25,yes?0:alpha);
        ui_dialog_button(save_delete_label(4),262,151,170,25,yes?alpha:0);
        ui_frame_end();sceCtrlPeekBufferPositive(&pad,1);
        uint32_t pressed=pad.Buttons&~prev;
        if(pressed&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT)){yes=!yes;play_se_async(SE_UI_CURSOR_PATH);}
        if(pressed&ui_cancel_mask())return;
        if(pressed&ui_ok_mask()) {
            if(!yes)return;
            result=ui_delete_save_files();done=1;
        }
        prev=pad.Buttons;
    }
    /* The result shows for two seconds (or until a button), then goes out
     * like a CRT television switched off: the picture folds into a bright
     * line, the line shrinks to a dot, the dot fades. */
    for(shown=0;shown<120;++shown) {
        ui_frame_begin();ui_panel(30,90,420,80);
        const char *text=save_delete_label(result?5:6);
        draw_utf8_wrapped(text,strlen(text),48,112,430,2);
        ui_frame_end();sceCtrlPeekBufferPositive(&pad,1);
        uint32_t pressed=pad.Buttons&~prev;prev=pad.Buttons;
        if(pressed&(ui_ok_mask()|ui_cancel_mask()))break;
    }
    {
        const float cx=240.0f,cy=130.0f;
        int f;
        for(f=0;f<30;++f) {
            ui_frame_begin();
            if(f<10) {                       /* fold to a line */
                float k=1.0f-(float)(f+1)/10.0f, h=80.0f*k*k+2.0f;
                draw_solid_rect(30,cy-h*0.5f,420,h,230,230,230,(int)(90+150*(1.0f-k)));
            } else if(f<20) {                /* line to a dot */
                float k=1.0f-(float)(f-9)/10.0f, w=420.0f*k*k+4.0f;
                draw_solid_rect(cx-w*0.5f,cy-1.0f,w,2.0f,255,255,255,255);
            } else {                         /* the dot fades */
                int a=255-(f-19)*25; if(a<0)a=0;
                draw_solid_rect(cx-2.0f,cy-2.0f,4.0f,4.0f,255,255,255,a);
            }
            ui_frame_end();
        }
    }
}

/* Options > Controls. Only characters the game's font already has are
 * used (the font holds the glyphs of the game's own text). */
static const char *controls_label(int id)
{
    static const char *text[5][9] = {
        {"Controls", "Confirm", "Cancel / Menu", "Dash", "Reset to defaults",
         "Movement", "D-pad + stick", "D-pad", "Stick"},
        {"ボタン設定", "決定", "キャンセル・メニュー", "ダッシュ", "初期設定に戻す",
         "移動", "十字キー + スティック", "十字キー", "スティック"},
        {"控制设置", "确定", "取消/菜单", "奔跑", "恢复默认",
         "移动", "十字 + 摇杆", "十字", "摇杆"},
        {"按鍵設定", "確定", "取消/選單", "奔跑", "恢復預設",
         "移動", "十字鍵 + 搖桿", "十字鍵", "搖桿"},
        {"Управление", "Подтвердить", "Отмена / Меню", "Бег", "Сбросить",
         "Движение", "Крестовина + стик", "Крестовина", "Стик"}
    };
    int lang = g_language >= 0 && g_language < 5 ? g_language : 0;
    return text[lang][id >= 0 && id < 9 ? id : 0];
}

static void ui_line(float x0, float y0, float x1, float y1, uint32_t color)
{
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(2 * sizeof(ColorVertex));
    v[0].color = color; v[0].x = x0; v[0].y = y0; v[0].z = 0.0f;
    v[1].color = color; v[1].x = x1; v[1].y = y1; v[1].z = 0.0f;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

/* A PSP button, right-aligned to the settings value column at row y: the
 * four face buttons as their coloured symbols (the font has no ○ △ □),
 * the others by name. alpha 0..255 makes it blink while a new button is
 * awaited. */
static void ui_draw_button_at(int button, float cx, float y, int alpha)
{
    const float cy = y + 11.0f, r = 7.0f;
    int i;
    switch (button) {
    case BUTTON_CROSS: {
        uint32_t c = GU_RGBA(120, 160, 255, alpha);
        ui_line(cx - r, cy - r, cx + r + 1, cy + r + 1, c);
        ui_line(cx - r + 1, cy - r, cx + r + 2, cy + r + 1, c);
        ui_line(cx + r, cy - r, cx - r - 1, cy + r + 1, c);
        ui_line(cx + r + 1, cy - r, cx - r, cy + r + 1, c);
        break;
    }
    case BUTTON_CIRCLE: {
        uint32_t c = GU_RGBA(255, 90, 100, alpha);
        for (i = 0; i < 24; ++i) {
            float a0 = i * 6.2831853f / 24, a1 = (i + 1) * 6.2831853f / 24;
            ui_line(cx + r * cosf(a0), cy + r * sinf(a0), cx + r * cosf(a1), cy + r * sinf(a1), c);
            ui_line(cx + (r - 1) * cosf(a0), cy + (r - 1) * sinf(a0),
                    cx + (r - 1) * cosf(a1), cy + (r - 1) * sinf(a1), c);
        }
        break;
    }
    case BUTTON_TRIANGLE: {
        uint32_t c = GU_RGBA(80, 220, 150, alpha);
        for (i = 0; i < 2; ++i) {
            float t = cy - r + i, b = cy + r - 1 - i, w = r - i;
            ui_line(cx, t, cx - w, b, c);
            ui_line(cx - w, b, cx + w, b, c);
            ui_line(cx + w, b, cx, t, c);
        }
        break;
    }
    case BUTTON_SQUARE: {
        uint32_t c = GU_RGBA(255, 140, 220, alpha);
        for (i = 0; i < 2; ++i) {
            float a = r - 1 - i;
            ui_line(cx - a, cy - a, cx + a, cy - a, c);
            ui_line(cx + a, cy - a, cx + a, cy + a, c);
            ui_line(cx + a, cy + a, cx - a, cy + a, c);
            ui_line(cx - a, cy + a, cx - a, cy - a, c);
        }
        break;
    }
    case BUTTON_STICK_UP: case BUTTON_STICK_RIGHT: case BUTTON_STICK_DOWN: case BUTTON_STICK_LEFT: {
        /* The stick: a ring with the knob pushed toward the direction. */
        static const float ox[4] = {0, 1, 0, -1}, oy[4] = {-1, 0, 1, 0};
        int d = button - BUTTON_STICK_UP;
        uint32_t c = GU_RGBA(230, 230, 235, alpha);
        for (i = 0; i < 24; ++i) {
            float a0 = i * 6.2831853f / 24, a1 = (i + 1) * 6.2831853f / 24;
            ui_line(cx + r * cosf(a0), cy + r * sinf(a0), cx + r * cosf(a1), cy + r * sinf(a1), c);
        }
        draw_solid_rect(cx + ox[d] * 4.0f - 2.0f, cy + oy[d] * 4.0f - 2.0f, 5.0f, 5.0f, 230, 230, 235, alpha);
        break;
    }
    case BUTTON_DPAD_UP: case BUTTON_DPAD_RIGHT: case BUTTON_DPAD_DOWN: case BUTTON_DPAD_LEFT: {
        /* The d-pad: a cross outline with the pressed arm filled. */
        static const float ox[4] = {0, 1, 0, -1}, oy[4] = {-1, 0, 1, 0};
        int d = button - BUTTON_DPAD_UP;
        uint32_t c = GU_RGBA(230, 230, 235, alpha);
        const float a = 2.5f, b = r;
        ui_line(cx - a, cy - b, cx + a, cy - b, c); ui_line(cx + a, cy - b, cx + a, cy - a, c);
        ui_line(cx + a, cy - a, cx + b, cy - a, c); ui_line(cx + b, cy - a, cx + b, cy + a, c);
        ui_line(cx + b, cy + a, cx + a, cy + a, c); ui_line(cx + a, cy + a, cx + a, cy + b, c);
        ui_line(cx + a, cy + b, cx - a, cy + b, c); ui_line(cx - a, cy + b, cx - a, cy + a, c);
        ui_line(cx - a, cy + a, cx - b, cy + a, c); ui_line(cx - b, cy + a, cx - b, cy - a, c);
        ui_line(cx - b, cy - a, cx - a, cy - a, c); ui_line(cx - a, cy - a, cx - a, cy - b, c);
        draw_solid_rect(cx + ox[d] * 4.5f - 2.0f, cy + oy[d] * 4.5f - 2.0f, 5.0f, 5.0f, 230, 230, 235, alpha);
        break;
    }
    default: {
        static const char *names[BUTTON_COUNT] = {"", "", "", "", "L", "R", "SELECT", "START"};
        const char *name = names[button >= 0 && button < BUTTON_COUNT ? button : 0];
        const char *p = name;
        float width = 0.0f;
        while (*p) {
            const uint8_t *rec = font_find_glyph((uint8_t)*p++);
            width += (rec ? rec[7] : 10) * 0.75f;
        }
        /* Centred on the symbols' column (L, R); a long name (SELECT)
         * still ends where it did. */
        float x = cx - width * 0.5f;
        if (x > cx + 10.0f - width) x = cx + 10.0f - width;
        g_ui_text_alpha = alpha;
        ui_inventory_name(name, strlen(name), x, y - 5.0f, width + 1.0f);
        g_ui_text_alpha = 255;
        break;
    }
    }
}

static void ui_draw_button(int button, float y, int alpha)
{
    ui_draw_button_at(button, 434.0f, y, alpha);
}

/* The hint line at the bottom of a settings screen: the Confirm and the
 * Cancel buttons (as the player mapped them) with what they do here. */
/* The hints with one more button after them (extra_label NULL: none). */
static void ui_draw_button_hints_with(float y, int extra_button, const char *extra_label)
{
    static const char *choose[5] = {"Select", "決定", "确定", "確定", "Выбрать"};
    static const char *back[5] = {"Back", "戻る", "返回", "返回", "Назад"};
    int lang = g_language >= 0 && g_language < 5 ? g_language : 0;
    float x = 40.0f;
    int k;
    for (k = 0; k < (extra_label ? 3 : 2); ++k) {
        int button = k == 2 ? extra_button : g_button_map[k ? ACTION_CANCEL : ACTION_CONFIRM];
        const char *label = k == 2 ? extra_label : k ? back[lang] : choose[lang];
        float w = ui_text_width(label);
        ui_draw_button_at(button, x + 7.0f, y, 230);
        g_ui_text_alpha = 200;
        draw_utf8_wrapped(label, strlen(label), x + 20.0f, y, x + 22.0f + w, 1);
        g_ui_text_alpha = 255;
        x += 40.0f + w;
    }
}

static void ui_draw_button_hints(float y)
{
    ui_draw_button_hints_with(y, 0, NULL);
}

/* Clock and battery, right-aligned at row y: "21:07  87%" with a small
 * battery outline (charging: a lit plus). */
static void ui_draw_status(float right, float y)
{
    char text[24];
    ScePspDateTime t;
    int pct = scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : -1;
    float w, x;
    if (sceRtcGetCurrentClockLocalTime(&t) < 0) memset(&t, 0, sizeof(t));
    if (pct >= 0 && pct <= 100) snprintf(text, sizeof(text), "%02d:%02d   %d%%", t.hour, t.minute, pct);
    else snprintf(text, sizeof(text), "%02d:%02d", t.hour, t.minute);
    w = ui_text_width(text);
    x = right - w;
    g_ui_text_alpha = 210;
    draw_utf8_wrapped(text, strlen(text), x, y, right + 2.0f, 1);
    g_ui_text_alpha = 255;
    if (pct >= 0 && pct <= 100) {
        float bx = x - 24.0f, by = y + 7.0f;
        int lit = pct * 14 / 100;
        draw_solid_rect(bx, by, 18, 10, 200, 200, 205, 210);
        draw_solid_rect(bx + 1, by + 1, 16, 8, 10, 10, 14, 255);
        draw_solid_rect(bx + 18, by + 3, 2, 4, 200, 200, 205, 210);
        if (lit > 0) draw_solid_rect(bx + 2, by + 2, (float)lit, 6,
                                     pct <= 15 ? 220 : 120, pct <= 15 ? 40 : 200, 60, 255);
        if (scePowerIsPowerOnline()) draw_solid_rect(bx + 7, by + 4, 4, 2, 255, 230, 120, 255);
    }
}

/* While a new button is awaited the old one blinks like a lamp on a relay
 * with a large capacitor across it: it glows up and fades out just as
 * smoothly, about once a second. */
/* A lamp on a relay with a capacitor across it: it charges up and dies
 * down exponentially. The size in microfarads sets the pace: 1000 is the
 * waiting button's blink (a 60-frame cycle, time constant 7 frames). */
static float ui_blink_level(unsigned int frame, int microfarads)
{
    float tau = 7.0f * (float)microfarads / 1000.0f;
    unsigned int half = (unsigned int)(30 * microfarads / 1000);
    unsigned int t;
    if (half < 2) half = 2;
    t = frame % (2u * half);
    return t < half ? 1.0f - expf(-(float)t / tau)
                    : expf(-(float)(t - half) / tau);
}

static int ui_await_blink_alpha(unsigned int frame)
{
    return 30 + (int)(225.0f * ui_blink_level(frame, 1000));
}

/* The highlight of a menu cursor, blinking at the given pace. */
static int ui_cursor_blink_alpha(unsigned int frame, int microfarads)
{
    return 70 + (int)(150.0f * ui_blink_level(frame, microfarads));
}

/* Options > Controls > Analog stick: the settings on the left, the stick
 * on the right as the game reads it, with its rings: the dead zone (no
 * input inside), the sectors the directions come from, and the running
 * ring (Dash past it). Navigated with the d-pad only, so the stick can be
 * tried freely. */
static const char *stick_label(int id)
{
    static const char *text[5][9] = {
        {"Analog stick", "Dead zone", "Zone shape", "Cross", "Circle", "Diagonals",
         "Run by tilt", "Calibrate", "Release stick and confirm"},
        {"アナログスティック", "デッドゾーン", "ゾーンの形", "十字", "円", "ナナメ入力",
         "大きく倒してダッシュ", "中心", "スティックを離して決定"},
        {"摇杆设定", "死区", "区域形状", "十字", "圆形", "对角",
         "推到底奔跑", "中心", "放开摇杆后确定"},
        {"搖桿設定", "死區", "區域形狀", "十字", "圓形", "對角",
         "推到底奔跑", "中心", "放開搖桿後確定"},
        {"Аналоговый стик", "Мёртвая зона", "Форма зоны", "Крест", "Круг", "Диагонали",
         "Бег от наклона", "Центр стика", "Отпустите стик и подтвердите"}
    };
    int lang = g_language >= 0 && g_language < 5 ? g_language : 0;
    return text[lang][id >= 0 && id < 9 ? id : 0];
}

/* A value right-aligned to x = right at row y. */
static void ui_value_right(const char *text, float right, float y)
{
    float w = ui_text_width(text);
    draw_utf8_wrapped(text, strlen(text), right - w, y, right + 1.0f, 1);
}

static void ui_circle(float cx, float cy, float r, uint32_t c)
{
    int i;
    for (i = 0; i < 48; ++i) {
        float a0 = i * 6.2831853f / 48, a1 = (i + 1) * 6.2831853f / 48;
        ui_line(cx + r * cosf(a0), cy + r * sinf(a0), cx + r * cosf(a1), cy + r * sinf(a1), c);
    }
}

static void ui_disc(float cx, float cy, float r, uint32_t c)
{
    enum { N = 32 };
    ColorVertex *v = (ColorVertex *)sceGuGetMemory((N + 2) * sizeof(ColorVertex));
    int i;
    v[0].color = c; v[0].x = cx; v[0].y = cy; v[0].z = 0.0f;
    for (i = 0; i <= N; ++i) {
        float a = i * 6.2831853f / N;
        v[i + 1].color = c; v[i + 1].x = cx + r * cosf(a); v[i + 1].y = cy + r * sinf(a); v[i + 1].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, N + 2, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

static void ui_percent(char *out, size_t size, int raw)
{
    snprintf(out, size, "%d%%", (raw * 100 + 64) / 128);
}

static void ui_stick_view(const SceCtrlData *raw)
{
    const float cx = 362.0f, cy = 136.0f, R = 70.0f, k = R / 128.0f;
    const uint32_t guide = GU_RGBA(70, 70, 80, 255), red = GU_RGBA(210, 0, 0, 255);
    const uint32_t amber = GU_RGBA(230, 170, 40, 255);
    int dx, dy, i, running;
    uint32_t dirs;
    char text[32];
    pad_stick_tilt(raw, &dx, &dy);
    dirs = pad_stick_dirs(raw);
    running = dirs && pad_stick_running(raw);

    ui_disc(cx, cy, R, GU_RGBA(16, 6, 8, 255));
    /* Where the directions come from: sector edges (circle), or the
     * lines each axis has to cross (cross). */
    if (g_stick_shape == STICK_CIRCLE) {
        float d = g_stick_dead * k;
        int n = g_stick_diag ? 8 : 4;
        float start = g_stick_diag ? 0.3926991f : 0.7853982f;
        for (i = 0; i < n; ++i) {
            float a = start + i * 6.2831853f / n;
            ui_line(cx + d * cosf(a), cy + d * sinf(a), cx + R * cosf(a), cy + R * sinf(a), guide);
        }
        ui_disc(cx, cy, d, GU_RGBA(70, 8, 14, 255));
        ui_circle(cx, cy, d, red);
    } else {
        float d = g_stick_dead * k;
        float e = sqrtf(R * R - d * d);
        draw_solid_rect(cx - d, cy - d, 2 * d, 2 * d, 70, 8, 14, 255);
        ui_line(cx - d, cy - e, cx - d, cy + e, red); ui_line(cx + d, cy - e, cx + d, cy + e, red);
        ui_line(cx - e, cy - d, cx + e, cy - d, red); ui_line(cx - e, cy + d, cx + e, cy + d, red);
        if (!g_stick_diag) {
            ui_line(cx + d, cy + d, cx + R * 0.7071f, cy + R * 0.7071f, guide);
            ui_line(cx - d, cy + d, cx - R * 0.7071f, cy + R * 0.7071f, guide);
            ui_line(cx + d, cy - d, cx + R * 0.7071f, cy - R * 0.7071f, guide);
            ui_line(cx - d, cy - d, cx - R * 0.7071f, cy - R * 0.7071f, guide);
        }
    }
    ui_circle(cx, cy, R, GU_RGBA(120, 120, 130, 255));
    if (g_stick_run) ui_circle(cx, cy, g_stick_run * k, amber);

    /* The four directions, lit while the game reads them. */
    {
        static const float ox[4] = {0, 1, 0, -1}, oy[4] = {-1, 0, 1, 0};
        static const uint32_t bit[4] = {PSP_CTRL_UP, PSP_CTRL_RIGHT, PSP_CTRL_DOWN, PSP_CTRL_LEFT};
        for (i = 0; i < 4; ++i) {
            int on = (dirs & bit[i]) != 0;
            draw_solid_rect(cx + ox[i] * (R + 10) - 4, cy + oy[i] * (R + 10) - 4, 8, 8,
                            on ? 210 : 60, on ? 0 : 60, on ? 0 : 70, 255);
        }
    }
    /* The PSP's own reading (before the centre is moved), then the stick. */
    if (g_stick_cx || g_stick_cy)
        draw_solid_rect(cx + ((int)raw->Lx - 128) * k - 2, cy + ((int)raw->Ly - 128) * k - 2,
                        4, 4, 120, 120, 130, 255);
    ui_line(cx, cy, cx + dx * k, cy + dy * k, GU_RGBA(200, 200, 210, 120));
    if (running) draw_solid_rect(cx + dx * k - 4, cy + dy * k - 4, 9, 9, 230, 170, 40, 255);
    else if (dirs) draw_solid_rect(cx + dx * k - 4, cy + dy * k - 4, 9, 9, 230, 30, 30, 255);
    else draw_solid_rect(cx + dx * k - 4, cy + dy * k - 4, 9, 9, 235, 235, 240, 255);

    snprintf(text, sizeof text, "X %+d  Y %+d", dx, dy);
    g_ui_text_alpha = 200;
    draw_utf8_wrapped(text, strlen(text), 284, 214, 450, 1);
    g_ui_text_alpha = running ? 255 : 70;
    ui_value_right(controls_label(3), 446.0f, 214.0f);   /* Dash */
    g_ui_text_alpha = 255;
}

static void ui_stick_scene(void)
{
    /* Square resets the stick (shown with the button hints). */
    enum { ROW_DEAD, ROW_SHAPE, ROW_DIAG, ROW_RUN, ROW_CENTRE, ROW_COUNT };
    SceCtrlData raw;
    uint32_t prev;
    int cursor = 0, running = 1;
    unsigned int frame = 0, flash = 0;

    (sceCtrlPeekBufferPositive)(&raw, 1);     /* the PSP's reading, stick not as buttons */
    prev = pad_buttons_for(raw.Buttons, 0, g_move_mode) | (raw.Buttons & PAD_DIRS);
    while (running) {
        int i;
        uint32_t now, pressed;
        ++frame;
        (sceCtrlPeekBufferPositive)(&raw, 1);
        ui_frame_begin();
        ui_panel(20, 12, SCREEN_W - 40, 256);
        draw_utf8_wrapped(stick_label(0), strlen(stick_label(0)), 34, 20, 450, 1);
        ui_draw_status(446.0f, 20.0f);
        ui_draw_button_hints_with(242.0f, BUTTON_SQUARE, controls_label(4));
        draw_solid_rect(266, 52, 2, 184, 120, 10, 18, 255);   /* the divide */
        for (i = 0; i < ROW_COUNT; ++i) {
            float y = 50.0f + i * 21.0f;   /* the Options rows' spacing */
            const char *label = "", *value = NULL; size_t len = 0;
            char text[24];
            text[0] = 0;
            if (i == cursor) draw_solid_rect(29, y + 3, 232, 22, 120, 10, 18, 210);
            switch (i) {
            case ROW_DEAD: label = stick_label(1); ui_percent(text, sizeof text, g_stick_dead); break;
            case ROW_SHAPE: label = stick_label(2);
                snprintf(text, sizeof text, "%s", stick_label(g_stick_shape == STICK_CIRCLE ? 4 : 3)); break;
            case ROW_DIAG: label = stick_label(5);
                if (ui_label_text(g_stick_diag ? UI_L_ON : UI_L_OFF, g_language, &value, &len))
                    snprintf(text, sizeof text, "%.*s", (int)len, value);
                break;
            case ROW_RUN: label = stick_label(6);
                if (g_stick_run) ui_percent(text, sizeof text, g_stick_run);
                else if (ui_label_text(UI_L_OFF, g_language, &value, &len))
                    snprintf(text, sizeof text, "%.*s", (int)len, value);
                break;
            case ROW_CENTRE: label = stick_label(7);
                snprintf(text, sizeof text, "%+d, %+d", g_stick_cx, g_stick_cy);
                if (!g_stick_cx && !g_stick_cy) snprintf(text, sizeof text, "0, 0");
                break;
            }
            draw_utf8_wrapped(label, strlen(label), 38, y, 250, 1);
            if (text[0]) {
                if (i == ROW_CENTRE && frame - flash < 30 && flash) g_ui_text_alpha = (frame & 4) ? 255 : 90;
                ui_value_right(text, 254.0f, y);
                g_ui_text_alpha = 255;
            }
        }
        /* A thin rule under the rows: the hint below is not a row. */
        draw_solid_rect(29, 50.0f + ROW_COUNT * 21.0f + 6.0f, 232, 1, 120, 10, 18, 255);
        if (cursor == ROW_CENTRE) {
            g_ui_text_alpha = 170;
            draw_utf8_wrapped(stick_label(8), strlen(stick_label(8)), 38, 50.0f + ROW_COUNT * 21.0f + 10.0f, 264, 2);
            g_ui_text_alpha = 255;
        }
        ui_stick_view(&raw);
        ui_frame_end();

        now = pad_buttons_for(raw.Buttons, 0, g_move_mode) | (raw.Buttons & PAD_DIRS);
        pressed = now & ~prev;
        prev = now;
        {
            int step = 0;
            if (pressed & PSP_CTRL_UP) { cursor = (cursor + ROW_COUNT - 1) % ROW_COUNT; play_se_async(SE_UI_CURSOR_PATH); }
            if (pressed & PSP_CTRL_DOWN) { cursor = (cursor + 1) % ROW_COUNT; play_se_async(SE_UI_CURSOR_PATH); }
            if (pressed & PSP_CTRL_LEFT) step = -1;
            if (pressed & PSP_CTRL_RIGHT) step = 1;
            if (pressed & ui_ok_mask()) {
                if (cursor == ROW_CENTRE) {
                    int x = (int)raw.Lx - 128, y = (int)raw.Ly - 128;
                    if (x >= -40 && x <= 40 && y >= -40 && y <= 40) {
                        g_stick_cx = x; g_stick_cy = y; flash = frame;
                        play_se_async(SE_UI_OK_PATH);
                    } else play_se_async(SE_UI_BUZZER_PATH);   /* the stick is held */
                } else if (cursor == ROW_SHAPE || cursor == ROW_DIAG) step = 1;
            } else if (pressed & (ui_cancel_mask() | PSP_CTRL_START)) {
                running = 0; play_se_async(SE_UI_CANCEL_PATH);
            } else if (pressed & PSP_CTRL_SQUARE) {
                stick_defaults(); flash = frame; play_se_async(SE_UI_OK_PATH);
            }
            if (step) {
                if (cursor == ROW_DEAD) {
                    g_stick_dead += 4 * step;
                    if (g_stick_dead < 8) g_stick_dead = 8;
                    if (g_stick_dead > 120) g_stick_dead = 120;
                    if (g_stick_run && g_stick_run < g_stick_dead + 8) g_stick_run = g_stick_dead + 8 > 124 ? 124 : g_stick_dead + 8;
                } else if (cursor == ROW_SHAPE) g_stick_shape = !g_stick_shape;
                else if (cursor == ROW_DIAG) g_stick_diag = !g_stick_diag;
                else if (cursor == ROW_RUN) {
                    int lo = g_stick_dead + 8 > 64 ? (g_stick_dead + 8 + 3) / 4 * 4 : 64;
                    if (lo > 124) lo = 124;
                    if (!g_stick_run) g_stick_run = step > 0 ? lo : 0;
                    else {
                        g_stick_run += 4 * step;
                        if (g_stick_run < lo) g_stick_run = 0;
                        if (g_stick_run > 124) g_stick_run = 124;
                    }
                }
                if (cursor != ROW_CENTRE) play_se_async(SE_UI_CURSOR_PATH);
            }
        }
    }
}

#ifdef NARAKU_DIAG_LOG
static const char *debug_text(const char *ru, const char *en) { return g_language == 4 ? ru : en; }

static const char *debug_on_off(int on)
{
    const char *value; size_t len;
    /* ui060 labels are consecutive spans, not C strings. Both consumers
     * measure with strlen. Keep the exact translated span and terminate it. */
    static char label[2][32];
    if (ui_label_text(on ? UI_L_ON : UI_L_OFF, g_language, &value, &len)
        && len && len < sizeof(label[0])) {
        char *dst = label[!!on];
        memcpy(dst, value, len);
        dst[len] = 0;
        return dst;
    }
    return on ? "ON" : "OFF";
}

/* An ON/OFF (or other) value ending at right_x. */
static void debug_draw_value(const char *value, float right_x, float y)
{
    draw_utf8_wrapped(value, strlen(value), right_x - ui_text_width(value), y, right_x + 2.0f, 1);
}

/* Options > Debug > On-screen readout: each field of the readout at the top
 * of the screen, in two columns; Square turns them all on or off. */
static void ui_hud_scene(const char *title)
{
    static const char *ru[HUD_FIELDS] = {
        "Номер карты", "Кадры/с (FPS)", "Время кадра", "Память", "Чтение музыки",
        "Сбои музыки", "Картинки", "Вывод текста", "Звуки", "Частота ЦП",
        "Время ЦП", "Графика", "Чтение файлов", "Звук. поток"
    };
    static const char *en[HUD_FIELDS] = {
        "Map number", "FPS", "Frame time", "Memory", "Music reads",
        "Music gaps", "Pictures", "Text", "Sounds", "CPU clock",
        "CPU time", "Graphics", "File reads", "Audio decode"
    };
    enum { PER_COLUMN = (HUD_FIELDS + 1) / 2 };
    SceCtrlData pad;
    uint32_t prev;
    int cursor = 0, i, running = 1;
    sceCtrlPeekBufferPositive(&pad, 1);
    prev = pad.Buttons;
    while (running) {
        uint32_t pressed;
        ui_frame_begin();
        ui_panel(20, 12, SCREEN_W - 40, 256);
        draw_utf8_wrapped(title, strlen(title), 34, 20, 450, 1);
        ui_draw_status(446.0f, 20.0f);
        ui_draw_button_hints_with(242.0f, BUTTON_SQUARE,
            debug_text(g_hud_fields == HUD_ALL ? "Все выкл." : "Все вкл.",
                       g_hud_fields == HUD_ALL ? "All off" : "All on"));
        for (i = 0; i < HUD_FIELDS; ++i) {
            int column = i / PER_COLUMN, row = i % PER_COLUMN;
            float x = column ? 244.0f : 29.0f, y = 50.0f + row * 21.0f;
            const char *name = (g_language == 4 ? ru : en)[i];
            if (i == cursor) draw_solid_rect(x, y + 3, 207, 22, 120, 10, 18, 210);
            draw_utf8_wrapped(name, strlen(name), x + 9.0f, y, x + 160.0f, 1);
            debug_draw_value(debug_on_off((g_hud_fields >> i) & 1u), x + 200.0f, y);
        }
        ui_frame_end();
        sceCtrlPeekBufferPositive(&pad, 1);
        pressed = pad.Buttons & ~prev;
        prev = pad.Buttons;
        if (pressed & PSP_CTRL_UP) {
            cursor = cursor % PER_COLUMN ? cursor - 1 : (cursor + PER_COLUMN - 1 < HUD_FIELDS ? cursor + PER_COLUMN - 1 : HUD_FIELDS - 1);
            play_se_async(SE_UI_CURSOR_PATH);
        }
        if (pressed & PSP_CTRL_DOWN) {
            cursor = (cursor % PER_COLUMN == PER_COLUMN - 1 || cursor + 1 >= HUD_FIELDS)
                ? cursor - cursor % PER_COLUMN : cursor + 1;
            play_se_async(SE_UI_CURSOR_PATH);
        }
        if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
            int other = cursor < PER_COLUMN ? cursor + PER_COLUMN : cursor - PER_COLUMN;
            if (other < HUD_FIELDS) { cursor = other; play_se_async(SE_UI_CURSOR_PATH); }
        }
        if (pressed & ui_ok_mask()) {
            g_hud_fields ^= 1u << cursor;
            play_se_async(SE_UI_CURSOR_PATH);
        }
        if (pressed & PSP_CTRL_SQUARE) {
            g_hud_fields = g_hud_fields == HUD_ALL ? 0u : HUD_ALL;
            play_se_async(SE_UI_OK_PATH);
        }
        if (pressed & ui_cancel_mask()) { play_se_async(SE_UI_CANCEL_PATH); running = 0; }
    }
}

/* Options > Debug: writing the log, the on-screen readout, L + R
 * screenshots, and (apart, above the button hints) deleting the logs. */
static void ui_debug_scene(const char *title)
{
    enum { ROW_LOG, ROW_HUD, ROW_SHOTS, ROW_DELETE, ROWS };
    SceCtrlData pad;
    uint32_t prev;
    int cursor = 0, i, running = 1, deleted = 0;
    sceCtrlPeekBufferPositive(&pad, 1);
    prev = pad.Buttons;
    while (running) {
        uint32_t pressed;
        ui_frame_begin();
        ui_panel(20, 12, SCREEN_W - 40, 256);
        draw_utf8_wrapped(title, strlen(title), 34, 20, 450, 1);
        ui_draw_status(446.0f, 20.0f);
        ui_draw_button_hints(242.0f);
        for (i = 0; i < ROWS; ++i) {
            float y = i == ROW_DELETE ? 212.0f : 50.0f + i * 21.0f;
            const char *name = "", *value = NULL;
            char count[16];
            if (i == ROW_LOG) {
                name = debug_text("Запись лога в файл", "Write the log file");
                value = debug_on_off(g_debug_log_on);
            } else if (i == ROW_HUD) {
                int f, n = 0;
                for (f = 0; f < HUD_FIELDS; ++f) n += (g_hud_fields >> f) & 1u;
                name = debug_text("Данные на экране", "On-screen readout");
                snprintf(count, sizeof(count), "%d/%d", n, HUD_FIELDS);
                value = count;
            } else if (i == ROW_SHOTS) {
                name = debug_text("Снимки экрана (L+R)", "Screenshots (L+R)");
                value = debug_on_off(g_debug_shots_on);
            } else {
                name = deleted ? debug_text("Логи удалены", "Logs deleted")
                               : debug_text("Удалить логи", "Delete the logs");
            }
            if (i == cursor) draw_solid_rect(29, y + 3, 422, 22, 120, 10, 18, 210);
            if (i == ROW_DELETE && deleted) g_ui_text_alpha = 140;
            draw_utf8_wrapped(name, strlen(name), 38, y, 380, 1);
            g_ui_text_alpha = 255;
            if (value) debug_draw_value(value, 444.0f, y);
        }
        ui_frame_end();
        sceCtrlPeekBufferPositive(&pad, 1);
        pressed = pad.Buttons & ~prev;
        prev = pad.Buttons;
        if (pressed & PSP_CTRL_UP) { cursor = (cursor + ROWS - 1) % ROWS; play_se_async(SE_UI_CURSOR_PATH); }
        if (pressed & PSP_CTRL_DOWN) { cursor = (cursor + 1) % ROWS; play_se_async(SE_UI_CURSOR_PATH); }
        if (pressed & (ui_ok_mask() | PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
            if (cursor == ROW_LOG) {
                g_debug_log_on = !g_debug_log_on;
                diag_set_enabled(g_debug_log_on, 0);
                play_se_async(SE_UI_CURSOR_PATH);
            } else if (cursor == ROW_SHOTS) {
                g_debug_shots = g_debug_shots_on = !g_debug_shots_on;
                play_se_async(SE_UI_CURSOR_PATH);
            } else if (pressed & ui_ok_mask()) {
                if (cursor == ROW_HUD) {
                    play_se_async(SE_UI_OK_PATH);
                    ui_hud_scene(debug_text("Данные на экране", "On-screen readout"));
                    sceCtrlPeekBufferPositive(&pad, 1);
                    prev = pad.Buttons;
                } else if (!deleted && diag_delete_logs()) {
                    deleted = 1;
                    play_se_async(SE_UI_OK_PATH);
                } else play_se_async(SE_UI_BUZZER_PATH);
            }
        }
        if (pressed & ui_cancel_mask()) { play_se_async(SE_UI_CANCEL_PATH); running = 0; }
    }
}
#endif

static void ui_controls_scene(void)
{
    enum { ROW_MOVE, ROW_CONFIRM, ROW_CANCEL, ROW_DASH, ROW_ALWAYS_DASH, ROW_STICK, ROW_RESET, ROW_COUNT };
    SceCtrlData pad;
    uint32_t prev;
    int cursor = 0, running = 1, awaiting = -1;
    unsigned int frame = 0, await_start = 0;
    const int rows = ROW_COUNT;

    sceCtrlPeekBufferPositive(&pad, 1);
    prev = pad.Buttons;
    while (running) {
        int i;
        ++frame;
        ui_frame_begin();
        ui_panel(20, 12, SCREEN_W - 40, 256);
        {
            const char *title = controls_label(0);
            draw_utf8_wrapped(title, strlen(title), 34, 20, 450, 1);
        }
        ui_draw_status(446.0f, 20.0f);
        ui_draw_button_hints(242.0f);
        for (i = 0; i < rows; ++i) {
            /* The text's capitals sit about 14 px below y: the highlight
             * and the button symbols are centred on them. Rows as close
             * as in Options. */
            float y = 50.0f + i * 21.0f;
            int act = i - ROW_CONFIRM;
            if (i == cursor)
                draw_solid_rect(29, y + 3, 422, 22, 120, 10, 18, 210);
            if (i == ROW_MOVE) {
                const char *label = controls_label(5), *value = controls_label(6 + g_move_mode);
                draw_utf8_wrapped(label, strlen(label), 38, y, 200, 1);
                ui_draw_settings_value(value, strlen(value), y);
            } else if (i == ROW_ALWAYS_DASH) {
                const char *value; size_t len;
                ui_draw_label(UI_L_ALWAYS_DASH, 38, y, 300, 1);
                if (ui_label_text(g_always_dash ? UI_L_ON : UI_L_OFF, g_language, &value, &len))
                    ui_draw_settings_value(value, len, y);
            } else if (i >= ROW_CONFIRM && i <= ROW_DASH) {
                const char *label = controls_label(1 + act);
                if (action_active(act)) {
                    draw_utf8_wrapped(label, strlen(label), 38, y, 380, 1);
                    ui_draw_button(g_button_map[act], y + 3.0f,
                                   awaiting == act ? ui_await_blink_alpha(frame - await_start) : 255);
                } else {
                    /* Always Dash: no Dash button; the row is greyed. */
                    g_ui_text_alpha = 110;
                    /* 32px inventory cell vs 28px normal cell. */
                    ui_inventory_name(label, strlen(label), 38, y - 2, 380);
                    g_ui_text_alpha = 255;
                }
            } else if (i == ROW_STICK) {
                draw_utf8_wrapped(stick_label(0), strlen(stick_label(0)), 38, y, 444, 1);
            } else if (i == ROW_RESET) {
                const char *label = controls_label(4);
                draw_utf8_wrapped(label, strlen(label), 38, y, 444, 1);
            }
        }
        ui_frame_end();

        sceCtrlPeekBufferPositive(&pad, 1);
        {
            uint32_t pressed = pad.Buttons & ~prev;
            /* Read before a change, so the press that made it is not taken
             * again under the new layout. */
            uint32_t ok = ui_ok_mask(), cancel = ui_cancel_mask();
            int step = 0;
            if (awaiting >= 0) {
                /* The next button pressed is the new one; a button this
                 * action cannot use is refused, a direction that moves
                 * leaves it as it was. */
                if (pressed & PAD_DIRS) {
                    awaiting = -1;
                    play_se_async(SE_UI_CANCEL_PATH);
                } else if (pressed) {
                    int b;
                    for (b = 0; b < BUTTON_COUNT; ++b)
                        if (pressed & g_button_bits[b]) break;
                    if (b < BUTTON_COUNT && button_allowed(awaiting, b)) {
                        button_assign(awaiting, b);
                        awaiting = -1;
                        play_se_async(SE_UI_OK_PATH);
                    } else if (b < BUTTON_COUNT) {
                        play_se_async(SE_UI_BUZZER_PATH);
                    }
                }
                prev = pad.Buttons;
                continue;
            }
            if (pressed & (PSP_CTRL_UP | PSP_CTRL_DOWN)) {
                int dir = (pressed & PSP_CTRL_UP) ? rows - 1 : 1;
                do cursor = (cursor + dir) % rows;
                while (cursor == ROW_DASH && !action_active(ACTION_DASH));
                play_se_async(SE_UI_CURSOR_PATH);
            }
            if (pressed & PSP_CTRL_LEFT) step = -1;
            if (pressed & PSP_CTRL_RIGHT) step = 1;
            if (pressed & ok) {
                if (cursor == ROW_MOVE || cursor == ROW_ALWAYS_DASH) step = 1;
                else if (cursor >= ROW_CONFIRM && cursor <= ROW_DASH) {
                    awaiting = cursor - ROW_CONFIRM; await_start = frame; play_se_async(SE_UI_OK_PATH);
                } else if (cursor == ROW_STICK) {
                    play_se_async(SE_UI_OK_PATH);
                    ui_stick_scene();
                    sceCtrlPeekBufferPositive(&pad, 1);
                    prev = pad.Buttons;
                    continue;
                } else if (cursor == ROW_RESET) {
                    always_dash_set(0); move_mode_set(MOVE_DPAD); buttons_default();
                    play_se_async(SE_UI_OK_PATH);
                }
            } else if (pressed & cancel) {
                running = 0;
                play_se_async(SE_UI_CANCEL_PATH);
            }
            if (step && cursor == ROW_MOVE) {
                move_mode_set((g_move_mode + (step > 0 ? 1 : MOVE_MODES - 1)) % MOVE_MODES);
                play_se_async(SE_UI_CURSOR_PATH);
            } else if (step && cursor == ROW_ALWAYS_DASH) {
                always_dash_set(!g_always_dash);
                play_se_async(SE_UI_CURSOR_PATH);
            } else if (step && cursor >= ROW_CONFIRM && cursor <= ROW_DASH) {
                int act = cursor - ROW_CONFIRM;
                button_assign(act, button_cycle(act, step));
                play_se_async(SE_UI_CURSOR_PATH);
            }
        }
        prev = pad.Buttons;
    }
}

static void ui_options_scene(void)
{
    /* Always Dash moved to Options > Controls, next to the Dash button. */
    enum { ROW_LANGUAGE, ROW_BGM, ROW_SE, ROW_FX, ROW_LED, ROW_CONTROLS, ROW_DELETE,
#ifdef NARAKU_DIAG_LOG
           ROW_DEBUG,
#endif
           ROW_COUNT };   /* no Back row: Cancel leaves, as the hint says */
    /* Screen effects (runtime/screen_fx.inc), in words the font has. */
    static const char *fx_label[5] = {
        "Screen effects", "画面演出", "画面动态", "畫面動態", "Эффекты экрана"
    };
    /* The Power light beating with the heart in a chase (leds.inc). */
    static const char *led_label[5] = {
        "Heartbeat light", "心臓ランプ", "心跳指示器", "心跳指示器", "Пульс на индикаторе"
    };
#ifdef NARAKU_DIAG_LOG
    /* Debug: naraku_log.txt, the on-screen readout and L + R screenshots. */
    static const char *debug_label[5] = {
        "Debug", "デバッグ", "调试", "調試", "Отладка"
    };
#endif
    SceCtrlData pad;
    uint32_t prev;
    int cursor = 0, blink_cursor = 0;
    int running = 1;
    unsigned int blink_frame = 0;
    const int rows = ROW_COUNT;

    /* Settings is normally entered with X.  Do not reinterpret that still-
     * held X as an immediate press on the Language row (the 0.6.1 bug that
     * changed English to Japanese every time Settings was opened). */
    sceCtrlPeekBufferPositive(&pad, 1);
    prev = pad.Buttons;

    while (running) {
        int i;
        /* The highlight lights up again from dark on each row it moves to. */
        if (cursor != blink_cursor) { blink_cursor = cursor; blink_frame = 0; }
        ++blink_frame;
        ui_frame_begin();
        ui_panel(20, 12, SCREEN_W - 40, 256);
        ui_draw_label(UI_L_OPTIONS_TITLE, 34, 20, 450, 1);
        ui_draw_status(446.0f, 20.0f);
        ui_draw_button_hints(242.0f);
        for (i = 0; i < rows; ++i) {
            float y = 50.0f + i * 21.0f;
            if (i == cursor)   /* centred on the text's capitals, ~14 px below y */
                draw_solid_rect(29, y + 3, 422, 22, 120, 10, 18,
                                ui_cursor_blink_alpha(blink_frame, 1500));
            if (i == ROW_LANGUAGE) {
                static const char *langs[5] = {"English", "日本語", "简体中文", "繁體中文", "Русский"};
                ui_draw_label(UI_L_LANGUAGE, 38, y, 280, 1);
                ui_draw_settings_value(langs[g_language],strlen(langs[g_language]),y);
            } else if (i == ROW_BGM) {
                ui_draw_label(UI_L_BGM_VOLUME, 38, y, 300, 1);
                ui_draw_value_number(g_bgm_volume, y);
            } else if (i == ROW_SE) {
                ui_draw_label(UI_L_SE_VOLUME, 38, y, 300, 1);
                ui_draw_value_number(g_se_volume, y);
            } else if (i == ROW_FX) {
                const char *label = fx_label[g_language >= 0 && g_language < 5 ? g_language : 0];
                const char *value; size_t len;
                draw_utf8_wrapped(label, strlen(label), 38, y, 380, 1);
                if (ui_label_text(g_screen_fx ? UI_L_ON : UI_L_OFF, g_language, &value, &len))
                    ui_draw_settings_value(value, len, y);
            } else if (i == ROW_LED) {
                const char *label = led_label[g_language >= 0 && g_language < 5 ? g_language : 0];
                const char *value; size_t len;
                draw_utf8_wrapped(label, strlen(label), 38, y, 380, 1);
                if (ui_label_text(g_led_heartbeat ? UI_L_ON : UI_L_OFF, g_language, &value, &len))
                    ui_draw_settings_value(value, len, y);
            } else if (i == ROW_CONTROLS) {
                const char *label = controls_label(0);
                draw_utf8_wrapped(label, strlen(label), 38, y, 444, 1);
            } else if (i == ROW_DELETE) {
                draw_utf8_wrapped(save_delete_label(0),strlen(save_delete_label(0)),38,y,444,1);
#ifdef NARAKU_DIAG_LOG
            } else if (i == ROW_DEBUG) {
                const char *label = debug_label[g_language >= 0 && g_language < 5 ? g_language : 0];
                draw_utf8_wrapped(label, strlen(label), 38, y, 380, 1);
#endif
            }
        }
        ui_frame_end();

        sceCtrlPeekBufferPositive(&pad, 1);
        {
            uint32_t pressed = pad.Buttons & ~prev;
            int delta = 0;
            if (pressed & PSP_CTRL_UP) { cursor = (cursor + rows - 1) % rows; play_se_async(SE_UI_CURSOR_PATH); }
            if (pressed & PSP_CTRL_DOWN) { cursor = (cursor + 1) % rows; play_se_async(SE_UI_CURSOR_PATH); }
            if (pressed & PSP_CTRL_LEFT) delta = -1;
            if (pressed & PSP_CTRL_RIGHT) delta = 1;
            if (pressed & ui_ok_mask()) {
                if (cursor == ROW_LANGUAGE || cursor == ROW_FX || cursor == ROW_LED) delta = 1;
#ifdef NARAKU_DIAG_LOG
                else if (cursor == ROW_DEBUG) {
                    play_se_async(SE_UI_OK_PATH);
                    ui_debug_scene(debug_label[g_language >= 0 && g_language < 5 ? g_language : 0]);
                    sceCtrlPeekBufferPositive(&pad, 1); pressed = 0;
                }
#endif
                else if (cursor == ROW_CONTROLS) { play_se_async(SE_UI_OK_PATH); ui_controls_scene(); sceCtrlPeekBufferPositive(&pad,1); pressed = 0; }
                else if (cursor == ROW_DELETE) { ui_confirm_delete_saves();sceCtrlPeekBufferPositive(&pad,1); }
            }
            if (delta) {
                if (cursor == ROW_LANGUAGE) {
                    g_language = (g_language + (delta > 0 ? 1 : 4)) % 5;
                    play_se_async(SE_UI_CURSOR_PATH);
                } else if (cursor == ROW_BGM) {
                    g_bgm_volume += delta * 5;
                    if (g_bgm_volume < 0) g_bgm_volume = 0;
                    if (g_bgm_volume > 100) g_bgm_volume = 100;
                    play_se_async(SE_UI_CURSOR_PATH);
                } else if (cursor == ROW_SE) {
                    g_se_volume += delta * 5;
                    if (g_se_volume < 0) g_se_volume = 0;
                    if (g_se_volume > 100) g_se_volume = 100;
                    play_se_async(SE_UI_CURSOR_PATH);
                } else if (cursor == ROW_FX) {
                    g_screen_fx = !g_screen_fx;
                    play_se_async(SE_UI_CURSOR_PATH);
                } else if (cursor == ROW_LED) {
                    g_led_heartbeat = !g_led_heartbeat;
                    play_se_async(SE_UI_CURSOR_PATH);
                }
            }
            if (pressed & ui_cancel_mask()) {
                running = 0;
                play_se_async(SE_UI_CANCEL_PATH);
            }
        }
        prev = pad.Buttons;
    }
    save_config();
}

static void ui_draw_save_background(void)
{
    int i;
    /* The original save/load scenes sit on a black -> deep blood-red vertical
     * gradient, not on the gameplay frame.  Sixteen bands are visually smooth
     * enough at the PSP's 272px height and cost almost nothing. */
    for (i = 0; i < 16; ++i) {
        int r = 34 - i * 2;
        if (r < 2) r = 2;
        draw_solid_rect(0.0f, (float)(i * 17), (float)SCREEN_W, 17.0f,
                        r, 0, 3, 255);
    }
}

static void ui_format_playtime(uint32_t seconds, char *buf, size_t size)
{
    uint32_t h = seconds / 3600u;
    uint32_t m = (seconds / 60u) % 60u;
    uint32_t s = seconds % 60u;
    snprintf(buf, size, "%02u:%02u:%02u",
             (unsigned int)h, (unsigned int)m, (unsigned int)s);
}

#include "save_previews.h"

static int ui_save_load_scene(
    int saving,
    int current_map, int current_x, int current_y, int current_dir,
    ProgressState *loaded)
{
    SceCtrlData pad;
    uint32_t prev = 0;
    int cursor = 0;
    int scroll = 0;
    const int visible = 5;

    /* Direct Scene_Save calls from books remain available when the menu
     * command is disabled, matching MZ SceneManager.push(Scene_Save). */

    /* The X press that opened Save/Load must never also activate File 1.
     * The slot screen is armed only after that physical press is released. */
    sceCtrlPeekBufferPositive(&pad, 1);
    prev = pad.Buttons;

    /* Slot headers are read once per visit, not every frame: five file
     * opens per frame made this screen crawl on a memory stick. */
    struct { signed char state; int map_id, x, y, actor; uint32_t playtime; } meta[SAVE_SLOT_COUNT];
    memset(meta, 0, sizeof(meta));
    /* The other actors' standing frames are kept between visits; the
     * player's own is copied again (its atlas follows the current form). */
    forget_player_save_preview();
    unsigned int frame = 0;
    /* Saving: the chosen slot is written after a frame that shows the
     * memory-stick icon, then the list shows the new save with the icon
     * for a moment before it closes. */
    int write_slot = 0, written_frames = -1;
    /* A question over the list: 1 delete the slot's save, 2 write over it;
     * the cursor on Cancel (confirm_yes 0) or on the action. */
    int confirm = 0, confirm_yes = 0, confirm_lit = -1;
    unsigned int confirm_blink = 0;
    uint32_t delete_button = PSP_CTRL_TRIANGLE;
    if (delete_button & (ui_ok_mask() | ui_cancel_mask())) delete_button = PSP_CTRL_SQUARE;
    while (1) {
        int i;
        ++frame;
        if (cursor < scroll) scroll = cursor;
        if (cursor >= scroll + visible) scroll = cursor - visible + 1;
        if (scroll < 0) scroll = 0;
        if (scroll > SAVE_SLOT_COUNT - visible) scroll = SAVE_SLOT_COUNT - visible;

        ui_frame_begin();
        ui_draw_save_background();
        draw_naraku_window(4.0f, 18.0f, 472.0f, 38.0f, 230);
        {
            const char *prompt;
            size_t prompt_len;
            if (ui_label_text(saving ? UI_L_SAVE_PROMPT : UI_L_LOAD_PROMPT,
                              g_language, &prompt, &prompt_len))
                ui_inventory_name(prompt, prompt_len, 14, 21, 448);
        }
        if (!write_slot && written_frames < 0) ui_draw_status(466.0f, 21.0f);

        draw_naraku_window(4.0f, 60.0f, 472.0f, 207.0f, 225);
        for (i = 0; i < visible; ++i) {
            int slot = scroll + i + 1;
            float y = 65.0f + i * 39.0f;
            int actor = 1;
            uint32_t playtime = 0;
            int exists;
            char slot_text[32];
            if (!meta[slot - 1].state) {
                meta[slot - 1].actor = 1;
                meta[slot - 1].state = save_slot_metadata_kept(slot, &meta[slot - 1].map_id,
                    &meta[slot - 1].x, &meta[slot - 1].y, &meta[slot - 1].playtime,
                    &meta[slot - 1].actor) ? 1 : -1;
            }
            exists = meta[slot - 1].state > 0;
            if (exists) {
                playtime = meta[slot - 1].playtime;
                actor = meta[slot - 1].actor;
            }

            /* As in MZ: every row has the dim item background, a vertical
             * gradient; the cursor row is covered by the blood-red cursor,
             * which blinks (opacity 255 -> 95 -> 255 every 40 frames,
             * Window._updateCursor). */
            draw_vertical_gradient_rect(10.0f, y, 460.0f, 36.0f,
                                        GU_RGBA(32, 32, 32, 128), GU_RGBA(0, 0, 0, 128));
            if (slot - 1 == cursor) {
                int blink = (int)(frame % 40u);
                int alpha = 255 - (blink < 20 ? blink : 40 - blink) * 8;
                draw_vertical_gradient_rect(10.0f, y, 460.0f, 36.0f,
                                            GU_RGBA(58, 9, 18, alpha), GU_RGBA(46, 0, 8, alpha));
            }
            /* In the load list an empty slot cannot be chosen: its label is
             * drawn translucent (grey), like a disabled MZ entry. */
            g_ui_text_alpha = (!saving && !exists) ? 160 : 255;

            if (g_language == 0) {
                snprintf(slot_text, sizeof(slot_text), "file %d", slot);
                ui_inventory_name(slot_text, strlen(slot_text), 16, y + 2, 98);
            } else {
                const char *label;
                size_t label_len;
                if (ui_label_text(UI_L_FILE, g_language, &label, &label_len))
                    ui_inventory_name(label, label_len, 16, y + 2, 60);
                snprintf(slot_text, sizeof(slot_text), "%d", slot);
                ui_inventory_name(slot_text, strlen(slot_text), 82, y + 2, 32);
            }
            g_ui_text_alpha = 255;

            if (exists) {
                char time_text[32];
                void *preview=save_preview_texture(actor);
                if(preview) {
                    bind_texture_8888(preview,32,64);
                    set_pixel_art_texture_state();
                    draw_bound_rect(1,1,CHAR_DST_W,CHAR_DST_H,
                        142,y+2,32.0f*CHAR_DST_W/CHAR_DST_H,32);
                    set_pixel_art_texture_state();
                }
                ui_format_playtime(playtime, time_text, sizeof(time_text));
                ui_inventory_name(time_text, strlen(time_text), 364, y + 2, 102);
            }
        }
        if (write_slot || written_frames >= 0) draw_writing_icon(448.0f, 25.0f, frame);
        if (confirm) {
            char question[96];
            const char *no = save_delete_label(3), *yes = slot_confirm_label(confirm == 1 ? 2 : 3);
            int alpha;
            if (confirm_yes != confirm_lit) { confirm_lit = confirm_yes; confirm_blink = 0; }
            alpha = ui_cursor_blink_alpha(++confirm_blink, confirm_yes ? 500 : 1500);
            snprintf(question, sizeof(question), slot_confirm_label(confirm == 1 ? 0 : 1), cursor + 1);
            draw_naraku_window(30, 95, 420, 92, 255);
            draw_utf8_wrapped(question, strlen(question), 48, 112, 430, 1);
            ui_dialog_button(no, 48, 148, 170, 25, confirm_yes ? 0 : alpha);
            ui_dialog_button(yes, 262, 148, 170, 25, confirm_yes ? alpha : 0);
        }
        ui_frame_end();

        if (write_slot) {
            int slot = write_slot;
            write_slot = 0;
            if (save_to_slot(slot, current_map, current_x, current_y, current_dir)) {
                play_se_async(SE_UI_SAVE_PATH);
                meta[slot - 1].state = 0;           /* show the new save */
                written_frames = 40;
            } else play_se_async(SE_UI_BUZZER_PATH);
            continue;
        }
        if (written_frames >= 0) {
            if (written_frames-- == 0) return 1;
            sceCtrlPeekBufferPositive(&pad, 1);
            prev = pad.Buttons;
            continue;
        }

        sceCtrlPeekBufferPositive(&pad, 1);
        if (confirm) {
            uint32_t pressed = pad.Buttons & ~prev;
            int slot = cursor + 1;
            if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
                confirm_yes = !confirm_yes;
                play_se_async(SE_UI_CURSOR_PATH);
            }
            if (pressed & ui_cancel_mask()) {
                confirm = 0;
                play_se_async(SE_UI_CANCEL_PATH);
            } else if (pressed & ui_ok_mask()) {
                if (!confirm_yes) play_se_async(SE_UI_CANCEL_PATH);
                else if (confirm == 2) write_slot = slot;
                else {
                    char path[192];
                    save_slot_path(slot, path, sizeof(path));
                    if (game_remove(path) == 0 || errno == ENOENT) play_se_async(SE_UI_OK_PATH);
                    else play_se_async(SE_UI_BUZZER_PATH);
                    slot_meta_forget(slot);
                    meta[slot - 1].state = 0;
                }
                confirm = 0;
            }
            prev = pad.Buttons;
            continue;
        }
        {
            uint32_t pressed = pad.Buttons & ~prev;
            if (pressed & delete_button) {
                if (meta[cursor].state > 0) {
                    confirm = 1; confirm_yes = 0;
                    play_se_async(SE_UI_CURSOR_PATH);
                } else play_se_async(SE_UI_BUZZER_PATH);
            }
            if (pressed & PSP_CTRL_UP) {
                cursor = (cursor + SAVE_SLOT_COUNT - 1) % SAVE_SLOT_COUNT;
                play_se_async(SE_UI_CURSOR_PATH);
            }
            if (pressed & PSP_CTRL_DOWN) {
                cursor = (cursor + 1) % SAVE_SLOT_COUNT;
                play_se_async(SE_UI_CURSOR_PATH);
            }
            if (pressed & ui_page_mask(PSP_CTRL_LTRIGGER)) {
                cursor -= visible; if (cursor < 0) cursor = 0;
                play_se_async(SE_UI_CURSOR_PATH);
            }
            if (pressed & ui_page_mask(PSP_CTRL_RTRIGGER)) {
                cursor += visible; if (cursor >= SAVE_SLOT_COUNT) cursor = SAVE_SLOT_COUNT - 1;
                play_se_async(SE_UI_CURSOR_PATH);
            }
            if (pressed & ui_ok_mask()) {
                int slot = cursor + 1;
                if (saving) {
                    if (meta[slot - 1].state > 0) {
                        confirm = 2; confirm_yes = 0;
                        play_se_async(SE_UI_CURSOR_PATH);
                    } else write_slot = slot;
                } else if (save_slot_exists(slot) && loaded && load_from_slot(slot, loaded)) {
                    play_se_async(SE_UI_LOAD_PATH);
                    return 1;
                } else {
                    play_se_async(SE_UI_BUZZER_PATH);
                }
            }
            if (pressed & ui_cancel_mask()) {
                play_se_async(SE_UI_CANCEL_PATH);
                return 0;
            }
        }
        prev = pad.Buttons;
    }
}

static const char *title_path_for_language(int lang)
{
    if (lang == 1) return TITLE_JA_PATH;
    if (lang == 2) return TITLE_ZHCN_PATH;
    if (lang == 3) return TITLE_ZHTW_PATH;
    return TITLE_EN_PATH;
}

typedef struct {
    uint32_t held;
    int fresh;
    unsigned long long next;
} MenuNav;

static int menu_nav_step(MenuNav *nav,uint32_t buttons,unsigned long long now)
{
    uint32_t direction=buttons & (PSP_CTRL_UP|PSP_CTRL_DOWN);
    int step;
    nav->fresh = 0;
    if(!direction || direction==(PSP_CTRL_UP|PSP_CTRL_DOWN)) {
        nav->held=0;nav->next=0;return 0;
    }
    step=direction==PSP_CTRL_UP?-1:1;
    if(direction!=nav->held) {
        nav->held=direction;nav->fresh=1;nav->next=now+400000;return step;
    }
    if(nav->next && now>=nav->next) {
        nav->next=now+100000;return step;
    }
    return 0;
}

/* Held repeat stops at an edge; only a fresh press can wrap. */
static int menu_nav_cursor(int cursor, int rows, int step, int fresh)
{
    int next = cursor + step;
    if (next < 0) return fresh ? rows - 1 : 0;
    if (next >= rows) return fresh ? 0 : rows - 1;
    return next;
}

static void ui_title_label(int id, float y)
{
    const char *text, *p, *end;
    size_t len;
    int width = 0;
    if (!ui_label_text(id, g_language, &text, &len)) return;
    p = text; end = text + len;
    while (p < end) {
        uint32_t cp = utf8_next_cp(&p, end);
        const uint8_t *rec = font_find_glyph(cp);
        if (!rec) rec = font_find_glyph((uint32_t)'?');
        width += rec ? rec[7] : 10;
    }
    draw_utf8_wrapped(text, len, 130.0f - width * 0.75f / 2.0f, y, 234, 1);
}

/* Read the save list's slot headers and the other actors' frames while the
 * title is up, so the list opens at once later. */
static void save_list_preload(void)
{
    int slot, actor;
    for (slot = 1; slot <= SAVE_SLOT_COUNT; ++slot)
        if (save_slot_metadata_kept(slot, NULL, NULL, NULL, NULL, &actor) && actor != 1)
            save_preview_texture(actor);
}

/* Returns 1 = new game, 2 = loaded save. */
static int ui_title_scene(ProgressState *loaded)
{
    SceCtrlData pad;
    uint32_t prev = 0;
    int cursor = 0;
    int continue_ok = any_save_slots();
    MenuNav nav;
    save_list_preload();
    void *title = NULL;
    int loaded_lang = -1;
    const int rows = 4;
    const uint32_t nav_mask = PSP_CTRL_UP | PSP_CTRL_DOWN;
    set_bgm_track(TITLE_BGM_PATH);

    /* Ignore directions already held when entering the title, then allow
     * fresh presses, direction changes and the original 24/6-frame repeat. */
    sceCtrlPeekBufferPositive(&pad, 1);
    prev = pad.Buttons;
    nav.held = pad.Buttons & nav_mask;
    nav.next = 0;

    while (1) {
        if (loaded_lang != g_language || !title) {
            if (title) free(title);
            title = load_exact_file(title_path_for_language(g_language), PIC_TEX_BYTES);
            loaded_lang = g_language;
        }

        sceCtrlPeekBufferPositive(&pad, 1);
        {
            uint32_t pressed = pad.Buttons & ~prev;

            int step = menu_nav_step(&nav,pad.Buttons,sceKernelGetSystemTimeWide());
            if(step) {
                int next = menu_nav_cursor(cursor, rows, step, nav.fresh);
                /* Without a save, Continue cannot be chosen: passed over. */
                if (next == 1 && !continue_ok)
                    next = menu_nav_cursor(next, rows, step, nav.fresh);
                if (next != cursor) {
                    cursor = next;
                    play_se_async(SE_UI_CURSOR_PATH);
                }
            }

            if (pressed & ui_ok_mask()) {
                if (cursor == 0) {
                    play_se_async(SE_UI_OK_PATH);
                    if (title) free(title);
                    set_bgm_track(BGM_PATH);
                    return 1;
                }
                if (cursor == 1) {
                    if (!continue_ok) {
                        /* Original-style disabled command feedback: the row
                         * stays grey and X produces only the buzzer SE. */
                        play_se_async(SE_UI_BUZZER_PATH);
                        goto title_draw;
                    }
                    if (ui_save_load_scene(0, 0, 0, 0, 0, loaded)) {
                        if (title) free(title);
                        set_bgm_track(BGM_PATH);
                        return 2;
                    }
                    continue_ok = any_save_slots();
                    sceCtrlPeekBufferPositive(&pad, 1);
                    prev = pad.Buttons;
                    nav.held = pad.Buttons & nav_mask;
                    nav.next = 0;
                    continue;
                }
                if (cursor == 2) {
                    play_se_async(SE_UI_OK_PATH);
                    ui_options_scene();
                    continue_ok = any_save_slots();   /* saves may be deleted there */
                    sceCtrlPeekBufferPositive(&pad, 1);
                    prev = pad.Buttons;
                    nav.held = pad.Buttons & nav_mask;
                    nav.next = 0;
                    continue;
                }
                if (cursor == 3) {
                    play_se_async(SE_UI_OK_PATH);
                    if (title) free(title);
                    /* Let main own the actual process shutdown.  0.6.4 called
                     * sceKernelExitGame() here, then fell through as if this
                     * were a loaded save when the emulator returned from the
                     * syscall. */
                    return 0;
                }
            }
        }
title_draw:
        prev = pad.Buttons;
        ui_frame_begin();
        if (title)
            draw_texture_alpha(title, 512, 512, 480, 272, 0, 0, 480, 272, 255);

        /* Closer to the original PC title: compact four-row menu at lower
         * left, while keeping the PSP font readable at native 480x272. */
        /* Black outer/inner edges and a thin red frame, as in Window.png.
         * Keep the current readable PSP dimensions. */
        draw_solid_rect(18, 145, 224, 123, 0, 0, 0, 255);
        draw_solid_rect(19, 146, 222, 121, 190, 0, 0, 255);
        draw_solid_rect(21, 148, 218, 117, 0, 0, 0, 255);
        draw_solid_rect(22, 149, 216, 115, 28, 28, 28, 235);
        {
            int row;
            for (row = 0; row < rows; ++row)
                draw_solid_rect(26, 151 + row * 27, 208, 25,
                                row == cursor ? 65 : 0, 0, 0,
                                row == cursor ? 225 : 100);
        }
        ui_title_label(UI_L_NEW_GAME, 151);
        ui_title_label(UI_L_CONTINUE, 178);
        ui_title_label(UI_L_SETTINGS, 205);
        ui_title_label(UI_L_SHUTDOWN, 232);
        if (!continue_ok)
            draw_solid_rect(28, 180, 204, 23, 0, 0, 0, 120);
        ui_frame_end();

    }
}
