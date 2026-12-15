/* Keep a standing frame per actor for the slot menu (kept between visits).
 * Reading a slot never changes the current player's party membership. */
static void *g_save_preview[8];
static unsigned char g_save_preview_attempted[8];
static void __attribute__((unused)) clear_save_previews(void)
{
    int i;
    for(i=0;i<8;++i){free(g_save_preview[i]);g_save_preview[i]=NULL;}
    memset(g_save_preview_attempted,0,sizeof(g_save_preview_attempted));
}
static void forget_player_save_preview(void)
{
    free(g_save_preview[0]);g_save_preview[0]=NULL;g_save_preview_attempted[0]=0;
}
/* One row of n texels at (x, y) of a CHAR_HALF_W-wide atlas. The atlases
 * are kept swizzled for the GE (16-byte x 8-row blocks), so it is read
 * block by block; a plain copy of its rows gave a smear of noise. */
static void save_preview_copy_row(uint32_t *out,const void *atlas,int x,int y,int n)
{
    const uint32_t *t=(const uint32_t*)atlas;int i;
#ifdef NARAKU_TEXTURE_SWIZZLE_H
    if(texture_is_swizzled(atlas)) {
        for(i=0;i<n;++i) {
            int tx=x+i;
            out[i]=t[((y>>3)*(CHAR_HALF_W>>2)+(tx>>2))*32+(y&7)*4+(tx&3)];
        }
        return;
    }
#endif
    for(i=0;i<n;++i)out[i]=t[y*CHAR_HALF_W+x+i];
}

/* The standing frame (facing down) at the size the player is drawn, in a
 * 32x64 texture with a 1-texel border. */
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
        source=load_char_half(path);
    }
    if(!source)return NULL;
    texture=calloc(32*64,4);
    if(texture)for(y=0;y<CHAR_DST_H;++y)
        save_preview_copy_row((uint32_t*)texture+(y+1)*32+1,source,CHAR_HALF_SLOT_W,y,CHAR_DST_W);
    if(index!=0)texture_free(source);
    if(texture)sceKernelDcacheWritebackInvalidateAll();
    g_save_preview[index]=texture;return texture;
}
