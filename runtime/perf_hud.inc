/* Frame-time counter for hardware measurements (NARAKU_PERF_HUD builds).
 * Part of main.c: included there in order, not a standalone unit.
 *
 * "work" is the time from the previous vertical blank to the moment the GE
 * finished the next world frame: game logic, scripts and drawing together.
 * Above 16.7 ms the frame misses a vblank and the game drops below 60 FPS.
 * The second line shows the slowest music read in the last second and how
 * many reads since startup took longer than a buffer plays (audible gaps),
 * pictures shown since startup as cache hit / waited for prefetch / read on
 * the spot, the slowest Show Picture and the slowest message text build in
 * the last second, and the longest sound effect delay in the last second
 * with the sound effects lost since startup (runtime/perf_probe.h).
 * The third line shows the CPU clock, the longest CPU part of a frame (all
 * before the wait for the GE), the longest wait for the GE to finish
 * drawing a frame, the files the game thread opened in the last second and
 * the time it spent opening and reading them, and the share of the last
 * second the audio threads spent decoding music and sounds. Together with
 * "work" this tells whether a slow frame is CPU, GE or memory stick time.
 * The map number helps to report where something happened; menus (title,
 * inventory, save/load) count as their own frames and show "Menu".
 * "heap" is the memory malloc hands out now and the most it has taken from
 * the system so far (fragmentation included). The SDK reserves its heap from
 * all free memory at startup, so the kernel's free-memory count says nothing
 * about how close a map comes to the PSP-1000 limit; this does.
 * Without the build option every function is empty and the EBOOT is unchanged. */
#ifdef NARAKU_PERF_HUD
#include <malloc.h>
static unsigned long long g_perf_after_vblank, g_perf_window_start;
static unsigned int g_perf_frames, g_perf_work_sum, g_perf_work_max;
static int g_perf_map_id;   /* the place of the last frame, for the map label */
/* The readout's last values, per HUD_* field, and the extra parts of some. */
static unsigned int g_hud_v[HUD_FIELDS], g_hud_work_max, g_hud_heap_peak, g_hud_pic[3],
                    g_hud_se_lost, g_hud_io_opens;
static int g_hud_ready;
static char g_perf_text[96], g_perf_text2[96], g_perf_text3[80];
static int g_perf_text_len, g_perf_text2_len, g_perf_text3_len;
static unsigned int g_perf_heap_peak;
#ifdef NARAKU_DIAG_LOG
static unsigned int g_perf_slow_lines;   /* slow frames logged in this second */

/* GE time per layer of the world frame (diagnostic log). Every other second
 * one frame waits for the GE after each layer, so the time between marks is
 * that layer's drawing; the frame is logged as "ge layers". */
enum { GE_CLEAR, GE_TILES_LOW, GE_ACTORS, GE_TILES_HIGH, GE_EFFECTS, GE_PICS_LOW,
       GE_A1, GE_FOG, GE_PICS_HIGH, GE_OVERLAYS, GE_HUD, GE_LAYERS };
static const char *const g_ge_layer_names[GE_LAYERS] = {
    "clear+parallax", "tiles low", "actors", "tiles high", "balloon+tone",
    "pictures low", "A1", "fog", "pictures high", "text+fades", "hud"
};
static int g_ge_probe_frame, g_ge_probe_next;
static unsigned long long g_ge_probe_t;
static unsigned int g_ge_probe_us[GE_LAYERS];
static void diag_ge_begin(void)
{
    g_ge_probe_frame = g_ge_probe_next;
    g_ge_probe_next = 0;
    if (g_ge_probe_frame) {
        memset(g_ge_probe_us, 0, sizeof(g_ge_probe_us));
        g_ge_probe_t = sceKernelGetSystemTimeWide();
    }
}
static void diag_ge_mark(int layer)
{
    unsigned long long now;
    if (!g_ge_probe_frame) return;
    sceGuFinish();
    sceGuSync(0, 0);
    now = sceKernelGetSystemTimeWide();
    g_ge_probe_us[layer] += (unsigned int)(now - g_ge_probe_t);
    sceGuStart(GU_DIRECT, gu_list);
    g_ge_probe_t = sceKernelGetSystemTimeWide();
}
static void diag_ge_end(int map_id)
{
    char line[320];
    int i, n;
    if (!g_ge_probe_frame) return;
    g_ge_probe_frame = 0;
    n = snprintf(line, sizeof(line), "ge layers Map%d (ms):", map_id);
    for (i = 0; i < GE_LAYERS && n > 0 && n < (int)sizeof(line); ++i)
        n += snprintf(line + n, sizeof(line) - (size_t)n, " %s %u.%u%s", g_ge_layer_names[i],
                      g_ge_probe_us[i] / 1000, g_ge_probe_us[i] % 1000 / 100, i + 1 < GE_LAYERS ? "," : "");
    diag_logf("%s", line);
}
#define DIAG_GE_BEGIN() diag_ge_begin()
#define DIAG_GE_MARK(layer) diag_ge_mark(layer)
#define DIAG_GE_END(map_id) diag_ge_end(map_id)
#else
#define DIAG_GE_BEGIN() ((void)0)
#define DIAG_GE_MARK(layer) ((void)0)
#define DIAG_GE_END(map_id) ((void)0)
#endif

