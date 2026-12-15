/* One archive for the asset folder: assets/assets.pak.
 *
 * Opening a file on the memory stick costs 10-50 ms on a PSP (the FAT
 * directory of ~1300 assets is searched entry by entry) and a file that is
 * not there about 80 ms; a playthrough opened ~870 files and spent ~24 s
 * just opening them, which showed as hitches on map changes, pictures and
 * the first play of every sound. With the pack the folder is opened once
 * and every asset becomes a seek and a read in that file.
 *
 * pack_fopen() returns a stdio FILE for an asset in the pack (newlib
 * funopen; fopencookie on a host), so every loader keeps using fread/fseek.
 * The pack holds one shared file descriptor; each FILE keeps its own
 * position and reads under a lock, so the audio and picture threads can
 * read at the same time. Without a pack, or for a name it does not hold,
 * the file is opened from the folder as before.
 *
 * Layout (little endian): "NPK1", u32 count, u32 names_bytes, then count
 * entries {u32 name offset, u32 data offset, u32 size} sorted by name,
 * the NUL-terminated names, then the data. tools/build_asset_pack.py. */
#ifndef NARAKU_ASSET_PACK_H
#define NARAKU_ASSET_PACK_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef PSP
#include <pspiofilemgr.h>
#include <pspthreadman.h>
typedef SceUID PackFd;
#define PACK_BAD_FD(fd) ((fd) < 0)
#include "game_path.h"
static PackFd pack_os_open(const char *name)
{
    char path[GAME_PATH_CAP];
    return game_path(path, name) ? sceIoOpen(path, PSP_O_RDONLY, 0) : -1;
}
#define pack_os_close(fd) sceIoClose(fd)
static SceUID g_pack_lock = -1;
static int pack_os_pread(PackFd fd, void *buf, uint32_t n, uint32_t at)
{
    return sceIoLseek32(fd, (int)at, PSP_SEEK_SET) == (int)at ? sceIoRead(fd, buf, n) : -1;
}
#define pack_lock_init() (g_pack_lock = sceKernelCreateSema("asset_pack", 0, 1, 1, NULL))
#define pack_lock() sceKernelWaitSema(g_pack_lock, 1, NULL)
#define pack_unlock() sceKernelSignalSema(g_pack_lock, 1)
#else
#include <fcntl.h>
#include <unistd.h>
typedef int PackFd;
#define PACK_BAD_FD(fd) ((fd) < 0)
#define pack_os_open(path) open((path), O_RDONLY)
#define pack_os_close(fd) close(fd)
static int pack_os_pread(PackFd fd, void *buf, uint32_t n, uint32_t at)
{
    return (int)pread(fd, buf, n, (off_t)at);
}
#define pack_lock_init() ((void)0)
#define pack_lock() ((void)0)
#define pack_unlock() ((void)0)
#endif

typedef struct { uint32_t name, offset, size; } PackEntry;

static PackFd g_pack_fd = -1;
static uint32_t g_pack_count;
static PackEntry *g_pack_entries;
static char *g_pack_names;
static uint32_t g_pack_names_bytes;
static char g_pack_prefix[96];
static char g_pack_path[160];
static size_t g_pack_prefix_len;

static uint32_t pack_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void pack_close(void)
{
    if (!PACK_BAD_FD(g_pack_fd)) pack_os_close(g_pack_fd);
    free(g_pack_entries);
    free(g_pack_names);
    g_pack_fd = -1;
    g_pack_entries = NULL;
    g_pack_names = NULL;
    g_pack_count = 0;
    g_pack_path[0] = '\0';
}

/* Reads n bytes at offset at of the pack. After the PSP sleeps, a file
 * opened before can no longer be read: a short or failed read closes the
 * pack and opens it again by name, once per call, so the game goes on
 * reading after a resume (and tries again on the next read if the stick
 * is not back yet). */
static int pack_read_at(void *buf, uint32_t n, uint32_t at)
{
    int got;
    pack_lock();
    got = PACK_BAD_FD(g_pack_fd) ? -1 : pack_os_pread(g_pack_fd, buf, n, at);
    if (got != (int)n && g_pack_path[0]) {
        if (!PACK_BAD_FD(g_pack_fd)) pack_os_close(g_pack_fd);
        g_pack_fd = pack_os_open(g_pack_path);
        if (PACK_BAD_FD(g_pack_fd)) g_pack_fd = -1;
        else got = pack_os_pread(g_pack_fd, buf, n, at);
    }
    pack_unlock();
    return got;
}

/* Opens prefix + "assets.pak" and reads its index; paths that start with
 * prefix are looked up in it from then on. Returns the number of files, 0
 * when there is no usable pack. */
