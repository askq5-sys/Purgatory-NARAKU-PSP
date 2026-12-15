"""Exercise the three blocking NPC moves in Map095 with the real C route tick."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
main = (root / "main.c").read_text()
pages = (root / "runtime/vm_pages.inc").read_text()
routes = (root / "runtime/event_routes.inc").read_text()

prelude = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "runtime/player_animation.h"
#include "runtime/laser_chase_trail.h"
#define MAX_EVENT_ID 160
static uint8_t g_switches[1601];
typedef struct {int id, vm_event_count, vm_bin;} MapState;
typedef struct {int event_id, x, y;} VmEventRecord;
typedef struct {int priority, flags;} VmPageRecord;
static MapState map = {95, 4, 1};
static VmEventRecord actors[] = {{3,0,14}, {7,1,14}, {6,10,37}, {4,10,35}};
static int vm_read_event(const MapState *m, int i, VmEventRecord *ev) {
    *ev = actors[i];
    return 1;
}
static int vm_active_page(const MapState *m, const VmEventRecord *ev, VmPageRecord *p) {
    int id = ev->event_id;
    int active = id == 3 ? g_switches[927] : id == 7 ? g_switches[939] : g_switches[929];
    *p = active ? (VmPageRecord){1, id==3 ? 80 : id==7 ? 78 : id==6 ? 84 : 20}
                : (VmPageRecord){0, 13};
    return 1;
}
static int vm_active_page_index(const MapState *m, const VmEventRecord *ev,
                                VmPageRecord *p, int *index) {
    *index = 1;
    return vm_active_page(m, ev, p);
}
static int read_u16_le(const uint8_t *p) { return p[0] | p[1]<<8; }
static void play_vm_se_params(int a,int b,int c,int d) {}
static int event_block_at(const MapState *m,int x,int y) { abort(); }
static int pass_mask_at(const MapState *m,int x,int y) {
    if (y == 14 && x >= 0 && x <= 6) return x == 0 ? 4 : x == 6 ? 7 : 6;
    if (x == 10 && y >= 35 && y <= 40) return y <= 37 ? 11 : 9;
    if (y == 41 && x >= 10 && x <= 15) return x == 10 ? 12 : x == 15 ? 7 : 6;
    return x == 15 && y == 42 ? 9 : 0;
}
"""
body = (
    main[main.index("static float g_event_shift_x"):main.index("static EventRoute g_player_route;")]
    + pages[pages.index("static int is_chase_enemy("):pages.index("static int vm_find_event_at(")]
    + pages[pages.index("static int vm_event_blocks_except("):pages.index("static int vm_event_blocks_at(")]
    + routes[routes.index("static int event_route_can_step("):routes.index('#include "s003_routes.h"')]
)
cases = r"""
static void start(int id, const char *steps, int flags) {
    uint8_t commands[100] = {0};
    int count = strlen(steps);
    assert(count <= 20);
    for (int i=0; i<count; ++i) {
        char c = steps[i];
        commands[5*i] = c=='R' ? 3 : c=='D' ? 1 : c=='F' ? 16 : 29;
        if (c=='4' || c=='5') commands[5*i+1] = c-'0';
    }
    assert(start_event_route(&map,id,commands,count,flags));
}
static void finish(int id, int dx, int dy) {
    for (int i=0; i<360 && g_routes[id].records; ++i) tick_event_routes(&map);
    assert(!g_routes[id].records);
    assert(g_event_shift_x[id]==dx && g_event_shift_y[id]==dy);
}
int main(void) {
    g_switches[927]=1;
    start(3,"R",4);
    finish(3,1,0);
    g_event_shift_x[3]=0;
    g_switches[939]=1;
    start(3,"R",4);
    /* A blocked actor must retry, even after the old 180-frame timeout. */
    for (int i=0; i<240; ++i) tick_event_routes(&map);
    assert(g_routes[3].records && g_routes[3].index==0);
    start(7,"RRRRR",2);
    finish(3,1,0);
    finish(7,5,0);
    g_switches[929]=1;
    start(6,"DDDDRRRR4RD",4);
    finish(6,5,5);
    start(4,"5DDDDDDRRRR4RF",4);
    finish(4,5,6);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / "map095.c"
    exe = Path(tmp) / "map095"
    src.write_text(prelude + body + cases)
    subprocess.run(["cc", "-std=c99", "-I", str(root), str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=10)
print("PASS: Map095 forced moves finish at the intended cells after the path clears")
