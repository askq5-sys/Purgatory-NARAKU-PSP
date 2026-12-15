import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
from source_util import main_source
"""Run the real slot UI with disabled menu saving and a held opening button."""
from pathlib import Path
import re,subprocess,tempfile
r=Path(__file__).resolve().parents[1];s=main_source(r)
a=s.index('static int ui_save_load_scene(');b=s.index('static const char *title_path_for_language',a)
pre=r'''#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef struct{uint32_t Buttons;}SceCtrlData;
typedef struct{int unused;}ProgressState;
static int g_save_enabled,g_language,frames,reads,saved,cancel;
static void *g_ui_char_atlas;
#define SAVE_SLOT_COUNT 20
#define PSP_CTRL_UP 4
#define PSP_CTRL_DOWN 8
#define PSP_CTRL_LTRIGGER 16
#define PSP_CTRL_RTRIGGER 32
#define PSP_CTRL_LEFT 64
#define PSP_CTRL_RIGHT 128
#define PSP_CTRL_TRIANGLE 256
#define PSP_CTRL_SQUARE 512
#include <errno.h>
#define game_remove remove  /* host stub uses absolute paths */
#define SE_UI_OK_PATH "ok"
#define ui_panel(...) ((void)0)
#define ui_dialog_button(...) ((void)0)
#define draw_utf8_wrapped(...) ((void)0)
static int ui_cursor_blink_alpha(unsigned int f,int u){return 255;}
static const char *save_delete_label(int id){return "";}
static const char *slot_confirm_label(int id){return "%d";}
static void save_slot_path(int slot,char*p,size_t n){snprintf(p,n,"/nonexistent/%d",slot);}
static void slot_meta_forget(int slot){}
#define UI_L_SAVE_PROMPT 1
#define UI_L_LOAD_PROMPT 2
#define UI_L_FILE 3
#define CHAR_ATLAS_W 512
#define CHAR_ATLAS_H 512
#define CHAR_SLOT_W 48
#define CHAR_SRC_W 48
#define CHAR_SRC_H 96
#define GU_LINEAR 1
#define SE_UI_CURSOR_PATH "cursor"
#define SE_UI_SAVE_PATH "save"
#define SE_UI_LOAD_PATH "load"
#define SE_UI_BUZZER_PATH "buzz"
#define SE_UI_CANCEL_PATH "cancel"
#define ui_draw_save_background(...) ((void)0)
#define draw_naraku_window(...) ((void)0)
#define ui_inventory_name(...) ((void)0)
#define draw_solid_rect(...) ((void)0)
#define draw_vertical_gradient_rect(...) ((void)0)
#define GU_RGBA(r,g,b,a) 0u
static int g_ui_text_alpha;
#define bind_texture_8888(...) ((void)0)
#define set_pixel_art_texture_state(...) ((void)0)
#define sceGuTexFilter(...) ((void)0)
#define draw_bound_rect(...) ((void)0)
#define ui_format_playtime(...) ((void)0)
#define play_se_async(...) ((void)0)
static void ui_frame_begin(void){assert(++frames<60);}
#define draw_writing_icon(...) ((void)0)
#define ui_draw_status(...) ((void)0)
static void ui_frame_end(void){}
static int ui_label_text(int k,int l,const char **p,size_t *n){return 0;}
static int meta_reads[32];static int save_slot_metadata(int slot,int *m,int *x,int *y,uint32_t*t,int*actor){++meta_reads[slot];return 0;}
static int save_slot_exists(int slot){return 0;}
static void clear_save_previews(void){}static void forget_player_save_preview(void){}static int save_slot_metadata_kept(int slot,int *m,int *x,int *y,uint32_t*t,int*actor){return save_slot_metadata(slot,m,x,y,t,actor);}
static void *save_preview_texture(int actor){(void)actor;return NULL;}
static int load_from_slot(int slot,ProgressState*p){return 0;}
static uint32_t ui_ok_mask(void){return 1;}
static uint32_t ui_cancel_mask(void){return 2;}
static uint32_t ui_page_mask(uint32_t m){return m & ~3u;}
static void sceCtrlPeekBufferPositive(SceCtrlData*p,int n){p->Buttons=reads==0?1:reads==1?0:cancel?2:1;++reads;}
static int save_to_slot(int slot,int map,int x,int y,int dir){assert(frames==3&&slot==1&&map==57&&x==9&&y==5&&dir==2);++saved;return 1;}
'''
post='''int main(void){assert(!g_save_enabled);assert(ui_save_load_scene(1,57,9,5,2,NULL)==1&&saved==1&&frames==44);frames=reads=0;cancel=1;assert(ui_save_load_scene(1,57,9,5,2,NULL)==0&&saved==1&&frames==2);
/* Each visible slot's header was read once per visit, the saved one again
 * to show the new save while the memory-stick icon is up (41 frames). */
assert(meta_reads[1]==3);for(int i=2;i<=5;++i)assert(meta_reads[i]==2);assert(meta_reads[6]==0);return 0;}'''
with tempfile.TemporaryDirectory()as tmp:
 p=Path(tmp)/'save.c';exe=Path(tmp)/'save';p.write_text(pre+s[a:b]+post)
 subprocess.run(['cc','-std=c99',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
print('PASS: direct book Save opens with menu saving disabled, release arms confirmation, current coordinates saved, cancellation does not save; slot headers are read once per visit')