static uint32_t pack_init(const char *prefix)
{
    char path[160];
    uint8_t head[12], *table;
    uint32_t i, count, names, data_start, file_end;
    g_pack_prefix_len = strlen(prefix);
    if (g_pack_prefix_len >= sizeof(g_pack_prefix) || g_pack_prefix_len + sizeof("assets.pak") > sizeof(path)) {
        g_pack_prefix_len = 0;
        return 0;
    }
    memcpy(g_pack_prefix, prefix, g_pack_prefix_len + 1);
    memcpy(path, prefix, g_pack_prefix_len);
    memcpy(path + g_pack_prefix_len, "assets.pak", sizeof("assets.pak"));
    g_pack_fd = pack_os_open(path);
    if (PACK_BAD_FD(g_pack_fd)) { g_pack_fd = -1; return 0; }
    pack_lock_init();
    memcpy(g_pack_path, path, sizeof(g_pack_path));
    if (pack_read_at(head, 12, 0) != 12 || memcmp(head, "NPK1", 4) != 0) { pack_close(); return 0; }
    count = pack_u32(head + 4);
    names = pack_u32(head + 8);
    if (!count || count > 65536 || !names || names > (1u << 22)) { pack_close(); return 0; }
    table = (uint8_t *)malloc((size_t)count * 12u);
    g_pack_entries = (PackEntry *)malloc((size_t)count * sizeof(PackEntry));
    g_pack_names = (char *)malloc(names);
    if (!table || !g_pack_entries || !g_pack_names ||
        pack_read_at(table, count * 12u, 12) != (int)(count * 12u) ||
        pack_read_at(g_pack_names, names, 12 + count * 12u) != (int)names ||
        g_pack_names[names - 1] != '\0') {
        free(table);
        pack_close();
        return 0;
    }
    data_start = 12 + count * 12u + names;
    file_end = 0;
    for (i = 0; i < count; ++i) {
        PackEntry *e = &g_pack_entries[i];
        e->name = pack_u32(table + i * 12);
        e->offset = pack_u32(table + i * 12 + 4);
        e->size = pack_u32(table + i * 12 + 8);
        if (e->name >= names || e->offset < data_start || e->offset + e->size < e->offset ||
            (i && strcmp(g_pack_names + g_pack_entries[i - 1].name, g_pack_names + e->name) >= 0)) {
            free(table);
            pack_close();
            return 0;
        }
        if (e->offset + e->size > file_end) file_end = e->offset + e->size;
    }
    free(table);
    /* The last byte must be there: a pack cut short is not used at all. */
    {
        uint8_t last;
        if (file_end > data_start && pack_read_at(&last, 1, file_end - 1) != 1) { pack_close(); return 0; }
    }
    g_pack_count = count;
    g_pack_names_bytes = names;
    return count;
}

static const PackEntry *pack_find(const char *name)
{
    uint32_t lo = 0, hi = g_pack_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        int c = strcmp(name, g_pack_names + g_pack_entries[mid].name);
        if (!c) return &g_pack_entries[mid];
        if (c < 0) hi = mid; else lo = mid + 1;
    }
    return NULL;
}

typedef struct { uint32_t base, size, pos; } PackCookie;

static int pack_cookie_read(void *cookie, char *buf, int n)
{
    PackCookie *c = (PackCookie *)cookie;
    int got;
    if (n <= 0 || c->pos >= c->size) return 0;
    if ((uint32_t)n > c->size - c->pos) n = (int)(c->size - c->pos);
    got = pack_read_at(buf, (uint32_t)n, c->base + c->pos);
    if (got < 0) return -1;
    c->pos += (uint32_t)got;
    return got;
}

static long pack_cookie_seek_to(PackCookie *c, long offset, int whence)
{
    long target = whence == SEEK_SET ? offset : whence == SEEK_CUR ? (long)c->pos + offset
                : (long)c->size + offset;
    if (target < 0 || target > (long)c->size) return -1;
    c->pos = (uint32_t)target;
    return target;
}

static int pack_cookie_close(void *cookie)
{
    free(cookie);
    return 0;
}

#ifdef PSP
static fpos_t pack_cookie_seek(void *cookie, fpos_t offset, int whence)
{
    long r = pack_cookie_seek_to((PackCookie *)cookie, (long)offset, whence);
    return r < 0 ? (fpos_t)-1 : (fpos_t)r;
}
#else
static ssize_t pack_cookie_read_host(void *cookie, char *buf, size_t n)
{
    return pack_cookie_read(cookie, buf, n > 0x7FFFFFFF ? 0x7FFFFFFF : (int)n);
}
static int pack_cookie_seek_host(void *cookie, off_t *offset, int whence)
{
    long r = pack_cookie_seek_to((PackCookie *)cookie, (long)*offset, whence);
    if (r < 0) return -1;
    *offset = (off_t)r;
    return 0;
}
#endif

/* A FILE reading one asset of the pack, or NULL when the pack does not hold
 * the path (or there is no pack). */
static FILE *pack_open_entry(const char *path, const char *mode)
{
    const PackEntry *e;
    PackCookie *c;
    FILE *f;
    if (!g_pack_count || mode[0] != 'r' || strchr(mode, '+') ||
        strncmp(path, g_pack_prefix, g_pack_prefix_len) != 0)
        return NULL;
    e = pack_find(path + g_pack_prefix_len);
    if (!e) return NULL;
    c = (PackCookie *)malloc(sizeof(*c));
    if (!c) return NULL;
    c->base = e->offset;
    c->size = e->size;
    c->pos = 0;
#ifdef PSP
    f = funopen(c, pack_cookie_read, NULL, pack_cookie_seek, pack_cookie_close);
#else
    {
        cookie_io_functions_t io = { pack_cookie_read_host, NULL, pack_cookie_seek_host, pack_cookie_close };
        f = fopencookie(c, "rb", io);
    }
#endif
    if (!f) {
        free(c);
        return NULL;
    }
    /* No stdio buffer: fread then hands a whole request (a 64 KB chunk of
     * an atlas) to pack_cookie_read in one call. With the default 1 KB
     * buffer every kilobyte cost its own seek and read on the memory
     * stick. A stream that wants a buffer (music) sets its own. */
    setvbuf(f, NULL, _IONBF, 0);
    return f;
}

/* True when the pack is in use and holds no file of this name: callers that
 * only probe for an optional file (a .z next to a plain file) can skip the
 * slow failed open in the folder. */
static int pack_lacks(const char *path)
{
    return g_pack_count && strncmp(path, g_pack_prefix, g_pack_prefix_len) == 0 &&
           !pack_find(path + g_pack_prefix_len);
}
#endif
