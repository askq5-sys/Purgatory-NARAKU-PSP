#ifndef NARAKU_COMPRESSED_ASSETS_H
#define NARAKU_COMPRESSED_ASSETS_H

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naraku_audio.h"

#ifdef NARAKU_COMPRESSED_ASSETS
#include <zlib.h>
#endif

/* Audio is read through PcmReader as 16-bit stereo. For NAME.pcm it first
 * looks for NAME.nau (lossless, tools/pack_audio.py), then NAME.pcm.z in
 * compressed builds, then NAME.pcm itself. */
typedef struct {
    FILE *file;
    int naud;
    NaudHeader naud_header;
    int naud_gain;
    uint32_t naud_done;
    uint8_t *naud_payload;
    int32_t *naud_scratch;
    int16_t *naud_pcm;
    int naud_pos, naud_len;
    /* Where the next block starts, so a stream whose file stopped reading
     * (on a PSP, open files fail after the console sleeps) can be opened
     * again and continue at the same place. */
    char naud_path[192];
    long naud_offset;
    uint8_t *naud_io;
#ifdef NARAKU_COMPRESSED_ASSETS
    z_stream stream;
    uint8_t input[2048];
    int compressed;
    int ended;
#endif
} PcmReader;

#ifndef DIAG_LOG
#define DIAG_LOG(...) ((void)0)
#endif

/* Small audio files stay in memory after their first use. On a memory stick
 * opening a file in the large assets folder takes 10-90 ms (the folder is
 * searched entry by entry), which delayed every sound effect by up to
 * 200 ms. Files up to NAUD_CACHE_FILE_MAX bytes are kept, up to
 * NAUD_CACHE_TOTAL bytes in all; nothing is evicted, so a buffer stays valid
 * while readers use it, and later files are simply opened as before. */
#if defined(PSP) || defined(NAUD_FILE_CACHE)
#define NAUD_CACHE_SLOTS 160
#define NAUD_CACHE_FILE_MAX (160 * 1024)
#define NAUD_CACHE_TOTAL (2 * 1024 * 1024)
typedef struct { char path[96]; uint8_t *data; size_t size; } NaudCacheEntry;
static NaudCacheEntry g_naud_cache[NAUD_CACHE_SLOTS];
static volatile int g_naud_cache_count;
static size_t g_naud_cache_bytes;
#ifdef PSP
static SceUID g_naud_cache_lock = -1;
static void naud_cache_init(void)
{
    if (g_naud_cache_lock < 0) g_naud_cache_lock = sceKernelCreateSema("naud_cache", 0, 1, 1, NULL);
}
static void naud_cache_lock(void) { if (g_naud_cache_lock >= 0) sceKernelWaitSema(g_naud_cache_lock, 1, NULL); }
static void naud_cache_unlock(void) { if (g_naud_cache_lock >= 0) sceKernelSignalSema(g_naud_cache_lock, 1); }
#else
static inline void naud_cache_init(void) {}
static inline void naud_cache_lock(void) {}
static inline void naud_cache_unlock(void) {}
#endif

static FILE *naud_fopen(const char *path)
{
    FILE *f;
    long size;
    uint8_t *data;
    int i;
    if (strlen(path) >= sizeof(g_naud_cache[0].path)) return fopen(path, "rb");
    naud_cache_lock();
    for (i = 0; i < g_naud_cache_count; ++i)
        if (strcmp(g_naud_cache[i].path, path) == 0) {
            FILE *m = fmemopen(g_naud_cache[i].data, g_naud_cache[i].size, "r");
            naud_cache_unlock();
            if (m) return m;
            return fopen(path, "rb");
        }
    naud_cache_unlock();
    f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        rewind(f);
        return f;
    }
    if (size > NAUD_CACHE_FILE_MAX || g_naud_cache_count >= NAUD_CACHE_SLOTS ||
        g_naud_cache_bytes + (size_t)size > NAUD_CACHE_TOTAL)
        return f;
    data = (uint8_t *)malloc((size_t)size);
    if (!data) return f;
    if (fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        rewind(f);
        return f;
    }
    fclose(f);
    naud_cache_lock();
    if (g_naud_cache_count < NAUD_CACHE_SLOTS && g_naud_cache_bytes + (size_t)size <= NAUD_CACHE_TOTAL) {
        NaudCacheEntry *e = &g_naud_cache[g_naud_cache_count];
        strcpy(e->path, path);
        e->data = data;
        e->size = (size_t)size;
        g_naud_cache_bytes += (size_t)size;
        ++g_naud_cache_count;
        f = fmemopen(data, (size_t)size, "r");
        naud_cache_unlock();
        return f ? f : fopen(path, "rb");
    }
    naud_cache_unlock();
    /* Another thread filled the cache meanwhile: read this one from memory
     * once anyway, then let it go with the reader. */
    free(data);
    return fopen(path, "rb");
}
#else
static inline void naud_cache_init(void) {}
static FILE *naud_fopen(const char *path) { return fopen(path, "rb"); }
#endif

