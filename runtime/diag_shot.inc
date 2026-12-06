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

static void diag_shot_save(void)
{
    static uint8_t row[SCREEN_W * 3];
    uint8_t header[54];
    char path[96];
    void *top = NULL;
    int width = 0, format = 0, y, x;
    FILE *f = NULL;
    unsigned int image = SCREEN_W * 3 * SCREEN_H;

    sceGuSync(0, 0);
    sceDisplayGetFrameBuf(&top, &width, &format, PSP_DISPLAY_SETBUF_IMMEDIATE);
    if (!top || width <= 0 || format != PSP_DISPLAY_PIXEL_FORMAT_8888) {
        DIAG_LOG("screenshot: unexpected frame buffer (format %d)", format);
        return;
    }
    for (; g_diag_shot_number < 1000 && !f; ++g_diag_shot_number) {
        FILE *probe;
        snprintf(path, sizeof(path), DIAG_SHOT_DIR "shot_%03d.bmp", g_diag_shot_number);
        probe = fopen(path, "rb");
        if (probe) { fclose(probe); continue; }
        f = fopen(path, "wb");
    }
    if (!f) {
        DIAG_LOG("screenshot: could not create a file");
        return;
    }
    memset(header, 0, sizeof(header));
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
    fwrite(header, 1, sizeof(header), f);
    for (y = SCREEN_H - 1; y >= 0; --y) {
        const uint32_t *src = (const uint32_t *)((uintptr_t)top | 0x40000000u) + (size_t)y * (size_t)width;
        for (x = 0; x < SCREEN_W; ++x) {
            uint32_t p = src[x];                      /* A B G R */
            row[x * 3 + 0] = (uint8_t)(p >> 16);
            row[x * 3 + 1] = (uint8_t)(p >> 8);
            row[x * 3 + 2] = (uint8_t)p;
        }
        fwrite(row, 1, sizeof(row), f);
    }
    fclose(f);
    DIAG_LOG("screenshot saved: %s", path);
}

/* After a frame is shown. */
static void diag_shot_poll(void)
{
    SceCtrlData pad;
    unsigned int now;
    if (sceCtrlPeekBufferPositive(&pad, 1) <= 0) return;
    now = pad.Buttons & DIAG_SHOT_BUTTONS;
    if (now == DIAG_SHOT_BUTTONS && g_diag_shot_last_buttons != DIAG_SHOT_BUTTONS) diag_shot_save();
    g_diag_shot_last_buttons = now;
}
#else
#define diag_shot_poll() ((void)0)
#endif
