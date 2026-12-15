/* Controller input and settings.
 * Part of main.c: included there in order, not a standalone unit. */

/* ------------------------------------------------------------------------- */
/* Input / settings                                                          */
/* ------------------------------------------------------------------------- */

/* Button settings (Options > Controls). Each action has one button, an
 * index into g_button_bits; the defaults are the original layout. The four
 * directions of the stick (or of the d-pad) are buttons too when the
 * movement setting leaves them free (runtime/pad_input.h). With Always
 * Dash on, Dash has no button: its button is free for the other actions
 * (Dash keeps it in mind and takes it, or a free one, back later). L and R
 * also turn pages in the inventory and the save list unless an action
 * uses them (ui_page_mask). */
enum { ACTION_CONFIRM, ACTION_CANCEL, ACTION_DASH, ACTION_COUNT };
enum { BUTTON_CROSS, BUTTON_CIRCLE, BUTTON_TRIANGLE, BUTTON_SQUARE,
       BUTTON_L, BUTTON_R, BUTTON_SELECT, BUTTON_START,
       BUTTON_STICK_UP, BUTTON_STICK_RIGHT, BUTTON_STICK_DOWN, BUTTON_STICK_LEFT,
       BUTTON_DPAD_UP, BUTTON_DPAD_RIGHT, BUTTON_DPAD_DOWN, BUTTON_DPAD_LEFT,
       BUTTON_COUNT };
static const uint32_t g_button_bits[BUTTON_COUNT] = {
    PSP_CTRL_CROSS, PSP_CTRL_CIRCLE, PSP_CTRL_TRIANGLE, PSP_CTRL_SQUARE,
    PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER, PSP_CTRL_SELECT, PSP_CTRL_START,
    PAD_STICK_UP, PAD_STICK_RIGHT, PAD_STICK_DOWN, PAD_STICK_LEFT,
    PAD_DPAD_UP, PAD_DPAD_RIGHT, PAD_DPAD_DOWN, PAD_DPAD_LEFT
};
static const unsigned char g_button_defaults[ACTION_COUNT] = { BUTTON_CROSS, BUTTON_CIRCLE, BUTTON_R };
static unsigned char g_button_map[ACTION_COUNT] = { BUTTON_CROSS, BUTTON_CIRCLE, BUTTON_R };

static int action_active(int action)
{
    return !(action == ACTION_DASH && g_always_dash);
}

static int button_allowed(int action, int button)
{
    (void)action;
    if (button < 0 || button >= BUTTON_COUNT) return 0;
    if (button >= BUTTON_STICK_UP && button <= BUTTON_STICK_LEFT) return g_move_mode == MOVE_DPAD;
    if (button >= BUTTON_DPAD_UP && button <= BUTTON_DPAD_LEFT) return g_move_mode == MOVE_STICK;
    return 1;
}

/* An active action other than except that has button, or -1. */
static int button_holder(int button, int except)
{
    int a;
    for (a = 0; a < ACTION_COUNT; ++a)
        if (a != except && action_active(a) && g_button_map[a] == button) return a;
    return -1;
}

/* The first button action may use that no other active action has, not
 * counting skip; its default when it is free. */
static int button_free_for(int action, int skip)
{
    int b = g_button_defaults[action];
    if (button_allowed(action, b) && b != skip && button_holder(b, action) < 0) return b;
    for (b = 0; b < BUTTON_COUNT; ++b)
        if (button_allowed(action, b) && b != skip && button_holder(b, action) < 0) return b;
    return g_button_defaults[action];
}

/* Give action the button; an active action that had it takes the old
 * button of this one, or the first free button it may use. */
static void button_assign(int action, int button)
{
    int other, old = g_button_map[action];
    if (!button_allowed(action, button)) return;
    other = button_holder(button, action);
    g_button_map[action] = (unsigned char)button;
    if (other >= 0) {
        if (button_allowed(other, old) && old != button && button_holder(old, other) < 0)
            g_button_map[other] = (unsigned char)old;
        else
            g_button_map[other] = (unsigned char)button_free_for(other, button);
    }
}

/* Next allowed button for action in direction step (+1 or -1). */
static int button_cycle(int action, int step)
{
    int b = g_button_map[action], i;
    for (i = 0; i < BUTTON_COUNT; ++i) {
        b = (b + step + BUTTON_COUNT) % BUTTON_COUNT;
        if (button_allowed(action, b)) return b;
    }
    return g_button_map[action];
}

static void buttons_default(void)
{
    memcpy(g_button_map, g_button_defaults, sizeof(g_button_map));
}

/* Always Dash switched: when Dash gets a button again and another action
 * took its old one meanwhile, it takes its default or a free button. */