static void perf_after_vblank(void)
{
    if (!g_perf_main_thid) g_perf_main_thid = sceKernelGetThreadId();
    g_perf_after_vblank = sceKernelGetSystemTimeWide();
    if (!g_perf_window_start) g_perf_window_start = g_perf_after_vblank;
}

static void perf_frame_done(int map_id)
{
    unsigned long long now = sceKernelGetSystemTimeWide();
    unsigned int work, elapsed;
    if (!g_perf_after_vblank) return;
    work = (unsigned int)(now - g_perf_after_vblank);
    g_perf_work_sum += work;
    if (work > g_perf_work_max) g_perf_work_max = work;
    {
        /* CPU part: everything before the wait for the GE. */
        unsigned int cpu = work > g_perf_frame_ge_us ? work - g_perf_frame_ge_us : 0;
        if (cpu > g_perf_cpu_us_max) g_perf_cpu_us_max = cpu;
#ifdef NARAKU_DIAG_LOG
        if (work > 50000u && g_perf_slow_lines < 10) {
            ++g_perf_slow_lines;
            diag_logf("slow frame %s%d: work %u ms = cpu %u + ge %u; files %u opened, %u ms io",
                      map_id > 0 ? "Map" : "Menu ", map_id > 0 ? map_id : 0,
                      work / 1000, cpu / 1000, g_perf_frame_ge_us / 1000,
                      g_perf_frame_opens, g_perf_frame_io_us / 1000);
        }
#endif
    }
    g_perf_frame_opens = g_perf_frame_io_us = g_perf_frame_ge_us = 0;
    g_perf_map_id = map_id;
    ++g_perf_frames;
    elapsed = (unsigned int)(now - g_perf_window_start);
    if (elapsed >= 1000000u) {
        unsigned int fps10 = (unsigned int)((unsigned long long)g_perf_frames * 10000000ull / elapsed);
        unsigned int avg = g_perf_work_sum / g_perf_frames;
        char place[8];
        struct mallinfo mi = mallinfo();
        if (map_id > 0) snprintf(place, sizeof(place), "Map%03d", map_id % 1000);
        else memcpy(place, "Menu", 5);
        unsigned int heap = (unsigned int)mi.uordblks;
        if ((unsigned int)mi.arena > g_perf_heap_peak) g_perf_heap_peak = (unsigned int)mi.arena;
        g_perf_text_len = snprintf(g_perf_text, sizeof(g_perf_text),
            "%s FPS %u.%u work %u.%u/%u.%u ms heap %u/%u KB", place,
            fps10 / 10, fps10 % 10, avg / 1000, avg % 1000 / 100,
            g_perf_work_max / 1000, g_perf_work_max % 1000 / 100,
            heap / 1024, g_perf_heap_peak / 1024);
        g_perf_text2_len = snprintf(g_perf_text2, sizeof(g_perf_text2),
            "music %u.%ums gaps %u pic %u/%u/%u %ums text %ums se %ums/%u",
            g_perf_bgm_read_max / 1000, g_perf_bgm_read_max % 1000 / 100, g_perf_bgm_late,
            g_perf_pic_hit, g_perf_pic_wait, g_perf_pic_miss,
            g_perf_pic_us_max / 1000, g_perf_text_us_max / 1000,
            g_perf_se_us_max / 1000, g_perf_se_lost);
        {
            /* tenths of a percent of the window */
            unsigned int share = (unsigned int)((unsigned long long)g_perf_decode_us_sum * 1000ull / elapsed);
            /* The on-screen readout, field by field (perf_hud_draw). */
            g_hud_v[HUD_FPS] = fps10;
            g_hud_v[HUD_WORK] = avg; g_hud_work_max = g_perf_work_max;
            g_hud_v[HUD_HEAP] = heap / 1024; g_hud_heap_peak = g_perf_heap_peak / 1024;
            g_hud_v[HUD_MUSIC] = g_perf_bgm_read_max;
            g_hud_v[HUD_GAPS] = g_perf_bgm_late;
            g_hud_v[HUD_PIC] = g_perf_pic_us_max;
            g_hud_pic[0] = g_perf_pic_hit; g_hud_pic[1] = g_perf_pic_wait; g_hud_pic[2] = g_perf_pic_miss;
            g_hud_v[HUD_TEXT] = g_perf_text_us_max;
            g_hud_v[HUD_SE] = g_perf_se_us_max; g_hud_se_lost = g_perf_se_lost;
            g_hud_v[HUD_MHZ] = (unsigned int)scePowerGetCpuClockFrequency();
            g_hud_v[HUD_CPU] = g_perf_cpu_us_max;
            g_hud_v[HUD_GE] = g_perf_ge_us_max;
            g_hud_v[HUD_IO] = g_perf_io_us; g_hud_io_opens = g_perf_io_opens;
            g_hud_v[HUD_AUDIO] = share;
            g_hud_ready = 1;
            g_perf_text3_len = snprintf(g_perf_text3, sizeof(g_perf_text3),
                "%dMHz cpu %ums ge %ums io %u/%ums audio %u.%u%%",
                scePowerGetCpuClockFrequency(),
                g_perf_cpu_us_max / 1000, g_perf_ge_us_max / 1000,
                g_perf_io_opens, g_perf_io_us / 1000, share / 10, share % 10);
            if (g_perf_text3_len < 0) g_perf_text3_len = 0;
            if (g_perf_text3_len >= (int)sizeof(g_perf_text3)) g_perf_text3_len = (int)sizeof(g_perf_text3) - 1;
        }
        g_perf_bgm_read_max = g_perf_pic_us_max = g_perf_text_us_max = g_perf_se_us_max = 0;
        g_perf_decode_us_sum = g_perf_decode_us_max = 0;
        g_perf_ge_us_max = g_perf_io_opens = g_perf_io_us = g_perf_cpu_us_max = 0;
        if (g_perf_text2_len < 0) g_perf_text2_len = 0;
        if (g_perf_text2_len >= (int)sizeof(g_perf_text2)) g_perf_text2_len = (int)sizeof(g_perf_text2) - 1;
        if (g_perf_text_len < 0) g_perf_text_len = 0;
        if (g_perf_text_len >= (int)sizeof(g_perf_text)) g_perf_text_len = (int)sizeof(g_perf_text) - 1;
#ifdef NARAKU_DIAG_LOG
        diag_logf("%.*s | %.*s | %.*s", g_perf_text_len, g_perf_text, g_perf_text2_len, g_perf_text2,
                  g_perf_text3_len, g_perf_text3);
        g_perf_slow_lines = 0;
        g_diag_open_lines = g_diag_failed_lines = 0;
        {
            static int every_other;
            g_ge_probe_next = (every_other ^= 1) && g_debug_tools;
        }
#endif
        g_perf_frames = g_perf_work_sum = g_perf_work_max = 0;
        g_perf_window_start = now;
    }
}