static FILE *naud_open_header(const char *path, NaudHeader *header, char *alias, size_t alias_size)
{
    uint8_t raw[NAUD_HEADER_BYTES];
    FILE *f = naud_fopen(path);
    if (!f) return NULL;
    if (fread(raw, 1, sizeof(raw), f) != sizeof(raw) || !naud_parse_header(raw, header)) {
        fclose(f);
        return NULL;
    }
    if (header->alias) {
        size_t n = fread(alias, 1, alias_size - 1, f);
        alias[n] = '\0';
        if (!n) {
            fclose(f);
            return NULL;
        }
    }
    return f;
}

static void pcm_reader_close(PcmReader *reader);

#define NAUD_STREAM_MIN_FRAMES (44100u * 10u)
#define NAUD_STREAM_BUFFER (32 * 1024)

/* Opens the stream's file again at the next block after a read failed;
 * the buffer set with setvbuf belongs to the old file and goes with it. */
static int naud_reader_reopen(PcmReader *reader)
{
    FILE *f;
    if (!reader->naud_path[0]) return 0;
    f = fopen(reader->naud_path, "rb");
    if (!f) return 0;
    if (fseek(f, reader->naud_offset, SEEK_SET) != 0) { fclose(f); return 0; }
    fclose(reader->file);
    reader->file = f;
    free(reader->naud_io);
    reader->naud_io = NULL;
    DIAG_LOG("audio file opened again at byte %ld: %s", reader->naud_offset, reader->naud_path);
    return 1;
}

/* True when the asset pack is in use and has no file of this name, so a
 * lookup can skip the slow failed open in the folder. */
static int naud_surely_missing(const char *path)
{
#ifdef NARAKU_ASSET_PACK_H
    return pack_lacks(path);
#else
    (void)path;
    return 0;
#endif
}

/* Music for the built-in speaker: NAME_spk.nau next to NAME.nau holds the
 * same track with the bass line repeated at its overtones
 * (tools/speaker_audio.py), for the tracks whose sound is all below the
 * speaker's range. Returns the opened file, or NULL to keep the original. */
static FILE *naud_open_speaker(const char *naud_path, NaudHeader *header)
{
    char spk[256], alias[NAUD_ALIAS_NAME_MAX];
    size_t len = strlen(naud_path);
    FILE *f;
    if (len < 4 || len + 4 >= sizeof(spk)) return NULL;
    memcpy(spk, naud_path, len - 4);
    memcpy(spk + len - 4, "_spk.nau", sizeof("_spk.nau"));
    if (naud_surely_missing(spk)) return NULL;
    f = naud_open_header(spk, header, alias, sizeof(alias));
    if (f && header->alias) {
        fclose(f);
        return NULL;
    }
    return f;
}