static void always_dash_set(int on)
{
    g_always_dash = on ? 1 : 0;
    if (!g_always_dash &&
        (!button_allowed(ACTION_DASH, g_button_map[ACTION_DASH]) ||
         button_holder(g_button_map[ACTION_DASH], ACTION_DASH) >= 0))
        g_button_map[ACTION_DASH] = (unsigned char)button_free_for(ACTION_DASH, -1);
}

/* A new movement setting: an action on a direction that now moves goes
 * back to its default button (or a free one). */
static void move_mode_set(int mode)
{
    int a;
    if (mode < 0 || mode >= MOVE_MODES) mode = MOVE_BOTH;
    g_move_mode = mode;
    for (a = 0; a < ACTION_COUNT; ++a) {
        if (button_allowed(a, g_button_map[a])) continue;
        if (action_active(a)) button_assign(a, g_button_defaults[a]);
        else g_button_map[a] = g_button_defaults[a];
    }
}

/* Stored as button + 1 (0, as in older settings files, is the default).
 * Read after Always Dash and the movement setting. */
static void buttons_from_config(const unsigned char *b)
{
    int a;
    buttons_default();
    for (a = 0; a < ACTION_COUNT; ++a)
        if (b[a] && button_allowed(a, b[a] - 1)) g_button_map[a] = (unsigned char)(b[a] - 1);
    for (a = 0; a < ACTION_COUNT; ++a)
        if (action_active(a) && button_holder(g_button_map[a], a) >= 0) { buttons_default(); return; }
}

/* Options > Debug: writing naraku_log.txt, the readout at the top of the
 * screen (each of its fields on or off: g_hud_fields, bit per HUD_*) and
 * L + R screenshots. All off for players; test builds start with all on. */
enum {
    HUD_MAP, HUD_FPS, HUD_WORK, HUD_HEAP, HUD_MUSIC, HUD_GAPS, HUD_PIC,
    HUD_TEXT, HUD_SE, HUD_MHZ, HUD_CPU, HUD_GE, HUD_IO, HUD_AUDIO, HUD_FIELDS
};
#define HUD_ALL ((1u << HUD_FIELDS) - 1u)
static int g_debug_log_on, g_debug_shots_on;
static unsigned int g_hud_fields;
static void debug_defaults(void)
{
#ifdef NARAKU_DEBUG_DEFAULT_ON
    g_debug_log_on = g_debug_shots_on = 1;
    g_hud_fields = HUD_ALL;
#else
    g_debug_log_on = g_debug_shots_on = 0;
    g_hud_fields = 0;
#endif
}

static void config_defaults(void)
{
    g_language = 0;
    g_always_dash = 0;
    g_bgm_volume = 75;
    g_se_volume = 75;
    g_map5_key_migration_done = 1;
    g_config_valid = 0;
    g_move_mode = MOVE_DPAD;
    stick_defaults();
    debug_defaults();
    g_screen_fx = 1;
    g_led_heartbeat = 1;
    buttons_default();
}

static void save_config(void);
static uint32_t ui_dash_mask(void);