/* One field of the readout as text ("Map030", "FPS 59.9", ...). */
static int perf_hud_field(int f, char *out, size_t n)
{
    unsigned int v = g_hud_v[f];
    switch (f) {
    case HUD_MAP:
        return g_perf_map_id > 0 ? snprintf(out, n, "Map%03d", g_perf_map_id % 1000)
                                 : snprintf(out, n, "Menu");
    case HUD_FPS:   return snprintf(out, n, "FPS %u.%u", v / 10, v % 10);
    case HUD_WORK:  return snprintf(out, n, "work %u.%u/%u.%u ms", v / 1000, v % 1000 / 100,
                                    g_hud_work_max / 1000, g_hud_work_max % 1000 / 100);
    case HUD_HEAP:  return snprintf(out, n, "heap %u/%u KB", v, g_hud_heap_peak);
    case HUD_MUSIC: return snprintf(out, n, "music %u.%ums", v / 1000, v % 1000 / 100);
    case HUD_GAPS:  return snprintf(out, n, "gaps %u", v);
    case HUD_PIC:   return snprintf(out, n, "pic %u/%u/%u %ums", g_hud_pic[0], g_hud_pic[1], g_hud_pic[2], v / 1000);
    case HUD_TEXT:  return snprintf(out, n, "text %ums", v / 1000);
    case HUD_SE:    return snprintf(out, n, "se %ums/%u", v / 1000, g_hud_se_lost);
    case HUD_MHZ:   return snprintf(out, n, "%uMHz", v);
    case HUD_CPU:   return snprintf(out, n, "cpu %ums", v / 1000);
    case HUD_GE:    return snprintf(out, n, "ge %ums", v / 1000);
    case HUD_IO:    return snprintf(out, n, "io %u/%ums", g_hud_io_opens, v / 1000);
    case HUD_AUDIO: return snprintf(out, n, "audio %u.%u%%", v / 10, v % 10);
    }
    return 0;
}