static int pcm_reader_open_naud(PcmReader *reader, const char *path, int speaker)
{
    char naud_path[256], alias[NAUD_ALIAS_NAME_MAX];
    size_t len = strlen(path);
    NaudHeader header;
    int gain, alias_gain = NAUD_GAIN_ONE;
    FILE *f;
    if (len < 4 || len >= sizeof(naud_path) || strcmp(path + len - 4, ".pcm") != 0) return 0;
    memcpy(naud_path, path, len - 4);
    memcpy(naud_path + len - 4, ".nau", 5);
    f = naud_open_header(naud_path, &header, alias, sizeof(alias));
    if (!f) return 0;
    if (header.alias) {
        alias_gain = header.gain;
        /* The samples live in another file of the same folder. */
        const char *slash = strrchr(naud_path, '/');
        size_t dir = slash ? (size_t)(slash - naud_path) + 1 : 0;
        fclose(f);
        if (dir + strlen(alias) >= sizeof(naud_path)) return 0;
        memcpy(naud_path + dir, alias, strlen(alias) + 1);
        f = naud_open_header(naud_path, &header, alias, sizeof(alias));
        if (!f) return 0;
        if (header.alias) { fclose(f); return 0; }
    }
    if (speaker) {
        NaudHeader spk_header;
        FILE *spk = naud_open_speaker(naud_path, &spk_header);
        if (spk) {
            size_t n = strlen(naud_path);
            fclose(f);
            f = spk;
            header = spk_header;
            if (n + 4 < sizeof(naud_path)) memcpy(naud_path + n - 4, "_spk.nau", sizeof("_spk.nau"));
        }
    }
    gain = (alias_gain * header.gain + 2048) >> 12;
    reader->naud_payload = (uint8_t *)malloc(naud_max_payload(header.channels, header.block_frames));
    reader->naud_scratch = (int32_t *)malloc(sizeof(int32_t) * 2u * (size_t)header.block_frames);
    reader->naud_pcm = (int16_t *)malloc((size_t)header.block_frames * 4u);
    if (!reader->naud_payload || !reader->naud_scratch || !reader->naud_pcm) {
        free(reader->naud_payload);
        free(reader->naud_scratch);
        free(reader->naud_pcm);
        reader->naud_payload = NULL;
        reader->naud_scratch = NULL;
        reader->naud_pcm = NULL;
        fclose(f);
        return 0;
    }
    reader->file = f;
    reader->naud = 1;
    reader->naud_header = header;
    reader->naud_gain = gain;
    reader->naud_offset = NAUD_HEADER_BYTES;
    if (strlen(naud_path) < sizeof(reader->naud_path)) strcpy(reader->naud_path, naud_path);
    /* Music streams from the memory stick: read it in large pieces, so a
     * slow moment of the stick (another thread opening a file) is covered
     * by what was read before instead of leaving a gap. Short sounds are
     * read from memory anyway. */
    if (header.total_frames > NAUD_STREAM_MIN_FRAMES) {
        reader->naud_io = (uint8_t *)malloc(NAUD_STREAM_BUFFER);
        /* The header was read through the old buffer: seek again so the
         * stream continues at the first block whatever was read ahead. */
        if (reader->naud_io && (setvbuf(f, (char *)reader->naud_io, _IOFBF, NAUD_STREAM_BUFFER) != 0 ||
                                fseek(f, NAUD_HEADER_BYTES, SEEK_SET) != 0)) {
            pcm_reader_close(reader);
            return 0;
        }
    }
    DIAG_LOG("audio %s: %s, %d channel(s), %u frames, gain %d/4096", path + (len > 40 ? len - 40 : 0),
             naud_path + (strlen(naud_path) > 40 ? strlen(naud_path) - 40 : 0),
             header.channels, (unsigned int)header.total_frames, gain);
    return 1;
}

static int pcm_reader_open_for(PcmReader *reader, const char *path, int speaker)
{
    memset(reader, 0, sizeof(*reader));
    if (pcm_reader_open_naud(reader, path, speaker)) return 1;
#ifdef NARAKU_COMPRESSED_ASSETS
    {
        char compressed_path[256];
        int n = snprintf(compressed_path, sizeof(compressed_path), "%s.z", path);
        if (n > 0 && (size_t)n < sizeof(compressed_path))
            reader->file = fopen(compressed_path, "rb");
    }
    if (reader->file) {
        memset(&reader->stream, 0, sizeof(reader->stream));
        if (inflateInit(&reader->stream) != Z_OK) {
            fclose(reader->file);
            reader->file = NULL;
            return 0;
        }
        reader->compressed = 1;
        return 1;
    }
#endif
    reader->file = fopen(path, "rb");
    return reader->file != NULL;
}

static int pcm_reader_open(PcmReader *reader, const char *path)
{
    return pcm_reader_open_for(reader, path, 0);
}

static size_t naud_reader_read(PcmReader *reader, uint8_t *dst, size_t bytes)
{
    const NaudHeader *h = &reader->naud_header;
    size_t done = 0;
    int reopened = 0;
#ifdef NARAKU_PERF_HUD
    unsigned int decode_us = 0;
#endif
    bytes &= ~(size_t)3;
    while (done < bytes) {
        size_t take;
        if (reader->naud_pos >= reader->naud_len) {
            uint32_t left = h->total_frames - reader->naud_done;
            uint8_t size[2];
            size_t len;
            int frames;
            if (!left) break;
            if (fread(size, 1, 2, reader->file) != 2) {
                DIAG_LOG("audio read failed at frame %u of %u (block size)",
                         (unsigned int)reader->naud_done, (unsigned int)h->total_frames);
                if (!reopened++ && naud_reader_reopen(reader)) continue;
                break;
            }
            len = (size_t)(size[0] | (size[1] << 8));
            if (len > naud_max_payload(h->channels, h->block_frames) ||
                fread(reader->naud_payload, 1, len, reader->file) != len) {
                DIAG_LOG("audio read failed at frame %u of %u (block of %u bytes)",
                         (unsigned int)reader->naud_done, (unsigned int)h->total_frames, (unsigned int)len);
                if (len <= naud_max_payload(h->channels, h->block_frames) &&
                    !reopened++ && naud_reader_reopen(reader)) continue;
                break;
            }
            reader->naud_offset += 2 + (long)len;
            frames = left < (uint32_t)h->block_frames ? (int)left : h->block_frames;
            {
#ifdef NARAKU_PERF_HUD
                unsigned long long t0 = sceKernelGetSystemTimeWide();
#endif
                int got = naud_decode_block(reader->naud_payload, len, h, frames, reader->naud_gain,
                                            reader->naud_scratch, reader->naud_pcm);
#ifdef NARAKU_PERF_HUD
                decode_us += (unsigned int)(sceKernelGetSystemTimeWide() - t0);
#endif
                if (got != frames) {
                    DIAG_LOG("audio decode failed at frame %u of %u (block of %u bytes)",
                             (unsigned int)reader->naud_done, (unsigned int)h->total_frames, (unsigned int)len);
                    break;
                }
            }
            reader->naud_len = frames * 4;
            reader->naud_pos = 0;
            reader->naud_done += (uint32_t)frames;
        }
        take = (size_t)(reader->naud_len - reader->naud_pos);
        if (take > bytes - done) take = bytes - done;
        memcpy(dst + done, (uint8_t *)reader->naud_pcm + reader->naud_pos, take);
        reader->naud_pos += (int)take;
        done += take;
    }
#ifdef NARAKU_PERF_HUD
    g_perf_decode_us_sum += decode_us;
    if (decode_us > g_perf_decode_us_max) g_perf_decode_us_max = decode_us;
#endif
    return done;
}

