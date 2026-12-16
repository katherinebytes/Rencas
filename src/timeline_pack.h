#ifndef RENCAS_TIMELINE_PACK_H
#define RENCAS_TIMELINE_PACK_H
#include <stdint.h>
/* Reads the timed visual steps before a story frame. */
int rencas_read_timeline(uint32_t index,unsigned char *data,unsigned capacity);
#endif
