/* Controller input and language selection.
 * Part of main.c: included there in order, not a standalone unit. */

/* ------------------------------------------------------------------------- */
/* Input / language                                                          */
/* ------------------------------------------------------------------------- */

/* PPSSPP can report no buttons during the very first frame after launch.
 * Sample a short startup window so SELECT/TRIANGLE are reliable. */
static uint32_t read_boot_hotkeys(void)
{
    SceCtrlData pad;
    uint32_t seen = 0;
    int i;

    /* A quarter of a second: a button held while the game starts is seen
     * on the first sample, and the screen is black until the title. */
    for (i = 0; i < 15; ++i) {
        sceCtrlPeekBufferPositive(&pad, 1);
        seen |= pad.Buttons;
        sceDisplayWaitVblankStart();
    }
    return seen;
}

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

/* Options > Debug mode: 0 the build's default (on in test builds), 1 off,
 * 2 on. */
static int g_debug_setting;
#ifdef NARAKU_DEBUG_DEFAULT_ON
#define DEBUG_MODE_DEFAULT 1
#else
#define DEBUG_MODE_DEFAULT 0
#endif
static int debug_mode_on(void)
{
    return g_debug_setting ? g_debug_setting == 2 : DEBUG_MODE_DEFAULT;
}

static void config_defaults(void)
{
    g_language = 0;
    g_always_dash = 0;
    g_bgm_volume = 75;
    g_se_volume = 75;
    g_window_opacity = 195;
    g_map5_key_migration_done = 1;
    g_config_valid = 0;
    g_move_mode = MOVE_BOTH;
    g_overdrive_level = 0;
    g_debug_setting = 0;
    buttons_default();
}

static void save_config(void);

static int load_config(void)
{
    FILE *f;
    unsigned char b[16];
    size_t n;
    config_defaults();
    f = fopen(CONFIG_PATH, "rb");
    if (!f) return 0;
    n = fread(b, 1, sizeof(b), f);
    fclose(f);

    if (n >= 10 && memcmp(b, "NPS9", 4) == 0) {
        if (b[4] <= 4) g_language = (int)b[4];
        g_always_dash = b[5] ? 1 : 0;
        g_bgm_volume = b[6] <= 100 ? (int)b[6] : 75;
        g_se_volume = b[7] <= 100 ? (int)b[7] : 75;
        g_window_opacity = b[8] >= 64 ? (int)b[8] : 195;
        g_map5_key_migration_done = b[9] ? 1 : 0;
        if (n >= 14) g_move_mode = b[13] < MOVE_MODES ? (int)b[13] : MOVE_BOTH;
        if (n >= 15) g_overdrive_level = b[14] <= 3 ? (int)b[14] : 0;
        if (n >= 16) g_debug_setting = b[15] <= 2 ? (int)b[15] : 0;
        if (n >= 10 + ACTION_COUNT) buttons_from_config(b + 10);
        g_config_valid = 1;
        return 1;
    }
    if (n >= 10 && memcmp(b, "NPS8", 4) == 0) {
        if (b[4] <= 4) g_language = (int)b[4];
        g_always_dash = b[5] ? 1 : 0;
        g_bgm_volume = b[6] <= 100 ? (int)b[6] : 75;
        g_se_volume = b[7] <= 100 ? (int)b[7] : 75;
        g_window_opacity = b[8] >= 64 ? (int)b[8] : 195;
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
        g_window_opacity = b[8] >= 64 ? (int)b[8] : 195;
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
    unsigned char b[16];
    memset(b, 0, sizeof(b));
    memcpy(b, "NPS9", 4);
    b[4] = (unsigned char)g_language;
    b[5] = (unsigned char)(g_always_dash ? 1 : 0);
    b[6] = (unsigned char)g_bgm_volume;
    b[7] = (unsigned char)g_se_volume;
    b[8] = (unsigned char)g_window_opacity;
    b[9] = (unsigned char)(g_map5_key_migration_done ? 1 : 0);
    {
        int a;
        for (a = 0; a < ACTION_COUNT; ++a) b[10 + a] = (unsigned char)(g_button_map[a] + 1);
        b[13] = (unsigned char)g_move_mode;
        b[14] = (unsigned char)g_overdrive_level;
        b[15] = (unsigned char)g_debug_setting;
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

static void save_language(int lang)
{
    if (lang < 0) lang = 0;
    if (lang > 4) lang = 4;
    g_language = lang;
    save_config();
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

static int choose_language(int selected)
{
    SceCtrlData pad;
    uint32_t prev = 0;
    const char *names[5] = {
        "English",
        "Japanese",
        "Simplified Chinese",
        "Traditional Chinese",
        "Russian"
    };

    if (selected < 0 || selected > 4) selected = 0;
    pspDebugScreenInit();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    while (1) {
        int i;
        pspDebugScreenClear();
        pspDebugScreenSetXY(0, 1);
        pspDebugScreenPrintf("NARAKU PSP 1.7.8\n\n");
        pspDebugScreenPrintf("Choose language:\n\n");

        for (i = 0; i < 5; ++i)
            pspDebugScreenPrintf("%c %s\n", i == selected ? '>' : ' ', names[i]);

        pspDebugScreenPrintf("\nD-PAD: select   X: confirm\n");

        sceCtrlPeekBufferPositive(&pad, 1);
        {
            uint32_t pressed = pad.Buttons & ~prev;
            if (pressed & PSP_CTRL_UP) selected = (selected + 4) % 5;
            if (pressed & PSP_CTRL_DOWN) selected = (selected + 1) % 5;
            if (pressed & PSP_CTRL_CROSS) {
                save_language(selected);
                do {
                    sceCtrlPeekBufferPositive(&pad, 1);
                    sceDisplayWaitVblankStart();
                } while (pad.Buttons & PSP_CTRL_CROSS);
                return selected;
            }
        }
        prev = pad.Buttons;
        sceDisplayWaitVblankStart();
    }
}

