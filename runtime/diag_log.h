/* Diagnostic log for hardware testing (NARAKU_DIAG_LOG builds, which also
 * turn on the perf HUD). Every thread appends lines to a RAM ring buffer;
 * a writer thread appends the buffer to naraku_log.txt next to EBOOT.PBP
 * once a second, so the game thread never waits for the memory stick to
 * log. The previous run's log is kept as naraku_log_prev.txt.
 *
 * What is logged: the build, firmware, clocks and memory at startup; every
 * startup step; once a second the HUD values (FPS, frame work, CPU and GE
 * time, files, music, pictures, text, sound effects, audio decoding, heap);
 * each slow frame with its parts; every file the game thread opens (and
 * failed or slow opens on any thread) with its time; map loads, pictures
 * read from the memory stick, slow message text and lost sound effects.
 * Without the option DIAG_LOG(...) expands to nothing. */
#ifndef NARAKU_DIAG_LOG_H
#define NARAKU_DIAG_LOG_H

#ifdef NARAKU_DIAG_LOG
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <psppower.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifndef NARAKU_BUILD_ID
#define NARAKU_BUILD_ID "unknown"
#endif

#define DIAG_RING_BYTES (128 * 1024)
#define DIAG_LOG_PATH "ms0:/PSP/GAME/" NARAKU_GAME_DIR "/naraku_log.txt"
#define DIAG_PREV_PATH "ms0:/PSP/GAME/" NARAKU_GAME_DIR "/naraku_log_prev.txt"

/* Options > Debug mode turns the log, the perf HUD and screenshots on or
 * off at run time (runtime/input.inc keeps the choice). Until the settings
 * are read at startup lines are kept, then dropped if it is off; the log
 * file is started only when it is on. */
static volatile int g_debug_tools = 1, g_diag_decided, g_diag_rotated;
/* L + R screenshots, on their own: Options > Debug mode can keep them
 * without the log and the perf HUD (runtime/input.inc). */
static volatile int g_debug_shots = 1;

static char g_diag_ring[DIAG_RING_BYTES];
static unsigned int g_diag_head, g_diag_tail, g_diag_dropped;
static SceUID g_diag_sema = -1, g_diag_main_thid;
static unsigned long long g_diag_t0;
static char g_diag_out[DIAG_RING_BYTES];

static void diag_logf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void diag_logf(const char *fmt, ...)
{
    char line[320];
    unsigned long long ms;
    int n, head;
    va_list ap;
    if (g_diag_sema < 0 || !g_debug_tools) return;
    ms = (sceKernelGetSystemTimeWide() - g_diag_t0) / 1000ull;
    n = snprintf(line, sizeof(line), "%6u.%03u %c ", (unsigned int)(ms / 1000), (unsigned int)(ms % 1000),
                 sceKernelGetThreadId() == g_diag_main_thid ? 'M' : 'a');
    va_start(ap, fmt);
    head = vsnprintf(line + n, sizeof(line) - (size_t)n - 1, fmt, ap);
    va_end(ap);
    if (head < 0) head = 0;
    n += head;
    if (n > (int)sizeof(line) - 2) n = (int)sizeof(line) - 2;
    line[n++] = '\n';
    sceKernelWaitSema(g_diag_sema, 1, NULL);
    if (g_diag_head - g_diag_tail + (unsigned int)n > DIAG_RING_BYTES) {
        ++g_diag_dropped;
    } else {
        int i;
        for (i = 0; i < n; ++i) g_diag_ring[(g_diag_head + (unsigned int)i) % DIAG_RING_BYTES] = line[i];
        g_diag_head += (unsigned int)n;
    }
    sceKernelSignalSema(g_diag_sema, 1);
}

static void diag_flush(void)
{
    unsigned int n = 0, dropped;
    SceUID fd;
    sceKernelWaitSema(g_diag_sema, 1, NULL);
    while (g_diag_tail != g_diag_head && n < sizeof(g_diag_out))
        g_diag_out[n++] = g_diag_ring[g_diag_tail++ % DIAG_RING_BYTES];
    dropped = g_diag_dropped;
    g_diag_dropped = 0;
    sceKernelSignalSema(g_diag_sema, 1);
    if (dropped) {
        char note[64];
        int k = snprintf(note, sizeof(note), "(log buffer full: %u lines lost)\n", dropped);
        if (k > 0 && n + (unsigned int)k <= sizeof(g_diag_out)) {
            memcpy(g_diag_out + n, note, (size_t)k);
            n += (unsigned int)k;
        }
    }
    if (!n) return;
    fd = sceIoOpen(DIAG_LOG_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd < 0) return;
    sceIoWrite(fd, g_diag_out, n);
    sceIoClose(fd);
}

