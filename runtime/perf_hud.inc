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

static void perf_hud_draw(void)
{
#ifdef NARAKU_HUD_HIDDEN
    return;   /* measured and logged, not drawn */
#endif
    if (!g_debug_tools || g_perf_text_len <= 0) return;
    draw_solid_rect(0.0f, 0.0f, (float)SCREEN_W, 44.0f, 0, 0, 0, 170);
    draw_utf8_wrapped(g_perf_text, (size_t)g_perf_text_len, 4.0f, 2.0f, (float)SCREEN_W - 4.0f, 1);
    if (g_perf_text2_len > 0)
        draw_utf8_wrapped(g_perf_text2, (size_t)g_perf_text2_len, 4.0f, 16.0f, (float)SCREEN_W - 4.0f, 1);
    if (g_perf_text3_len > 0)
        draw_utf8_wrapped(g_perf_text3, (size_t)g_perf_text3_len, 4.0f, 30.0f, (float)SCREEN_W - 4.0f, 1);
}
#else
#define DIAG_GE_BEGIN() ((void)0)
#define DIAG_GE_MARK(layer) ((void)0)
#define DIAG_GE_END(map_id) ((void)0)
static inline void perf_after_vblank(void) {}
static inline void perf_frame_done(int map_id) { (void)map_id; }
static inline void perf_hud_draw(void) {}
#endif
