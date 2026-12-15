/* Asset file loading (plain and .z compressed).
 * Part of main.c: included there in order, not a standalone unit. */

/* ------------------------------------------------------------------------- */
/* Files                                                                     */
/* ------------------------------------------------------------------------- */

static void fatal_error(const char *message)
{
    pspDebugScreenInit();
    pspDebugScreenClear();
    pspDebugScreenPrintf("\nPurgatory -NARAKU-\n\nERROR:\n%s\n", message);
    pspDebugScreenPrintf("\nHOME: exit\n");
    while (1) sceDisplayWaitVblankStart();
}

/* Large files are read in 64 KB pieces. The music thread reads its next
 * buffer from the same memory stick; between pieces it gets the device
 * within a few milliseconds instead of waiting for a whole 1 MB atlas,
 * which made music stutter while a map loaded. */
#define FILE_READ_CHUNK (64u * 1024u)

static size_t read_chunked(void *dst, size_t size, FILE *f)
{
    size_t done = 0;
    while (done < size) {
        size_t want = size - done;
        size_t got;
        if (want > FILE_READ_CHUNK) want = FILE_READ_CHUNK;
        got = fread((uint8_t *)dst + done, 1, want, f);
        done += got;
        if (got != want) break;
    }
    return done;
}

/* Reads an open plain file of exactly expected_size bytes and closes it. */
static void *load_plain_file(FILE *f, size_t expected_size)
{
    void *data = memalign(16, expected_size);
    if (!data) {
        fclose(f);
        return NULL;
    }

    size_t got = read_chunked(data, expected_size, f);
    int extra = fgetc(f);
    fclose(f);

    if (got != expected_size || extra != EOF) {
        free(data);
        return NULL;
    }

    sceKernelDcacheWritebackInvalidateAll();
    return data;
}

#ifdef NARAKU_COMPRESSED_ASSETS
/* Whether the installed assets are compressed: -1 not known yet, 0 plain
 * files (a game folder installed for PPSSPP), 1 NAME.z files (release).
 * Opening a missing file costs about 80 ms on a memory stick, so once a
 * plain file was found where no .z exists, plain files are tried first. */
static int g_assets_compressed = -1;
#endif

static void *load_exact_file(const char *path, size_t expected_size)
{
#ifdef NARAKU_COMPRESSED_ASSETS
    if (g_assets_compressed == 0) {
        FILE *f = fopen(path, "rb");
        if (f) return load_plain_file(f, expected_size);
    }
    char compressed_path[256];
    int path_len = snprintf(compressed_path, sizeof(compressed_path), "%s.z", path);
    if (path_len > 0 && (size_t)path_len < sizeof(compressed_path)) {
        /* With an asset pack, a .z it does not hold is not in the folder
         * either: skip the ~80 ms failed open. */
        FILE *zf = pack_lacks(compressed_path) ? NULL : fopen(compressed_path, "rb");
        if (zf) {
            g_assets_compressed = 1;
            long compressed_len;
            uint8_t *compressed = NULL;
            void *data = NULL;
            uLongf output_len = (uLongf)expected_size;
            int ok = 0;
            if (fseek(zf, 0, SEEK_END) == 0 &&
                (compressed_len = ftell(zf)) > 0 &&
                fseek(zf, 0, SEEK_SET) == 0) {
                compressed = (uint8_t *)malloc((size_t)compressed_len);
                data = memalign(16, expected_size);
                if (compressed && data &&
                    read_chunked(compressed, (size_t)compressed_len, zf) == (size_t)compressed_len &&
                    uncompress((Bytef *)data, &output_len, (const Bytef *)compressed,
                               (uLong)compressed_len) == Z_OK &&
                    output_len == (uLongf)expected_size)
                    ok = 1;
            }
            fclose(zf);
            free(compressed);
            if (ok) {
                sceKernelDcacheWritebackInvalidateAll();
                return data;
            }
            free(data);
            return NULL;
        }
    }
#endif
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
#ifdef NARAKU_COMPRESSED_ASSETS
    if (g_assets_compressed < 0) g_assets_compressed = 0;
#endif
    return load_plain_file(f, expected_size);
}

#ifdef NARAKU_SWIZZLE_TEXTURES
/* Replace a freshly loaded plain texture with a swizzled copy. On any
 * failure the plain texture is kept and drawn unswizzled. */
