/* Screen effects that are not in the original (docs/ui_ideas.md), switched
 * by Options > Screen effects (on by default):
 *   - (own switch, Options > Heartbeat light, leds.inc) the green Power
 *     light beats with Enri's heart during a chase (the "Enemy" music,
 *     bgm_exact_1000, or the killer on screen), and with the heart monitor
 *     in the item menu;
 *   - the item menu shows a faint heart monitor trace behind the list,
 *     calm normally and racing during a chase;
 *   - for a few frames after a map is entered, faint lines of interference
 *     cross the picture, as if the signal slipped;
 *   - the message window flinches with a screen shake (font_text.inc), and
 *     the game behind the item menu is dimmed further (inventory.inc).
 * Part of main.c: included there in order, not a standalone unit. */

static int g_screen_fx = 1;
static float g_chase_level;          /* 0 calm .. 1 chased */
static float g_heart_phase;          /* 0..1, one beat */
static int g_fx_interference;        /* frames left, set when a map loads */
static uint32_t g_fx_seed = 12345u;

static int chase_music_playing(void)
{
    return strstr(g_bgm_path, "bgm_exact_1000") != NULL;
}

/* The killer S-003 (the event with his sprite on each map) counts as a
 * chase while he is on screen, music or not. world_draw.inc notes the frame
 * it last drew him. */
static unsigned int g_killer_seen_frame;
static int g_killer_seen;
static int is_killer_event(int map_id, int id)
{
    static const unsigned char killer[][2] = {
        {24, 3}, {25, 3}, {27, 1}, {32, 23}, {33, 46}, {34, 51}, {35, 7}, {36, 16},
        {39, 7}, {47, 6}, {48, 22}, {49, 28}, {50, 10}, {51, 4}, {52, 5}, {53, 15},
        {62, 2}, {78, 4}
    };
    size_t i;
    for (i = 0; i < sizeof killer / sizeof killer[0]; ++i)
        if (killer[i][0] == map_id && killer[i][1] == id) return 1;
    return 0;
}

static void note_killer_drawn(int map_id, int id, float foot_x, float foot_y)
{
    if (is_killer_event(map_id, id) && foot_x > -24.0f && foot_x < SCREEN_W + 24.0f &&
        foot_y > 0.0f && foot_y < SCREEN_H + 80.0f) {
        g_killer_seen_frame = g_world_render_frames;
        g_killer_seen = 1;
    }
}

/* When Enri is killed her heart stops at the deadly blow (VM_OP_SE in
 * vm_interpreter.inc); on Map027, after Map023's secret death (vm_hanging_tick
 * there), it races until then. load_map() clears both. */
static int g_heart_racing;
static int g_heart_stopped;

static float heart_bpm(void)
{
    return 68.0f + 62.0f * g_chase_level;
}

/* Once per game frame (world_frame.inc). */
static void screen_fx_tick(void)
{
    int killer = g_killer_seen && g_world_render_frames - g_killer_seen_frame < 3;
    /* Once the demonification has begun (switch 802, Map076: the second
     * ending's path) Enri is no longer afraid: her heart stays calm, in a
     * chase as in the item menu. */
    float target = ((chase_music_playing() || killer) && !g_switches[802]) || g_heart_racing ? 1.0f : 0.0f;
    if (g_heart_stopped) { leds_set(!g_led_heartbeat); return; }
    if (g_chase_level < target) { g_chase_level += 1.0f / 45.0f; if (g_chase_level > target) g_chase_level = target; }
    else if (g_chase_level > target) { g_chase_level -= 1.0f / 150.0f; if (g_chase_level < target) g_chase_level = target; }
    g_heart_phase += heart_bpm() / (60.0f * 60.0f);
    if (g_heart_phase >= 1.0f) g_heart_phase -= 1.0f;
    /* The light goes dark while chased and flashes on each double thump;
     * calm, it stays on as usual. */
    if (g_led_heartbeat && g_chase_level >= 0.5f) {
        float p = g_heart_phase;
        leds_set(p < 0.11f || (p >= 0.19f && p < 0.30f));
    } else {
        leds_set(1);
    }
}

