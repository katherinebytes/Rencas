#ifndef RENCAS_ASSET_PACK_H
#define RENCAS_ASSET_PACK_H
#include <stdint.h>
#define RNC_GLYPHS 151
typedef struct {
 unsigned char normal[RNC_GLYPHS][14],compact[RNC_GLYPHS][7];
 unsigned char snow[5][16],title_snow[10][16];
} RencasInterface;
/* 1 loaded, 0 legacy or absent, -1 damaged, -2 insufficient memory. */
int rencas_load_interface(RencasInterface **result);
int rencas_read_menu(unsigned index,uint16_t *pixels);

/* Draw an asset from the external pack onto a 384x216 RGB565 framebuffer.
   Returns 0 on success; negative means missing, invalid or unreadable. */
int rencas_draw_asset(uint32_t asset_id, uint16_t *framebuffer, int x, int y);
int rencas_draw_asset_blended(uint32_t asset_id, uint16_t *framebuffer, int x, int y, unsigned mode, unsigned opacity);
/* Centre an image, downscaling oversized assets to fit the display. */
int rencas_draw_asset_fitted(uint32_t asset_id, uint16_t *framebuffer);
int rencas_draw_asset_rect(uint32_t asset_id, uint16_t *framebuffer, int x, int y, int width, int height);
int rencas_draw_asset_zoom(uint32_t asset_id, uint16_t *framebuffer, int x, int y);
typedef struct { unsigned zoom,anchor_x,anchor_y,pos_x,pos_y,flags; int dx,dy; } RencasTransform;
int rencas_draw_asset_transformed(uint32_t asset_id,uint16_t *framebuffer,int x,int y,unsigned mode,unsigned opacity,const RencasTransform *transform);
void rencas_asset_cache_clear(void);
void rencas_asset_cache_release(void);
const unsigned char *rencas_asset_cache_view(uint32_t id,unsigned *channels,unsigned *width,unsigned *height,unsigned *capacity);
void rencas_asset_cache_enabled(int enabled);
void rencas_tile_cache_enabled(int enabled);
void rencas_tile_cache_resize(unsigned slots);
void rencas_tile_cache_clear(void);
void rencas_snow_cache_begin(uint32_t id);
void rencas_snow_cache_release(void);
int rencas_snow_cache_ready(uint32_t id);
int rencas_snow_cache_pixel(unsigned position,unsigned *color,unsigned *alpha);
#endif
