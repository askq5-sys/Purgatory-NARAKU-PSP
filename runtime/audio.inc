/* Music streaming and sound effects.
 * Part of main.c: included there in order, not a standalone unit. */

/* ------------------------------------------------------------------------- */
/* Audio                                                                     */
/* ------------------------------------------------------------------------- */

/* Music plays in buffers of BGM_FRAMES (186 ms): the next buffer is read
 * while one plays, so a read may take that long before it leaves a gap.
 * Sound effects use shorter SE_FRAMES buffers (below). */
#define BGM_FRAMES (AUDIO_FRAMES * 2)
#define BGM_BYTES (BGM_FRAMES * 2 * (int)sizeof(int16_t))

static void set_bgm_track(const char *path)
{
    if (!path) path = "";
    DIAG_LOG("music: %s", path[0] ? path : "(stop)");
    strncpy(g_bgm_path, path, sizeof(g_bgm_path) - 1);
    g_bgm_path[sizeof(g_bgm_path) - 1] = '\0';
    g_bgm_fade_us = 0;
    g_bgm_generation++;
}

#ifdef NARAKU_PERF_HUD
/* Music read timing for the perf HUD: one buffer plays for 185.8 ms, so a
 * read (memory stick + decoding) slower than that leaves a gap. */
#define PERF_BGM_BUFFER_US 185760u
static volatile unsigned int g_perf_bgm_read_max, g_perf_bgm_late;
#define PERF_BGM_READ_BEGIN() unsigned long long perf_bgm_t0 = sceKernelGetSystemTimeWide()
#define PERF_BGM_READ_END() do { \
        unsigned int us_ = (unsigned int)(sceKernelGetSystemTimeWide() - perf_bgm_t0); \
        if (us_ > g_perf_bgm_read_max) g_perf_bgm_read_max = us_; \
        if (us_ > PERF_BGM_BUFFER_US) { \
            ++g_perf_bgm_late; \
            DIAG_LOG("music read took %u ms, longer than a buffer plays: gap", us_ / 1000); \
        } \
    } while (0)
#else
#define PERF_BGM_READ_BEGIN() do { } while (0)
#define PERF_BGM_READ_END() do { } while (0)
#endif


