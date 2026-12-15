import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from source_util import main_source
from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1];s=main_source(r);a=s.index('static char *style_green_key_dialogue(');b=s.index('/* Reflow the PC-authored',a)
pre=r'''#include <stdint.h>
#define PERF_COUNT(c) ((void)0)
#define PERF_TIME_BEGIN(n) do { } while (0)
#define PERF_TIME_END(n, m) do { } while (0)
#define PERF_TIME_LOG(n, l, ...) do { } while (0)
#define DIAG_LOG(...) ((void)0)
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define PSP_CTRL_CROSS 1
#define PSP_CTRL_CIRCLE 2
static uint32_t ui_ok_mask(void){return PSP_CTRL_CROSS;}
static uint32_t ui_cancel_mask(void){return PSP_CTRL_CIRCLE;}
typedef struct {int id;} MapState;
typedef struct {uint32_t Buttons;} SceCtrlData;
static int g_language,g_runtime_message_active,g_runtime_message_surface_ready,g_runtime_message_openness;
static int g_message_ink_dark,g_runtime_message_transparent,g_world_tone_target_r,g_world_tone_target_g,g_world_tone_target_b;
static const char*g_runtime_speaker,*g_runtime_message;
static size_t g_runtime_speaker_len,g_runtime_message_len;
static int frames,rebuilt;
static int latin_word_cp(unsigned c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
static int parse_text_color_escape(const char**p,const char*end,int*color){return 0;}
static int vm_text_has_visible_content(const char*p,size_t n){return p&&n;}
static void rebuild_runtime_message_surface(void){const char*t="Obtained an Iron Key.";assert(g_runtime_message_len==strlen(t)&&!memcmp(g_runtime_message,t,strlen(t)));rebuilt++;}
static void vm_render_frame(const MapState*m,void*a,int x,int y,int d,int z,int q){assert(++frames<100);}
static void sceCtrlPeekBufferPositive(SceCtrlData*p,int n){p->Buttons=0;}
'''
import json
message="Obtained an Iron Key."+chr(92)+"^"+chr(10)
post='int main(void){MapState m={24};const char*t='+json.dumps(message)+';vm_wait_text_page(&m,NULL,0,0,0,"",0,t,strlen(t),0);assert(rebuilt==1&&frames==46&&!g_runtime_message_active&&!g_runtime_message_openness);return 0;}'
with tempfile.TemporaryDirectory()as tmp:
 p=Path(tmp)/'t.c';e=Path(tmp)/'t';p.write_text(pre+s[a:b]+post);subprocess.run(['cc',str(p),'-o',str(e)],check=True);subprocess.run([str(e)],check=True)
print('PASS: original Iron Key notification preserves original case without control codes, advances with no input, and closes its window')