static float perf_hud_text_width(const char *t)
{
    float w = 0.0f;
    while (*t) {
        const uint8_t *rec = font_find_glyph(utf8_next_cp(&t, t + strlen(t)));
        if (rec) w += rec[7] * 0.75f;   /* as draw_utf8_wrapped() draws */
    }
    return w;
}

/* The fields chosen in Options > Debug > On-screen readout, as many to a
 * line as fit (up to three lines). No box behind them, so nothing of the
 * game is hidden: a black shadow one pixel down and right keeps the text
 * readable on light ground. */
static void perf_hud_draw(void)
{
    char lines[3][160], field[48];
    float widths[3] = {0, 0, 0}, box_w = 0.0f;
    int f, line = 0, count = 0;
    if (!g_hud_fields) return;
    lines[0][0] = lines[1][0] = lines[2][0] = 0;
    for (f = 0; f < HUD_FIELDS && line < 3; ++f) {
        float w;
        if (!((g_hud_fields >> f) & 1u)) continue;
        if (f != HUD_MAP && !g_hud_ready) continue;
        if (perf_hud_field(f, field, sizeof(field)) <= 0) continue;
        w = perf_hud_text_width(field);
        if (widths[line] > 0.0f && widths[line] + 6.0f + w > (float)SCREEN_W - 8.0f) {
            if (++line == 3) break;
        }
        if (widths[line] > 0.0f) {
            strncat(lines[line], " ", sizeof(lines[line]) - strlen(lines[line]) - 1);
            widths[line] += perf_hud_text_width(" ");
        }
        strncat(lines[line], field, sizeof(lines[line]) - strlen(lines[line]) - 1);
        widths[line] += w;
        ++count;
    }
    if (!count) return;
    if (line == 3) line = 2;
    for (f = 0; f <= line; ++f) if (widths[f] > box_w) box_w = widths[f];
    for (f = 0; f <= line; ++f) {
        char shadow[168];
        snprintf(shadow, sizeof(shadow), "\\c[15]%.159s", lines[f]);   /* palette 15: black */
        draw_utf8_wrapped(shadow, strlen(shadow), 5.0f, 3.0f + 14.0f * (float)f, box_w + 13.0f, 1);
        draw_utf8_wrapped(lines[f], strlen(lines[f]), 4.0f, 2.0f + 14.0f * (float)f, box_w + 12.0f, 1);
    }
}
#else
#define DIAG_GE_BEGIN() ((void)0)
#define DIAG_GE_MARK(layer) ((void)0)
#define DIAG_GE_END(map_id) ((void)0)
static inline void perf_after_vblank(void) {}
static inline void perf_frame_done(int map_id) { (void)map_id; }
static inline void perf_hud_draw(void) {}
#endif