static int bgm_thread(SceSize args, void *argp)
{
    PcmReader reader;
    int reader_open = 0;
    int channel;
    int16_t *buffer;
    int seen_generation = -1;
    int fade_stopped = 0;
    int speaker = 0;
#ifdef NARAKU_DIAG_LOG
    int diag_first_reads = 0;
#endif

    (void)args;
    (void)argp;
    memset(&reader, 0, sizeof(reader));

    channel = sceAudioChReserve(
        PSP_AUDIO_NEXT_CHANNEL, BGM_FRAMES, PSP_AUDIO_FORMAT_STEREO
    );
    if (channel < 0) return 0;

    buffer = (int16_t *)memalign(64, BGM_BYTES);
    if (!buffer) {
        sceAudioChRelease(channel);
        return 0;
    }

    while (!g_audio_stop) {
        if (seen_generation != g_bgm_generation) {
            char path[192];
            if (reader_open) { pcm_reader_close(&reader); reader_open = 0; }
            strncpy(path, g_bgm_path, sizeof(path) - 1);
            path[sizeof(path) - 1] = '\0';
            seen_generation = g_bgm_generation;
            fade_stopped = 0;
            if (path[0]) {
                /* The speaker version of a track, if it has one, plays
                 * without headphones; checked again each time it loops. */
                speaker = !sceHprmIsHeadphoneExist();
                reader_open = pcm_reader_open_for(&reader, path, speaker);
                if (!reader_open) DIAG_LOG("music could not be opened: %s", path);
                else DIAG_LOG("music for the %s: %s", speaker ? "speaker" : "headphones", reader.naud_path);
#ifdef NARAKU_DIAG_LOG
                diag_first_reads = reader_open ? 2 : 0;
#endif
            }
        }

        if (!reader_open || fade_stopped) {
            sceKernelDelayThread(10000);
            continue;
        }

        {
            PERF_BGM_READ_BEGIN();
            size_t got = pcm_reader_read(&reader, buffer, BGM_BYTES);
            if (got < BGM_BYTES) {
                if (pcm_reader_finished(&reader)) {
                    size_t more = 0;
                    int now_speaker = !sceHprmIsHeadphoneExist();
                    int again;
                    if (now_speaker != speaker) {
                        /* Headphones went in or out: start over with the
                         * other version (the same file if there is one). */
                        char path[192];
                        strncpy(path, g_bgm_path, sizeof(path) - 1);
                        path[sizeof(path) - 1] = '\0';
                        pcm_reader_close(&reader);
                        speaker = now_speaker;
                        again = path[0] && seen_generation == g_bgm_generation &&
                                pcm_reader_open_for(&reader, path, speaker);
                        reader_open = again;
                        if (again) DIAG_LOG("music for the %s: %s", speaker ? "speaker" : "headphones", reader.naud_path);
                    } else {
                        again = pcm_reader_rewind(&reader);
                    }
                    if (again)
                        more = pcm_reader_read(&reader, (uint8_t *)buffer + got, BGM_BYTES - got);
#ifdef NARAKU_DIAG_LOG
                    else DIAG_LOG("music could not start over: %s", g_bgm_path);
#endif
                    got += more;
                }
#ifdef NARAKU_DIAG_LOG
                else DIAG_LOG("music stopped early: read %u of %u bytes, not at the end", (unsigned int)got, (unsigned int)BGM_BYTES);
#endif
                if (got < BGM_BYTES)
                    memset((uint8_t *)buffer + got, 0, BGM_BYTES - got);
            }
            PERF_BGM_READ_END();
#ifdef NARAKU_DIAG_LOG
            if (diag_first_reads > 0) {
                /* Silent music shows here as a peak of 0. */
                int i, peak = 0;
                --diag_first_reads;
                for (i = 0; i < (int)(got / 2); ++i) {
                    int v = buffer[i] < 0 ? -buffer[i] : buffer[i];
                    if (v > peak) peak = v;
                }
                DIAG_LOG("music read %u bytes, peak %d, volume %d%%", (unsigned int)got, peak, g_bgm_volume);
            }
#endif
            {
                int vol = PSP_AUDIO_VOLUME_MAX * g_bgm_volume / 100;
                if (vol < 0) vol = 0;
                if (vol > PSP_AUDIO_VOLUME_MAX) vol = PSP_AUDIO_VOLUME_MAX;
                if (g_bgm_fade_us && g_bgm_fade_generation == seen_generation) {
                    unsigned long long elapsed = sceKernelGetSystemTimeWide() - g_bgm_fade_start;
                    unsigned long long duration = g_bgm_fade_us;
                    if (elapsed >= duration) { vol = 0; fade_stopped = 1; }
                    else vol = (int)((unsigned long long)vol * (duration - elapsed) / duration);
                }
#ifdef NARAKU_DIAG_LOG
                {
                    int out = sceAudioOutputBlocking(channel, vol, buffer);
                    if (out < 0) DIAG_LOG("music output failed: %x", (unsigned int)out);
                }
#else
                sceAudioOutputBlocking(channel, vol, buffer);
#endif
            }
        }
    }

    if (reader_open) pcm_reader_close(&reader);
    free(buffer);
    sceAudioChRelease(channel);
    return 0;
}

static void start_bgm(void)
{
    naud_cache_init();
    int thid = sceKernelCreateThread(
        "NARAKU BGM", bgm_thread, 0x12, 0x2000 + DIAG_STACK_EXTRA, 0, NULL
    );
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
}

/* Sound effects play in SE_FRAMES buffers (46 ms): a sound that is cut
 * off (stop, or the same menu sound played again) ends within that time. */
#define SE_FRAMES 2048
#define SE_BYTES (SE_FRAMES * 2 * (int)sizeof(int16_t))
#define SE_CUT_FRAMES 256         /* a cut sound fades out over 6 ms */

/* Menu sounds (se_ui_*) play like the original's system sounds: playing one
 * again stops the copy still sounding, so quick cursor moves do not pile up
 * into a stutter of overlapping clicks. */
#define SE_UI_SLOTS 8
static char g_se_ui_paths[SE_UI_SLOTS][64];
static volatile int g_se_ui_generation[SE_UI_SLOTS];

static int se_ui_slot(const char *path)
{
    const char *name = strrchr(path, '/');
    int i;
    name = name ? name + 1 : path;
    if (strncmp(name, "se_ui_", 6) != 0 || strlen(name) >= sizeof(g_se_ui_paths[0])) return -1;
    for (i = 0; i < SE_UI_SLOTS; ++i) {
        if (!g_se_ui_paths[i][0]) strcpy(g_se_ui_paths[i], name);
        if (!strcmp(g_se_ui_paths[i], name)) return i;
    }
    return -1;
}

static int se_cut(const SeJob *job)
{
    return g_audio_stop || job->generation != g_se_generation ||
           (job->ui_slot >= 0 && job->ui_generation != g_se_ui_generation[job->ui_slot]);
}