static void *texture_swizzle_loaded(void *texture, int width, int height)
{
    uint32_t *out;
    if (!texture || (width & 3) || (height & 7)) return texture;
    out = (uint32_t *)memalign(16, (size_t)width * (size_t)height * 4u);
    if (!out) return texture;
    if (!texture_mark_swizzled(out)) { free(out); return texture; }
    swizzle_8888(out, (const uint32_t *)texture, width, height);
    free(texture);
    sceKernelDcacheWritebackRange(out, (unsigned int)(width * height * 4));
    return out;
}

static void texture_free(void *texture)
{
    texture_forget(texture);
    free(texture);
}
#else
static inline void *texture_swizzle_loaded(void *texture, int width, int height)
{
    (void)width; (void)height;
    return texture;
}
#define texture_free free
#endif

/* The player's frames at the size they are drawn (24x39 from 48x78).
 * Shrinking the full-size frames on the fly with linear filtering averaged
 * every edge and thin strand of hair with the transparent pixels around it,
 * so the heroine looked see-through, more so as she moved. Here each 2x2
 * block keeps its most opaque pixel's alpha and the alpha-weighted colour,
 * and the frames are drawn pixel for pixel (draw_character_frame_half).
 * Frame p of row r sits at (p * CHAR_HALF_SLOT_W, r * CHAR_HALF_SLOT_H).
 * Only this copy is kept: it ships as NAME_half.rgba8888
 * (tools/half_char_atlases.py, the same arithmetic), and is made here from
 * the full NAME_atlas.rgba8888 when an older install lacks it. */
#define CHAR_HALF_W 128
#define CHAR_HALF_H 256
#define CHAR_HALF_BYTES (CHAR_HALF_W * CHAR_HALF_H * 4)
#define CHAR_HALF_SLOT_W 25
#define CHAR_HALF_SLOT_H 40
#define CHAR_HALF_ROWS (CHAR_ATLAS_H / CHAR_SLOT_H)

static void *char_half_atlas(const uint32_t *src)
{
    uint32_t *out;
    int r, p, x, y;
    if (!src) return NULL;
    out = (uint32_t *)memalign(16, CHAR_HALF_W * CHAR_HALF_H * 4);
    if (!out) return NULL;
    memset(out, 0, CHAR_HALF_W * CHAR_HALF_H * 4);
    for (r = 0; r < CHAR_HALF_ROWS; ++r)
        for (p = 0; p < 3; ++p) {
            int sx = p * CHAR_SLOT_W + 1, sy = r * CHAR_SLOT_H + 1;
            for (y = 0; y < CHAR_SRC_H / 2; ++y)
                for (x = 0; x < CHAR_SRC_W / 2; ++x) {
                    unsigned int sum_a = 0, max_a = 0, cr = 0, cg = 0, cb = 0, i;
                    for (i = 0; i < 4; ++i) {
                        uint32_t c = src[(sy + 2 * y + (i >> 1)) * CHAR_ATLAS_W + sx + 2 * x + (i & 1)];
                        unsigned int a = c >> 24;
                        sum_a += a;
                        if (a > max_a) max_a = a;
                        cr += (c & 0xFF) * a;
                        cg += ((c >> 8) & 0xFF) * a;
                        cb += ((c >> 16) & 0xFF) * a;
                    }
                    if (sum_a)
                        out[(r * CHAR_HALF_SLOT_H + y) * CHAR_HALF_W + p * CHAR_HALF_SLOT_W + x] =
                            (max_a << 24) | ((cb / sum_a) << 16) | ((cg / sum_a) << 8) | (cr / sum_a);
                }
        }
    sceKernelDcacheWritebackRange(out, CHAR_HALF_W * CHAR_HALF_H * 4);
    return texture_swizzle_loaded(out, CHAR_HALF_W, CHAR_HALF_H);
}

/* The school scenes (Maps 012, 030, 039) walk detailed people, kept at PC
 * size (48x78 frames at odd atlas positions) and drawn at half size. Scaled
 * by the GE, a person moving 0.75 px a frame either stuttered on whole
 * pixels (a step of 1, 1, 1, 0) or flickered at fractions (the half-size
 * sampling changed with each position). This half-size copy, 2x2 blocks
 * from (1,1) with alpha-weighted colour as the player's own, is drawn 1:1 at
 * the exact position instead: smooth while walking, sharp when standing. */
