#ifndef RENCAS_FRAME_PACK_H
#define RENCAS_FRAME_PACK_H
#include <stdint.h>
/* Reading a frame returns its original UTF-8 dialogue, including Ren'Py tags. */
typedef struct { uint32_t state,side,nvl_start; unsigned speaker,interact,standalone,centered; } RencasFrame;
int rencas_read_frame(uint32_t index,RencasFrame *frame,char *text,unsigned capacity);
/* Scene: nvl, window, layer count, followed by variable-size layer records. */
int rencas_read_scene(uint32_t index,unsigned char *data,unsigned capacity);
int rencas_totals(uint32_t *states,uint32_t *frames);
#endif
