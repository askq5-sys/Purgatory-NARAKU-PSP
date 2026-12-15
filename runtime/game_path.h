#ifndef NARAKU_GAME_PATH_H
#define NARAKU_GAME_PATH_H
#include <string.h>
#include <errno.h>

#ifndef NARAKU_GAME_DIR
#define NARAKU_GAME_DIR "NARAKU"
#endif
#define GAME_DEFAULT_DIR "ms0:/PSP/GAME/" NARAKU_GAME_DIR "/"
#define GAME_PATH_CAP 512

/* Keep asset keys short. Expand only at the OS boundary, in caller-owned
 * storage so audio, drawing and save operations cannot overwrite each other. */
static char game_dir[GAME_PATH_CAP];
static char game_log[GAME_PATH_CAP], game_prev_log[GAME_PATH_CAP];
static char game_led[GAME_PATH_CAP];

static int game_path(char out[GAME_PATH_CAP], const char *name)
{
    size_t root = strlen(game_dir), len = strlen(name);
    if (len >= GAME_PATH_CAP - root) {
        errno = ENAMETOOLONG;
        return 0;
    }
    memcpy(out, game_dir, root);
    memcpy(out + root, name, len + 1);
    return 1;
}

/* A supplied boot directory wins even if its data is broken. Never silently
 * mix a second installation's assets or saves into the selected game. */
static int game_dir_init(const char *boot, int (*has_local_data)(void))
{
    const char *slash = boot ? strrchr(boot, '/') : NULL;
    if (slash) {
        size_t len = (size_t)(slash - boot) + 1;
        if (len >= sizeof(game_dir)) return 0;
        memcpy(game_dir, boot, len);
        game_dir[len] = 0;
    } else {
        strcpy(game_dir, has_local_data() ? "./" : GAME_DEFAULT_DIR);
    }
    return game_path(game_log, "naraku_log.txt") &&
           game_path(game_prev_log, "naraku_log_prev.txt") &&
           game_path(game_led, "naraku_led.prx");
}
#endif