/* Height of the trace at t (0..1 of a beat): P wave, QRS, T wave. */
static float ecg_wave(float t)
{
    if (t > 0.06f && t < 0.14f) return 2.5f * sinf((t - 0.06f) / 0.08f * 3.14159f);
    if (t >= 0.17f && t < 0.19f) return -3.0f * (t - 0.17f) / 0.02f;
    if (t >= 0.19f && t < 0.22f) return -3.0f + 19.0f * (t - 0.19f) / 0.03f;
    if (t >= 0.22f && t < 0.25f) return 16.0f - 22.0f * (t - 0.22f) / 0.03f;
    if (t >= 0.25f && t < 0.28f) return -6.0f + 6.0f * (t - 0.25f) / 0.03f;
    if (t > 0.38f && t < 0.54f) return 4.0f * sinf((t - 0.38f) / 0.16f * 3.14159f);
    return 0.0f;
}

/* A sweeping monitor trace across [x0, x0 + w] around baseline y: drawn
 * up to the sweep head, fading behind it. frame counts menu frames. */
static void draw_heart_monitor(float x0, float y, float w, unsigned int frame)
{
    enum { STEP = 2 };
    int n = (int)(w / STEP), i, head;
    float beats_on_screen = 2.0f + 2.0f * g_chase_level;
    ColorVertex *v;
    if (n < 2) return;
    head = (int)(frame * 3u) % n;
    /* The Power light flashes as the sweep draws each spike. */
    if (g_led_heartbeat) {
        float th = (float)head / (float)n * beats_on_screen;
        th -= floorf(th);
        leds_set(th >= 0.17f && th < 0.30f);
        g_led_menu_driven = 1;
    }
    if (!g_screen_fx) return;
    v = (ColorVertex *)sceGuGetMemory((size_t)n * sizeof(ColorVertex));
    for (i = 0; i < n; ++i) {
        float t = (float)i / (float)n * beats_on_screen;
        int age = (head - i + n) % n;            /* 0 at the head */
        int a = 150 - age * 150 / n;
        t -= floorf(t);
        v[i].color = GU_RGBA(220, 30, 40, a < 0 ? 0 : a);
        v[i].x = x0 + i * STEP;
        v[i].y = y - ecg_wave(t);
        v[i].z = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDrawArray(GU_LINE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, n, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
    /* The bright dot of the sweep head. */
    draw_solid_rect(v[head].x - 1.0f, v[head].y - 1.0f, 3.0f, 3.0f, 255, 90, 90, 230);
}

/* The memory-stick icon shown while a save is written and just after:
 * a small card with a blinking access light. */
static void draw_writing_icon(float x, float y, unsigned int frame)
{
    /* A floppy disk, 16 x 16: dark body with its top right corner cut,
     * the metal shutter (with its slot) at the top, the label below. */
    y += 3.0f;
    draw_solid_rect(x, y, 13, 3, 40, 40, 52, 240);
    draw_solid_rect(x, y + 3, 16, 13, 40, 40, 52, 240);
    draw_solid_rect(x + 3, y, 8, 6, 170, 170, 182, 255);
    draw_solid_rect(x + 8, y + 1, 2, 4, 40, 40, 52, 255);
    draw_solid_rect(x + 3, y + 9, 10, 7, 222, 222, 228, 255);
    draw_solid_rect(x + 4, y + 11, 8, 1, 150, 150, 162, 255);
    draw_solid_rect(x + 4, y + 13, 8, 1, 150, 150, 162, 255);
    y -= 3.0f;
    if ((frame / 6u) % 2u == 0u)
        draw_solid_rect(x + 18, y + 16, 5, 5, 255, 60, 40, 255);
}

static uint32_t fx_rand(void)
{
    g_fx_seed = g_fx_seed * 1664525u + 1013904223u;
    return g_fx_seed >> 8;
}

/* Over everything but the HUD, as the new map fades in: it waits while the
 * screen is still fully black. */
static void draw_map_interference(int black_alpha)
{
    int i, bands;
    if (g_fx_interference <= 0 || black_alpha >= 255) return;
    --g_fx_interference;
    if (!g_screen_fx) return;
    bands = 2 + (int)(fx_rand() % 4u);
    for (i = 0; i < bands; ++i) {
        float y = (float)(fx_rand() % SCREEN_H);
        float h = 1.0f + (float)(fx_rand() % 3u);
        int v = 120 + (int)(fx_rand() % 120u);
        int a = 25 + (int)(fx_rand() % 70u) * g_fx_interference / 8;
        draw_solid_rect(0.0f, y, SCREEN_W, h, v, v, v, a);
    }
    /* one darker rolling bar */
    draw_solid_rect(0.0f, (float)((g_fx_interference * 37) % SCREEN_H), SCREEN_W, 10.0f, 0, 0, 0, 40);
}