static int se_thread(SceSize args, void *argp)
{
    SeJob *job;
    PcmReader reader;
    int channel;
    int16_t *buffer;
    size_t bytes_played = 0;

    if (args < sizeof(SeJob) || !argp) sceKernelExitDeleteThread(0);
    job = (SeJob *)argp;
    memset(&reader, 0, sizeof(reader));
    if (!pcm_reader_open(&reader, job->path)) {
        PERF_COUNT(g_perf_se_lost);
        DIAG_LOG("sound effect lost, file did not open: %s", job->path);
        sceKernelExitDeleteThread(0);
    }

    channel = sceAudioChReserve(
        PSP_AUDIO_NEXT_CHANNEL, SE_FRAMES, PSP_AUDIO_FORMAT_STEREO
    );
    if (channel < 0) {
        PERF_COUNT(g_perf_se_lost);
        DIAG_LOG("sound effect lost, no free audio channel (%x): %s", (unsigned int)channel, job->path);
        pcm_reader_close(&reader);
        sceKernelExitDeleteThread(0);
    }

    buffer = (int16_t *)memalign(64, SE_BYTES);
    if (!buffer) {
        sceAudioChRelease(channel);
        pcm_reader_close(&reader);
        sceKernelExitDeleteThread(0);
    }

    for (;;) {
        size_t request_bytes = SE_BYTES;
        int cut = se_cut(job);
        size_t got;
        if (job->max_bytes) {
            if (bytes_played >= job->max_bytes) break;
            if (request_bytes > job->max_bytes - bytes_played)
                request_bytes = job->max_bytes - bytes_played;
        }
        if (cut && !bytes_played) break;
        got = pcm_reader_read(&reader, buffer, request_bytes);
        if (got == 0) break;
        if (cut) {
            /* Fade out instead of stopping on a non-zero sample (a click). */
            size_t frames = got / 4, i;
            if (frames > SE_CUT_FRAMES) frames = SE_CUT_FRAMES;
            for (i = 0; i < frames; ++i) {
                int k = (int)(SE_CUT_FRAMES - i);
                buffer[2 * i] = (int16_t)(buffer[2 * i] * k / SE_CUT_FRAMES);
                buffer[2 * i + 1] = (int16_t)(buffer[2 * i + 1] * k / SE_CUT_FRAMES);
            }
            got = frames * 4;
        }
        if (got < SE_BYTES)
            memset((uint8_t *)buffer + got, 0, SE_BYTES - got);
        if (job->fade_bytes && job->max_bytes) {
            size_t fade_start = job->max_bytes > job->fade_bytes
                ? job->max_bytes - job->fade_bytes : 0;
            size_t samples = got / sizeof(int16_t);
            size_t i;
            for (i = 0; i < samples; ++i) {
                size_t byte_pos = bytes_played + i * sizeof(int16_t);
                if (byte_pos >= fade_start) {
                    size_t remain = byte_pos < job->max_bytes
                        ? job->max_bytes - byte_pos : 0;
                    buffer[i] = (int16_t)((int32_t)buffer[i] *
                        (int32_t)remain / (int32_t)job->fade_bytes);
                }
            }
        }
        {
            int vol = PSP_AUDIO_VOLUME_MAX * g_se_volume / 100;
            if (vol < 0) vol = 0;
            if (vol > PSP_AUDIO_VOLUME_MAX) vol = PSP_AUDIO_VOLUME_MAX;
#ifdef NARAKU_PERF_HUD
            if (!bytes_played) {
                unsigned int us = (unsigned int)(sceKernelGetSystemTimeWide() - job->queued);
                if (us > g_perf_se_us_max) g_perf_se_us_max = us;
            }
#endif
            sceAudioOutputBlocking(channel, vol, buffer);
        }
        bytes_played += got;
        if (cut || got < request_bytes || got < SE_BYTES) break;
    }

    /* The last buffer is still playing when the output call returns: let it
     * finish, or releasing the channel cuts its end off. */
    {
        int waits = 0;
        while (sceAudioGetChannelRestLen(channel) > 0 && ++waits < 40)
            sceKernelDelayThread(5000);
    }
    free(buffer);
    sceAudioChRelease(channel);
    pcm_reader_close(&reader);
    sceKernelExitDeleteThread(0);
    return 0;
}

static void play_se_async_limited(const char *path, size_t max_bytes, size_t fade_bytes)
{
    SeJob job;
    int thid;

    memset(&job, 0, sizeof(job));
    job.generation = g_se_generation;
    job.ui_slot = se_ui_slot(path);
    if (job.ui_slot >= 0) job.ui_generation = ++g_se_ui_generation[job.ui_slot];
    strncpy(job.path, path, sizeof(job.path) - 1);
    job.max_bytes = max_bytes;
    job.fade_bytes = fade_bytes;
#ifdef NARAKU_PERF_HUD
    job.queued = sceKernelGetSystemTimeWide();
#endif

    thid = sceKernelCreateThread(
        "NARAKU SE", se_thread, 0x13, 0x2000 + DIAG_STACK_EXTRA, 0, NULL
    );
    if (thid < 0 || sceKernelStartThread(thid, sizeof(job), &job) < 0) {
        PERF_COUNT(g_perf_se_lost);
        DIAG_LOG("sound effect lost, thread did not start (%x): %s", (unsigned int)thid, job.path);
    }
}