static size_t pcm_reader_read(PcmReader *reader, void *dst, size_t bytes)
{
    if (!reader->file || !dst || !bytes) return 0;
    if (reader->naud) return naud_reader_read(reader, (uint8_t *)dst, bytes);
#ifdef NARAKU_COMPRESSED_ASSETS
    if (reader->compressed) {
        uInt capacity = (uInt)(bytes > UINT_MAX ? UINT_MAX : bytes);
        reader->stream.next_out = (Bytef *)dst;
        reader->stream.avail_out = capacity;
        while (reader->stream.avail_out && !reader->ended) {
            uInt avail_in_before;
            uInt avail_out_before;
            int result;
            if (!reader->stream.avail_in) {
                size_t got = fread(reader->input, 1, sizeof(reader->input), reader->file);
                if (!got) break;
                reader->stream.next_in = reader->input;
                reader->stream.avail_in = (uInt)got;
            }
            avail_in_before = reader->stream.avail_in;
            avail_out_before = reader->stream.avail_out;
            result = inflate(&reader->stream, Z_NO_FLUSH);
            if (result == Z_STREAM_END) reader->ended = 1;
            else if (result != Z_OK) break;
            if (result == Z_OK && avail_in_before == reader->stream.avail_in &&
                avail_out_before == reader->stream.avail_out) break;
        }
        return (size_t)(capacity - reader->stream.avail_out);
    }
#endif
    return fread(dst, 1, bytes, reader->file);
}

/* True once the whole sound has been read (the music then loops). */
static int pcm_reader_finished(PcmReader *reader)
{
    if (!reader->file) return 1;
    if (reader->naud)
        return reader->naud_done >= reader->naud_header.total_frames &&
               reader->naud_pos >= reader->naud_len;
#ifdef NARAKU_COMPRESSED_ASSETS
    if (reader->compressed) return reader->ended || feof(reader->file);
#endif
    return feof(reader->file);
}

static int pcm_reader_rewind(PcmReader *reader)
{
    if (reader->naud) {
        if (!reader->file) return 0;
        if (fseek(reader->file, NAUD_HEADER_BYTES, SEEK_SET) != 0) {
            reader->naud_offset = NAUD_HEADER_BYTES;
            if (!naud_reader_reopen(reader)) return 0;
        }
        reader->naud_done = 0;
        reader->naud_pos = reader->naud_len = 0;
        reader->naud_offset = NAUD_HEADER_BYTES;
        return 1;
    }
    if (!reader->file || fseek(reader->file, 0, SEEK_SET) != 0) return 0;
#ifdef NARAKU_COMPRESSED_ASSETS
    if (reader->compressed) {
        inflateEnd(&reader->stream);
        memset(&reader->stream, 0, sizeof(reader->stream));
        reader->ended = 0;
        if (inflateInit(&reader->stream) != Z_OK) return 0;
    }
#endif
    return 1;
}

static void pcm_reader_close(PcmReader *reader)
{
    if (!reader) return;
    free(reader->naud_payload);
    free(reader->naud_scratch);
    free(reader->naud_pcm);
#ifdef NARAKU_COMPRESSED_ASSETS
    if (reader->compressed) inflateEnd(&reader->stream);
#endif
    if (reader->file) fclose(reader->file);
    free(reader->naud_io);
    memset(reader, 0, sizeof(*reader));
}

#endif