/* Options > Debug mode > Delete logs: this run's log and the previous one;
 * what is still waiting to be written goes with them. 1 if any was there. */
static int diag_delete_logs(void)
{
    int removed = 0;
    if (g_diag_sema >= 0) {
        sceKernelWaitSema(g_diag_sema, 1, NULL);
        g_diag_tail = g_diag_head;
        g_diag_dropped = 0;
        sceKernelSignalSema(g_diag_sema, 1);
    }
    if (sceIoRemove(DIAG_LOG_PATH) >= 0) removed = 1;
    if (sceIoRemove(DIAG_PREV_PATH) >= 0) removed = 1;
    return removed;
}

static int diag_writer_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    for (;;) {
        sceKernelDelayThread(1000000);
        if (g_diag_decided && g_debug_tools) diag_flush();
    }
    return 0;
}

static void diag_start(void)
{
    SceUID thid;
    unsigned int fw = (unsigned int)sceKernelDevkitVersion();
    g_diag_t0 = sceKernelGetSystemTimeWide();
    g_diag_main_thid = sceKernelGetThreadId();
    g_diag_sema = sceKernelCreateSema("naraku_log", 0, 1, 1, NULL);
    if (g_diag_sema < 0) return;
    diag_logf("NARAKU PSP diagnostic log, build %s (%s %s)", NARAKU_BUILD_ID, __DATE__, __TIME__);
    diag_logf("options: compressed assets %s, swizzled textures %s",
#ifdef NARAKU_COMPRESSED_ASSETS
              "on",
#else
              "off",
#endif
#ifdef NARAKU_SWIZZLE_TEXTURES
              "on"
#else
              "off"
#endif
              );
    diag_logf("firmware %x.%x%x, cpu %d MHz, bus %d MHz, free memory %d KB (largest block %d KB)",
              (fw >> 24) & 0xF, (fw >> 16) & 0xF, (fw >> 8) & 0xF,
              scePowerGetCpuClockFrequency(), scePowerGetBusClockFrequency(),
              sceKernelTotalFreeMemSize() / 1024, sceKernelMaxFreeMemSize() / 1024);
    diag_logf("battery %d%%, external power %s",
              scePowerGetBatteryLifePercent(), scePowerIsPowerOnline() ? "yes" : "no");
    thid = sceKernelCreateThread("naraku_log", diag_writer_thread, 0x19, 0x2000, PSP_THREAD_ATTR_USER, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
    else diag_logf("log writer thread failed: %x", (unsigned int)thid);
}

/* Debug mode on or off; at_boot is the choice read from the settings. The
 * first time it is on, the last log is kept as naraku_log_prev.txt. */
static void diag_set_enabled(int on, int at_boot)
{
    if (on && !g_diag_rotated) {
        sceIoRemove(DIAG_PREV_PATH);
        sceIoRename(DIAG_LOG_PATH, DIAG_PREV_PATH);
        g_diag_rotated = 1;
    }
    if (!on && g_diag_sema >= 0) {
        sceKernelWaitSema(g_diag_sema, 1, NULL);
        if (at_boot) g_diag_tail = g_diag_head;    /* startup lines not wanted */
        sceKernelSignalSema(g_diag_sema, 1);
    }
    g_debug_tools = on ? 1 : 0;
    g_diag_decided = 1;
    if (on && !at_boot) diag_logf("debug mode turned on, build %s", NARAKU_BUILD_ID);
}

#define DIAG_LOG(...) diag_logf(__VA_ARGS__)
#else
#ifdef NARAKU_PERF_HUD
#define g_debug_tools 1
#else
#define g_debug_tools 0
#endif
#define g_debug_shots g_debug_tools
#define diag_set_enabled(on, at_boot) ((void)0)
#define DIAG_LOG(...) ((void)0)
#endif

#endif