static void play_se_async(const char *path)
{
    play_se_async_limited(path, 0, 0);
}

static void play_vm_se_params(int se_id, int volume, int pitch, int pan)
{
    if (se_id >= 1000) {
        char path[180];
        snprintf(path, sizeof(path), ASSET_ROOT "se_exact_%04d.pcm", se_id);
        play_se_async(path);
        return;
    }
    (void)pan; /* New exact PCM assets include volume, pitch and pan. */

    /* The blood/water floor sound is reused with materially different event
     * parameters.  0.6.8 discarded them and always played the opening splash
     * (20%, pitch 50), making footsteps far too loud and low.  Pick the exact
     * pre-rendered variant from the command's original MZ volume/pitch. */
    if (se_id == 3) {
        if (volume == 5 && pitch == 70)
            play_se_async_limited(SE_SPLASH_STEP70_PATH, STEP_SE_MAX_BYTES, STEP_SE_FADE_BYTES);
        else if (volume == 5 && pitch == 120)
            play_se_async_limited(SE_SPLASH_STEP120_PATH, STEP_SE_MAX_BYTES, STEP_SE_FADE_BYTES);
        else if (volume == 20 && pitch == 70)
            play_se_async_limited(SE_SPLASH_20_70_PATH, STEP_SE_MAX_BYTES, STEP_SE_FADE_BYTES);
        else
            play_se_async_limited(SE_SPLASH_PATH, STEP_SE_MAX_BYTES, STEP_SE_FADE_BYTES);
        return;
    }

    /* Other early sounds already have their story-used event parameters baked
     * into their PCM assets.  Runtime master SE volume (default 75) is applied
     * once in se_thread, matching the original Options setting. */
    if (se_id == 1) play_se_async(SE_BONE_PATH);              /* 40%, pitch 70 */
    else if (se_id == 2) {
        if (volume == 70 && pitch == 80) play_se_async(SE_WATER_70_80_PATH);
        else if (volume == 50 && pitch == 80) play_se_async(SE_WATER_50_80_PATH);
        else play_se_async(SE_WATER_PATH);                    /* canonical 90%, pitch 100 */
    }
    else if (se_id == 4) play_se_async_limited(SE_SPLASH_STEP70_PATH, STEP_SE_MAX_BYTES, STEP_SE_FADE_BYTES);/* legacy alias */
    else if (se_id == 5) play_se_async_limited(SE_SPLASH_STEP120_PATH, STEP_SE_MAX_BYTES, STEP_SE_FADE_BYTES);/* legacy alias */
    else if (se_id == 6) play_se_async(SE_BONE_100_PATH);     /* 90%, pitch 100 */
    else if (se_id == 7) play_se_async(SE_MENU_OPEN_PATH);
    else if (se_id == 8) play_se_async(SE_DECISION1_PATH);
    else if (se_id == 9) play_se_async(SE_DECISION2_PATH);
    else if (se_id == 10) play_se_async(SE_CANCEL2_PATH);
    else if (se_id == 11) play_se_async(SE_CURSOR2_PATH);
    else if (se_id == 12) play_se_async(SE_EVASION1_PATH);
    else if (se_id == 13) play_se_async(SE_SLIME_FALL_PATH);
    else if (se_id == 14) play_se_async(SE_SE7_PATH);
    else if (se_id == 15) play_se_async(SE_SWITCH1_PATH);
    else if (se_id == 16) play_se_async(SE_SWITCH2_PATH);
    else if (se_id == 17) play_se_async(SE_MONITOR_PATH);
    else if (se_id == 18) play_se_async(SE_OPEN9_PATH);
    else if (se_id == 19) play_se_async(SE_GATE1_PATH);
    else if (se_id == 20) play_se_async(SE_GATE2_PATH);
    else if (se_id == 21) play_se_async(SE_SWORD5_PATH);
    else if (se_id == 22) play_se_async(SE_HIT_AXE3_PATH);
    else if (se_id == 23) play_se_async(SE_BONE5_PATH);
    else if (se_id == 24) play_se_async(SE_EQUIP2_PATH);
    else if (se_id == 25) play_se_async(SE_SLASH7_PATH);
    else if (se_id == 26) play_se_async(SE_BLOW2_PATH);
    else if (se_id == 27) play_se_async(SE_MONSTER5_PATH);
    else if (se_id == 28) play_se_async(SE_HATCH_SLIDE_PATH);
}

