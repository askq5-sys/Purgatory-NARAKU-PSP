/* The green Power light beats with Enri's heart during a chase (see
 * screen_fx.inc), switchable in Options. Not in the original.
 *
 * Only kernel code may switch the lights, so they are driven by a small
 * kernel module, naraku_led.prx (led_prx/), which sits next to the EBOOT and
 * is loaded at start. Custom firmware allows a homebrew to load it; if it is
 * missing or refused, the game runs as before and never calls into it. */
int naraku_led_set(int on);          /* led_prx/NarakuLed.S */

static int g_leds_ready;
static int g_led_heartbeat = 1;      /* Options > Heartbeat light */
static volatile int g_led_want = 1;  /* what the game asks for */

/* Switching the light is a request to the system controller that can hold
 * the caller for tens of milliseconds, so the game never makes it on its
 * own thread: this low-priority thread follows g_led_want instead. */
static int leds_thread(SceSize args, void *argp)
{
    int shown = 1;
    (void)args; (void)argp;
    for (;;) {
        int want = g_led_want;
        if (want != shown) { shown = want; naraku_led_set(want); }
        sceKernelDelayThread(4000);
    }
    return 0;
}

static void leds_init(void)
{
    SceUID mod = sceKernelLoadModule(ROOT "naraku_led.prx", 0, NULL);
    int status = 0, started = -1;
    if (mod >= 0) started = sceKernelStartModule(mod, 0, NULL, &status, NULL);
    g_leds_ready = mod >= 0 && started >= 0;
    if (g_leds_ready) {
        SceUID th = sceKernelCreateThread("NARAKU LED", leds_thread, 0x30, 0x1000, PSP_THREAD_ATTR_USER, NULL);
        if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) g_leds_ready = 0;
    }
    DIAG_LOG("lights module: %s (%x, %x)", g_leds_ready ? "loaded" : "not loaded",
             (unsigned int)mod, (unsigned int)started);
}

/* Asks for the Power light on or off; leds_thread switches it. */
static void leds_set(int on)
{
    g_led_want = on ? 1 : 0;
}

/* Menus: the light rests (on) unless the menu drove it this frame (the item
 * menu's heart monitor, screen_fx.inc). Asked once a frame, at its end, so
 * the light never flickers on in between. */
static int g_led_menu_driven;
static void leds_menu_frame_done(void)
{
    if (!g_led_menu_driven) leds_set(1);
    g_led_menu_driven = 0;
}
