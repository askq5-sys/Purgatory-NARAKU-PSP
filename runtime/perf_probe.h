/* Timers and counters for the perf HUD (NARAKU_PERF_HUD builds only).
 * Included early so every module can probe; without the option the macros
 * expand to nothing and the EBOOT is unchanged. runtime/perf_hud.inc shows
 * the values once per second. */
#ifndef NARAKU_PERF_PROBE_H
#define NARAKU_PERF_PROBE_H

#include "diag_log.h"

/* Logging formats lines on the audio and picture threads' stacks too. */
#ifdef NARAKU_DIAG_LOG
#define DIAG_STACK_EXTRA 0x2000
#else
#define DIAG_STACK_EXTRA 0
#endif

#ifdef NARAKU_PERF_HUD
/* Pictures shown: from cache or prefetch (hit), after waiting for a running
 * prefetch (wait), read on the spot (miss); slowest Show Picture and
 * slowest message text build in the last second, in microseconds.
 * Sound effects: the longest delay in the last second from asking for one
 * to its first sound (file open and first read), and how many were lost
 * since startup because no audio channel was free or the file failed. */
static unsigned int g_perf_pic_hit, g_perf_pic_wait, g_perf_pic_miss;
static unsigned int g_perf_pic_us_max, g_perf_text_us_max;
static volatile unsigned int g_perf_se_us_max, g_perf_se_lost;
/* Audio decoding (music and sound effects together): time spent in the
 * NAUD decoder in the last second, and the longest one read (a music read
 * is one 92.9 ms buffer). The audio threads run above the game thread, so
 * this is CPU time a frame can lose. */
static volatile unsigned int g_perf_decode_us_sum, g_perf_decode_us_max;
/* Game thread only: the longest wait for the GE to finish a frame in the
 * last second, and the files opened and the time spent opening and reading
 * files in the last second. Audio threads read in the background and are
 * not counted here. */
static unsigned int g_perf_ge_us_max, g_perf_io_opens, g_perf_io_us;
static unsigned int g_perf_cpu_us_max, g_perf_frame_opens, g_perf_frame_io_us, g_perf_frame_ge_us;
static SceUID g_perf_main_thid;
#ifdef NARAKU_DIAG_LOG
static unsigned int g_diag_open_lines;   /* opens logged in this second */
static unsigned int g_diag_failed_lines; /* failed opens logged in this second */
#endif

static FILE *perf_fopen(const char *path, const char *mode)
{
    unsigned long long t0 = sceKernelGetSystemTimeWide();
    FILE *f = fopen(path, mode);
    unsigned int us = (unsigned int)(sceKernelGetSystemTimeWide() - t0);
    int main_thread = g_perf_main_thid && sceKernelGetThreadId() == g_perf_main_thid;
    if (main_thread) {
        ++g_perf_io_opens;
        ++g_perf_frame_opens;
        g_perf_io_us += us;
        g_perf_frame_io_us += us;
    }
#ifdef NARAKU_DIAG_LOG
    /* Every game-thread open, and failed or slow ones on any thread; at
     * most 40 lines a second so a file opened every frame cannot flood. */
    if (!f ? g_diag_failed_lines++ < 40 : ((main_thread || us > 30000) && g_diag_open_lines++ < 40)) {
        diag_logf("open %s %u.%u ms %s (%s)", f ? "ok" : "FAILED", us / 1000, us % 1000 / 100, path, mode);
    }
#endif
    return f;
}

static size_t perf_fread(void *buffer, size_t size, size_t count, FILE *f)
{
    unsigned long long t0 = sceKernelGetSystemTimeWide();
    size_t n = fread(buffer, size, count, f);
    if (g_perf_main_thid && sceKernelGetThreadId() == g_perf_main_thid) {
        unsigned int us = (unsigned int)(sceKernelGetSystemTimeWide() - t0);
        g_perf_io_us += us;
        g_perf_frame_io_us += us;
    }
    return n;
}
#define fopen perf_fopen
#define fread perf_fread
/* Wait for the GE to finish the frame, timing the wait. */
#define PERF_GE_SYNC() do { \
        unsigned long long ge_t0_ = sceKernelGetSystemTimeWide(); \
        sceGuSync(0, 0); \
        g_perf_frame_ge_us = (unsigned int)(sceKernelGetSystemTimeWide() - ge_t0_); \
        if (g_perf_frame_ge_us > g_perf_ge_us_max) g_perf_ge_us_max = g_perf_frame_ge_us; \
    } while (0)
#define PERF_COUNT(counter) (++(counter))
#ifdef NARAKU_DIAG_LOG
/* Log a timed step (PERF_TIME_BEGIN) when it took longer than limit_us. */
#define PERF_TIME_LOG(name, limit_us, fmt, ...) do { \
        unsigned int us_ = (unsigned int)(sceKernelGetSystemTimeWide() - perf_t0_##name); \
        if (us_ > (limit_us)) diag_logf(fmt " %u.%u ms", __VA_ARGS__, us_ / 1000, us_ % 1000 / 100); \
    } while (0)
#else
#define PERF_TIME_LOG(name, limit_us, fmt, ...) do { } while (0)
#endif
#define PERF_TIME_BEGIN(name) unsigned long long perf_t0_##name = sceKernelGetSystemTimeWide()
#define PERF_TIME_END(name, max) do { \
        unsigned int us_ = (unsigned int)(sceKernelGetSystemTimeWide() - perf_t0_##name); \
        if (us_ > (max)) (max) = us_; \
    } while (0)
#else
#define PERF_GE_SYNC() sceGuSync(0, 0)
#define PERF_COUNT(counter) ((void)0)
#define PERF_TIME_BEGIN(name) do { } while (0)
#define PERF_TIME_END(name, max) do { } while (0)
#define PERF_TIME_LOG(name, limit_us, fmt, ...) do { } while (0)
#endif

#endif
