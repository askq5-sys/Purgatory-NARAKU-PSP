/* Keep only a standing frame per actor while the slot menu is open.
 * Reading a slot never changes the current player's party membership. */
static void *g_save_preview[8];
static unsigned char g_save_preview_attempted[8];
static void clear_save_previews(void)
{
    int i;
    for(i=0;i<8;++i){free(g_save_preview[i]);g_save_preview[i]=NULL;}
    memset(g_save_preview_attempted,0,sizeof(g_save_preview_attempted));
}
/* One row of n texels at (x, y) of a CHAR_ATLAS_W-wide atlas. The player's
 * own atlas is kept swizzled for the GE (16-byte x 8-row blocks), so it is
 * read block by block; a plain copy of its rows gave a smear of noise. */
static void save_preview_copy_row(uint32_t *out,const void *atlas,int x,int y,int n)
{
    const uint32_t *t=(const uint32_t*)atlas;int i;
#ifdef NARAKU_TEXTURE_SWIZZLE_H
    if(texture_is_swizzled(atlas)) {
        for(i=0;i<n;++i) {
            int tx=x+i;
            out[i]=t[((y>>3)*(CHAR_ATLAS_W>>2)+(tx>>2))*32+(y&7)*4+(tx&3)];
        }
        return;
    }
#endif
    for(i=0;i<n;++i)out[i]=t[y*CHAR_ATLAS_W+x+i];
}

static void *save_preview_texture(int actor)
{
    int index=actor==1?0:actor-3,y;
    void *source=NULL;unsigned char *texture;char path[128];
    if(index<0 || index>=8)index=0;
    if(g_save_preview_attempted[index])return g_save_preview[index];
    g_save_preview_attempted[index]=1;
    if(index==0)source=g_ui_char_atlas;
    else {
        snprintf(path,sizeof(path),ASSET_ROOT "actor%02d_atlas.rgba8888",actor);
        source=load_exact_file(path,CHAR_ATLAS_BYTES);
    }
    if(!source)return NULL;
    texture=calloc(64*128,4);
    if(texture)for(y=0;y<CHAR_SRC_H;++y)
        save_preview_copy_row((uint32_t*)texture+(y+1)*64+1,source,CHAR_SLOT_W+1,y+1,CHAR_SRC_W);
    if(index!=0)free(source);
    if(texture)sceKernelDcacheWritebackInvalidateAll();
    g_save_preview[index]=texture;return texture;
}