#define EVENT_HALF_W 256
#define EVENT_HALF_H 256
static int event_half_people_map(int map_id)
{
    return map_id == 12 || map_id == 30 || map_id == 39;
}

static void *event_half_atlas(const uint32_t *src)
{
    uint32_t *out;
    int x, y;
    if (!src) return NULL;
    out = (uint32_t *)memalign(16, EVENT_HALF_W * EVENT_HALF_H * 4);
    if (!out) return NULL;
    for (y = 0; y < EVENT_HALF_H; ++y)
        for (x = 0; x < EVENT_HALF_W; ++x) {
            unsigned int sum_a = 0, max_a = 0, cr = 0, cg = 0, cb = 0, i;
            for (i = 0; i < 4; ++i) {
                int sx = 2 * x + 1 + (int)(i & 1), sy = 2 * y + 1 + (int)(i >> 1);
                uint32_t c, a;
                if (sx >= 512 || sy >= 512) continue;
                c = src[sy * 512 + sx];
                a = c >> 24;
                sum_a += a;
                if (a > max_a) max_a = a;
                cr += (c & 0xFF) * a;
                cg += ((c >> 8) & 0xFF) * a;
                cb += ((c >> 16) & 0xFF) * a;
            }
            out[y * EVENT_HALF_W + x] = sum_a
                ? (max_a << 24) | ((cb / sum_a) << 16) | ((cg / sum_a) << 8) | (cr / sum_a) : 0;
        }
    sceKernelDcacheWritebackRange(out, EVENT_HALF_W * EVENT_HALF_H * 4);
    return texture_swizzle_loaded(out, EVENT_HALF_W, EVENT_HALF_H);
}

/* A character's drawn-size atlas, given the full atlas's name
 * (".../NAME_atlas.rgba8888"): "enri_half.rgba8888", "actor%02d_half.rgba8888". */
static void *load_char_half(const char *atlas_path)
{
    char path[160];
    const char *tail = strstr(atlas_path, "_atlas.rgba8888");
    void *half = NULL, *full;
    if (tail) {
        snprintf(path, sizeof(path), "%.*s_half.rgba8888", (int)(tail - atlas_path), atlas_path);
        half = load_exact_file(path, CHAR_HALF_BYTES);
    }
    if (half) {
        sceKernelDcacheWritebackRange(half, CHAR_HALF_BYTES);
        return texture_swizzle_loaded(half, CHAR_HALF_W, CHAR_HALF_H);
    }
    full = load_exact_file(atlas_path, CHAR_ATLAS_BYTES);
    half = char_half_atlas((const uint32_t *)full);
    free(full);
    return half;
}

static void *g_char_half;            /* Enri's, owned by main */
static void *g_player_half;          /* the current leader's */

/* The current leader's atlas; only the selected alternate one is kept
 * (128 KiB). Enri's stays owned by main; no per-frame file reads. */
static void *player_form_texture(void *normal)
{
    static void *alternate;
    static int loaded_actor;
    int actor=player_form_actor();
    char path[128];
    if(actor==1) {
        if(alternate) {texture_free(alternate);alternate=NULL;loaded_actor=0;}
        g_player_half=normal;
        return normal;
    }
    if(actor!=loaded_actor) {
        if(alternate) texture_free(alternate);
        snprintf(path,sizeof(path),ASSET_ROOT "actor%02d_atlas.rgba8888",actor);
        alternate=load_char_half(path);
        loaded_actor=actor;
    }
    g_player_half = alternate ? alternate : normal;
    return g_player_half;
}

static void *load_whole_file(const char *path, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }

    long len = ftell(f);
    if (len <= 0) {
        fclose(f);
        return NULL;
    }

    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }

    void *data = memalign(16, (size_t)len);
    if (!data) {
        fclose(f);
        return NULL;
    }

    size_t got = read_chunked(data, (size_t)len, f);
    fclose(f);

    if (got != (size_t)len) {
        free(data);
        return NULL;
    }

    if (out_size) *out_size = (size_t)len;
    sceKernelDcacheWritebackInvalidateAll();
    return data;
}
