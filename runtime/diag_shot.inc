/* Screenshots for PSP testing (diagnostic builds only).
 * Part of main.c: included there in order, not a standalone unit.
 *
 * Press L and R together: the frame on screen is saved as
 * shot_NNN.bmp next to EBOOT.PBP and the log says so, so a tester can send
 * a picture of a graphics problem instead of a photo of the screen. */
#ifdef NARAKU_DIAG_LOG
#define DIAG_SHOT_BUTTONS (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)
#define DIAG_SHOT_DIR "ms0:/PSP/GAME/" NARAKU_GAME_DIR "/"

static unsigned int g_diag_shot_last_buttons;
static int g_diag_shot_number;
static volatile int g_diag_shot_busy;

/* The file is written by a low-priority thread, so the game does not stop
 * for the memory stick while a screenshot is saved. */
static int diag_shot_writer(SceSize args, void *argp)
{
    uint8_t *bmp = *(uint8_t **)argp;
    unsigned int size = 54u + SCREEN_W * 3u * SCREEN_H;
    char path[96];
    FILE *f = NULL;
    (void)args;
    for (; g_diag_shot_number < 1000 && !f; ++g_diag_shot_number) {
        FILE *probe;
        snprintf(path, sizeof(path), DIAG_SHOT_DIR "shot_%03d.bmp", g_diag_shot_number);
        probe = fopen(path, "rb");
        if (probe) { fclose(probe); continue; }
        f = fopen(path, "wb");
    }
    if (f) {
        fwrite(bmp, 1, size, f);
        fclose(f);
        DIAG_LOG("screenshot saved: %s", path);
    } else {
        DIAG_LOG("screenshot: could not create a file");
    }
    free(bmp);
    g_diag_shot_busy = 0;
    sceKernelExitDeleteThread(0);
    return 0;
}

static void diag_shot_save(void)
{
    uint8_t *bmp, *header;
    void *top = NULL;
    int width = 0, format = 0, y, x;
    unsigned int image = SCREEN_W * 3 * SCREEN_H;
    SceUID thread;

    if (g_diag_shot_busy) return;
    sceGuSync(0, 0);
    sceDisplayGetFrameBuf(&top, &width, &format, PSP_DISPLAY_SETBUF_IMMEDIATE);
    if (!top || width <= 0 || format != PSP_DISPLAY_PIXEL_FORMAT_8888) {
        DIAG_LOG("screenshot: unexpected frame buffer (format %d)", format);
        return;
    }
    bmp = (uint8_t *)malloc(54 + image);
    if (!bmp) {
        DIAG_LOG("screenshot: no memory");
        return;
    }
    header = bmp;
    memset(header, 0, 54);
    header[0] = 'B'; header[1] = 'M';
#define PUT32(at, v) do { uint32_t v_ = (uint32_t)(v); header[at] = (uint8_t)v_; header[at + 1] = (uint8_t)(v_ >> 8); \
        header[at + 2] = (uint8_t)(v_ >> 16); header[at + 3] = (uint8_t)(v_ >> 24); } while (0)
    PUT32(2, 54 + image);
    PUT32(10, 54);
    PUT32(14, 40);
    PUT32(18, SCREEN_W);
    PUT32(22, SCREEN_H);
    header[26] = 1;
    header[28] = 24;
    PUT32(34, image);
#undef PUT32
    for (y = 0; y < SCREEN_H; ++y) {
        const uint32_t *src = (const uint32_t *)((uintptr_t)top | 0x40000000u) + (size_t)y * (size_t)width;
        uint8_t *row = bmp + 54 + (size_t)(SCREEN_H - 1 - y) * SCREEN_W * 3;
        for (x = 0; x < SCREEN_W; ++x) {
            uint32_t p = src[x];                      /* A B G R */
            row[x * 3 + 0] = (uint8_t)(p >> 16);
            row[x * 3 + 1] = (uint8_t)(p >> 8);
            row[x * 3 + 2] = (uint8_t)p;
        }
    }
    g_diag_shot_busy = 1;
    thread = sceKernelCreateThread("diag_shot", diag_shot_writer, 0x30, 0x2000, PSP_THREAD_ATTR_USER, NULL);
    if (thread < 0 || sceKernelStartThread(thread, sizeof(bmp), &bmp) < 0) {
        if (thread >= 0) sceKernelDeleteThread(thread);
        free(bmp);
        g_diag_shot_busy = 0;
        DIAG_LOG("screenshot: no thread");
    }
}

/* After a frame is shown. */
static void diag_shot_poll(void)
{
    SceCtrlData pad;
    unsigned int now;
    if (!g_debug_tools || sceCtrlPeekBufferPositive(&pad, 1) <= 0) return;
    now = pad.Buttons & DIAG_SHOT_BUTTONS;
    if (now == DIAG_SHOT_BUTTONS && g_diag_shot_last_buttons != DIAG_SHOT_BUTTONS) diag_shot_save();
    g_diag_shot_last_buttons = now;
}
#else
#define diag_shot_poll() ((void)0)
#endif
