#include <assert.h>
#include "runtime/game_path.h"

static int local(void) { return 1; }
static int absent(void) { return 0; }

int main(void)
{
    char path[GAME_PATH_CAP], oversized[GAME_PATH_CAP + 4];
    assert(game_dir_init("ms0:/PSP/GAME/NARAKU/EBOOT.PBP", absent));
    assert(game_path(path, "save06.bin"));
    assert(!strcmp(path, "ms0:/PSP/GAME/NARAKU/save06.bin"));
    assert(game_dir_init("ms0:/Downloads/My Game/EBOOT.PBP", local));
    assert(game_path(path, "assets/assets.pak"));
    assert(!strcmp(path, "ms0:/Downloads/My Game/assets/assets.pak"));
    assert(!strcmp(game_led, "ms0:/Downloads/My Game/naraku_led.prx"));
    assert(!strcmp(game_log, "ms0:/Downloads/My Game/naraku_log.txt"));
    assert(game_dir_init("ef0:/PSP/GAME/Alt/EBOOT.PBP", absent));
    assert(!strcmp(game_dir, "ef0:/PSP/GAME/Alt/"));
    assert(game_dir_init("EBOOT.PBP", local) && !strcmp(game_dir, "./"));
    assert(game_dir_init(NULL, absent) && !strcmp(game_dir, GAME_DEFAULT_DIR));
    assert(game_dir_init("host0:/Games/Purgatory -NARAKU-/EBOOT.PBP", absent));
    assert(game_path(path, "config.bin"));
    assert(!strcmp(path, "host0:/Games/Purgatory -NARAKU-/config.bin"));
    memset(oversized, 'x', sizeof(oversized));
    oversized[sizeof(oversized)-2] = '/';
    oversized[sizeof(oversized)-1] = 0;
    assert(!game_path(path, oversized));
    assert(!game_dir_init(oversized, absent));
    return 0;
}