static int load_config(void)
{
    FILE *f;
    unsigned char b[28];
    size_t n;
    config_defaults();
    g_pad_dash_bits = ui_dash_mask;     /* running by tilt presses Dash */
    f = fopen(CONFIG_PATH, "rb");
    if (!f) return 0;
    n = fread(b, 1, sizeof(b), f);
    fclose(f);

    if (n >= 10 && memcmp(b, "NPS9", 4) == 0) {
        if (b[4] <= 4) g_language = (int)b[4];
        g_always_dash = b[5] ? 1 : 0;
        g_bgm_volume = b[6] <= 100 ? (int)b[6] : 75;
        g_se_volume = b[7] <= 100 ? (int)b[7] : 75;
        g_map5_key_migration_done = b[9] ? 1 : 0;
        if (n >= 14) g_move_mode = b[13] < MOVE_MODES ? (int)b[13] : MOVE_BOTH;
        if (n >= 27 && (b[24] & 1)) {                  /* Options > Debug */
            g_debug_log_on = !!(b[24] & 2);
            g_debug_shots_on = !!(b[24] & 4);
            g_hud_fields = ((unsigned int)b[25] | (unsigned int)b[26] << 8) & HUD_ALL;
        }
        if (n >= 15) g_screen_fx = b[14] != 1;   /* 0 (unset) or 2: on */
        if (n >= 17) g_led_heartbeat = b[16] != 1;   /* likewise */
        if (n >= 24 && b[18]) {                       /* the analog stick */
            g_stick_dead = b[18] >= 8 && b[18] <= 120 ? (int)b[18] : PAD_STICK_DEAD;
            g_stick_shape = b[19] == 2 ? STICK_CIRCLE : STICK_CROSS;
            g_stick_diag = b[20] != 1;
            g_stick_run = b[21] >= 64 && b[21] <= 124 ? (int)b[21] : 0;
            g_stick_cx = b[22] >= 88 && b[22] <= 168 ? (int)b[22] - 128 : 0;
            g_stick_cy = b[23] >= 88 && b[23] <= 168 ? (int)b[23] - 128 : 0;
        }
        if (n >= 10 + ACTION_COUNT) buttons_from_config(b + 10);
        g_config_valid = 1;
        return 1;
    }
    if (n >= 10 && memcmp(b, "NPS8", 4) == 0) {
        if (b[4] <= 4) g_language = (int)b[4];
        g_always_dash = b[5] ? 1 : 0;
        g_bgm_volume = b[6] <= 100 ? (int)b[6] : 75;
        g_se_volume = b[7] <= 100 ? (int)b[7] : 75;
        /* Old test saves may have picked the invisible Red Key.  Keep the
         * migration pending across restarts until Map005 is actually loaded. */
        g_map5_key_migration_done = 0;
        g_config_valid = 1;
        save_config();
        return 1;
    }
    if (n >= 10 && memcmp(b, "NPS7", 4) == 0) {
        /* 0.6.0/0.6.1 could accidentally persist Japanese/Chinese while the
         * title was still English.  Migrate once to an English baseline,
         * preserving the user's other option values.  From NPS8 onward the
         * language is a normal persistent user preference. */
        g_language = 0;
        g_always_dash = b[5] ? 1 : 0;
        g_bgm_volume = b[6] <= 100 ? (int)b[6] : 75;
        g_se_volume = b[7] <= 100 ? (int)b[7] : 75;
        g_map5_key_migration_done = 0;
        g_config_valid = 1;
        save_config();
        return 1;
    }
    if (n >= 5 && memcmp(b, "NPS6", 4) == 0) {
        g_language = 0;
        g_map5_key_migration_done = 0;
        g_config_valid = 1;
        save_config();
        return 1;
    }
    return 0;
}

static void save_config(void)
{
    FILE *f;
    unsigned char b[28];
    memset(b, 0, sizeof(b));
    memcpy(b, "NPS9", 4);
    b[4] = (unsigned char)g_language;
    b[5] = (unsigned char)(g_always_dash ? 1 : 0);
    b[6] = (unsigned char)g_bgm_volume;
    b[7] = (unsigned char)g_se_volume;
    b[8] = WINDOW_OPACITY;   /* was the window opacity option */
    b[9] = (unsigned char)(g_map5_key_migration_done ? 1 : 0);
    {
        int a;
        for (a = 0; a < ACTION_COUNT; ++a) b[10 + a] = (unsigned char)(g_button_map[a] + 1);
        b[13] = (unsigned char)g_move_mode;
        b[14] = (unsigned char)(g_screen_fx ? 2 : 1);   /* screen effects */
        b[24] = (unsigned char)(1 | (g_debug_log_on ? 2 : 0) | (g_debug_shots_on ? 4 : 0));
        b[25] = (unsigned char)(g_hud_fields & 0xFF);
        b[26] = (unsigned char)(g_hud_fields >> 8);
        b[16] = (unsigned char)(g_led_heartbeat ? 2 : 1);   /* heartbeat light */
        b[18] = (unsigned char)g_stick_dead;                /* the analog stick */
        b[19] = (unsigned char)(g_stick_shape == STICK_CIRCLE ? 2 : 1);
        b[20] = (unsigned char)(g_stick_diag ? 2 : 1);
        b[21] = (unsigned char)g_stick_run;
        b[22] = (unsigned char)(g_stick_cx + 128);
        b[23] = (unsigned char)(g_stick_cy + 128);
    }
    f = fopen(CONFIG_PATH, "wb");
    if (!f) return;
    fwrite(b, 1, sizeof(b), f);
    fclose(f);
    g_config_valid = 1;
}

static int load_saved_language(void)
{
    load_config();
    return g_config_valid ? g_language : -1;
}

static uint32_t ui_ok_mask(void)
{
    return g_button_bits[g_button_map[ACTION_CONFIRM]];
}

static uint32_t ui_cancel_mask(void)
{
    return g_button_bits[g_button_map[ACTION_CANCEL]];
}

static uint32_t ui_dash_mask(void)
{
    return g_always_dash ? 0 : g_button_bits[g_button_map[ACTION_DASH]];
}

/* L and R as page keys, unless Confirm or Cancel / Menu uses them. */
static uint32_t ui_page_mask(uint32_t pages)
{
    return pages & ~(ui_ok_mask() | ui_cancel_mask());
}
