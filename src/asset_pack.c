#include "asset_pack.h"
#include <fxcg/file.h>
#include <fxcg/heap.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "miniz/miniz_tinfl.h"

#define SCREEN_W 384
#define SCREEN_H 216
static const unsigned short image_path[]={ '\\','\\','f','l','s','0','\\','R','N','C','I','M','G','.','D','A','T',0 };
static unsigned char palette[1024],buffer[512],asset_index[512*16];
static uint32_t cached_count;
/* One DEFLATE history, reused for each independently compressed image. */
static unsigned char *inflate_window;
static tinfl_decompressor inflator;
static uint32_t be32(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static unsigned be16(const unsigned char *p){return ((unsigned)p[0]<<8)|p[1];}
static int read_at(int handle, void *dest, int size, int pos){return Bfile_ReadFile_OS(handle,dest,size,pos)==size;}
/* RNU1 follows the final RNG3 stream. The index and image cache never see it.
   Full screens stay on disk. Only the two fonts and snow masks need heap. */
#define MENU_BYTES (SCREEN_W * SCREEN_H * 2)
static uint32_t menu_offset, menu_hash[2];

static uint32_t ui_checksum(const void *block, unsigned length){
 const unsigned char *p=block;
 uint32_t value=2166136261u;
 while(length--)value=(value^*p++)*16777619u;
 return value;
}

int rencas_load_interface(RencasInterface **result){
 unsigned char header[16],last[16],footer[24];
 uint32_t count,offset,end;
 int h,size,status=0;
 RencasInterface *tables;
 *result=0;
 menu_offset=0;
 h=Bfile_OpenFile_OS(image_path,READ,0);
 if(h<0)return 0;
 size=Bfile_GetFileSize_OS(h);
 if(size<32||!read_at(h,header,16,0)||be32(header)!=0x524e4733u)goto done;
 count=be32(header+8);
 if(!count||count>512||be32(header+4)!=3||be32(header+12)!=16||
    !read_at(h,last,16,16*count))goto done;
 offset=be32(last+4);
 if(offset>(unsigned)size||be32(last+8)>(unsigned)size-offset)goto done;
 end=offset+be32(last+8);
 if(end==(unsigned)size)goto done; /* Legacy pack. */
 status=-1;
 offset=(end+3u)&~3u;
 if(offset>(unsigned)size||(unsigned)size-offset!=2*MENU_BYTES+sizeof(*tables)+sizeof(footer)||
    !read_at(h,footer,sizeof(footer),size-sizeof(footer))||
    be32(footer)!=0x524e5531u||be32(footer+4)!=offset||be32(footer+8)!=RNC_GLYPHS)goto done;
 tables=sys_malloc(sizeof(*tables));
 if(!tables){status=-2;goto done;}
 if(!read_at(h,tables,sizeof(*tables),offset+2*MENU_BYTES)||
    ui_checksum(tables,sizeof(*tables))!=be32(footer+20)){
  sys_free(tables);
  goto done;
 }
 menu_hash[0]=be32(footer+12);
 menu_hash[1]=be32(footer+16);
 menu_offset=offset;
 *result=tables;
 status=1;
done:
 Bfile_CloseFile_OS(h);
 return status;
}

int rencas_read_menu(unsigned index,uint16_t *pixels){
 int h,ok;
 if(!menu_offset||index>1||!pixels)return 0;
 h=Bfile_OpenFile_OS(image_path,READ,0);
 if(h<0)return 0;
 ok=read_at(h,pixels,MENU_BYTES,menu_offset+index*MENU_BYTES);
 Bfile_CloseFile_OS(h);
 return ok&&ui_checksum(pixels,MENU_BYTES)==menu_hash[index];
}

static unsigned short blend(unsigned short dst,const unsigned char *rgba,unsigned mode,unsigned opacity){
 unsigned a=rgba[3],dr=(dst>>11)&31,dg=(dst>>5)&63,db=dst&31;
 unsigned r=rgba[0]>>3,g=rgba[1]>>2,b=rgba[2]>>3;
 if(opacity<255)a=(a*opacity+127)/255;
 if(!a)return dst;
 if(mode==1){r=(dr*(r+1))>>5;g=(dg*(g+1))>>6;b=(db*(b+1))>>5;}
 else if(mode==2){r+=dr;g+=dg;b+=db;if(r>31)r=31;if(g>63)g=63;if(b>31)b=31;}
 if(a==255)return (r<<11)|(g<<5)|b;
 a++;r=(dr*(256-a)+r*a)>>8;g=(dg*(256-a)+g*a)>>8;b=(db*(256-a)+b*a)>>8;
 return (r<<11)|(g<<5)|b;
}
typedef struct {unsigned sw,sh,dw,dh,xe,ye,dx,dy;int row,ox,oy;} Fit;
/* The calculator toolchain does not supply variable unsigned division. */
static unsigned fit_divide(unsigned value,unsigned divisor){
 unsigned bit=1,result=0;
 while(divisor<=value/2 && divisor<=0x7fffffffu){divisor<<=1;bit<<=1;}
 while(bit){if(value>=divisor){value-=divisor;result|=bit;}divisor>>=1;bit>>=1;}
 return result;
}
static int fit_pixel(Fit *f,unsigned sx,int *x,int *y){
 int selected;
 if(!sx){f->xe=f->sw-f->dw;f->dx=0;f->ye+=f->dh;f->row=f->ye>=f->sh;if(f->row)f->ye-=f->sh;}
 f->xe+=f->dw;selected=f->xe>=f->sw;
 if(selected){f->xe-=f->sw;*x=f->ox+(int)f->dx++;*y=f->oy+(int)f->dy;}
 if(sx+1==f->sw && f->row)f->dy++;
 return selected&&f->row;
}
typedef struct {int x,y;unsigned zoom,width,flags;} TransformMap;
static void transformed_pixel(TransformMap *t,unsigned sx,unsigned sy,uint16_t color,unsigned alpha,uint16_t *fb,unsigned mode,unsigned opacity){
 int x0,x1,y0,y1,px,py;unsigned ix=(t->flags&1)?t->width-1-sx:sx;
 if(!alpha)return;
 x0=t->x+(int)((ix*t->zoom+255)>>8);x1=t->x+(int)(((ix+1)*t->zoom+255)>>8);
 y0=t->y+(int)((sy*t->zoom+255)>>8);y1=t->y+(int)(((sy+1)*t->zoom+255)>>8);
 if(x0<0)x0=0;if(y0<0)y0=0;if(x1>SCREEN_W)x1=SCREEN_W;if(y1>SCREEN_H)y1=SCREEN_H;
 for(py=y0;py<y1;py++)for(px=x0;px<x1;px++){uint16_t *dst=fb+py*SCREEN_W+px;
  if(!mode&&opacity==255&&alpha==255)*dst=color;
  else{unsigned char rgba[4]={(unsigned char)((color>>8)&0xf8),(unsigned char)((color>>3)&0xfc),(unsigned char)((color<<3)&0xf8),(unsigned char)alpha};*dst=blend(*dst,rgba,mode,opacity);}
 }
}
/* An optional one-image decoded cache. It is bounded to 256 KiB and is
   invalidated on scene changes; failure keeps the original streaming path. */
#define DECODE_CACHE_LIMIT (256u*1024u)
static unsigned char *decoded_cache;
static uint32_t decoded_id,decoded_size,decoded_capacity;
static unsigned decoded_channels,decoded_width,decoded_height;
static int decoded_enabled=1,decoded_failed;
/* Two bits per pixel plus one 16-bit partial-pixel index per 32 pixels.
   Only partially transparent pixels need their original RGB565 and alpha. */
#define SNOW_PIXELS (SCREEN_W*SCREEN_H)
#define SNOW_MAP_BYTES (SNOW_PIXELS/4u)
#define SNOW_BLOCKS (SNOW_PIXELS/32u)
#define SNOW_DATA_START (SNOW_MAP_BYTES+SNOW_BLOCKS*2u)
#define SNOW_COMPACT_SIZE (48u*1024u)
static unsigned char *snow_compact;
static uint32_t snow_compact_id;
static unsigned snow_compact_count,snow_compact_capacity;
static int snow_compact_state; /* 1 collecting, 2 complete, -1 unavailable */
void rencas_snow_cache_release(void){if(snow_compact)sys_free(snow_compact);snow_compact=0;snow_compact_id=0;snow_compact_state=0;snow_compact_count=snow_compact_capacity=0;}
void rencas_snow_cache_begin(uint32_t id){
 static const unsigned sizes[]={SNOW_COMPACT_SIZE,40u*1024u,32u*1024u,SNOW_DATA_START};unsigned i;
 if(snow_compact_id==id&&snow_compact_state)return;
 rencas_snow_cache_release();snow_compact_id=id;
 /* Free the optional large cache before allocating the compact form. */
 rencas_asset_cache_release();
 for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);i++){snow_compact=sys_malloc((int)sizes[i]);if(snow_compact){snow_compact_capacity=sizes[i];break;}}
 if(!snow_compact){snow_compact_state=-1;return;}
 memset(snow_compact,0,SNOW_MAP_BYTES);snow_compact_state=1;
}
int rencas_snow_cache_ready(uint32_t id){return snow_compact_id==id&&snow_compact_state==2;}
static void snow_compact_pixel(unsigned position,unsigned color,unsigned alpha){
 unsigned kind=alpha==0?0:alpha==255?1:2,slot;
 if(snow_compact_state!=1||position>=SNOW_PIXELS)return;
 if(!(position&31u)){slot=SNOW_MAP_BYTES+(position>>5)*2u;snow_compact[slot]=(unsigned char)(snow_compact_count>>8);snow_compact[slot+1]=(unsigned char)snow_compact_count;}
 snow_compact[position>>2]|=(unsigned char)(kind<<((position&3u)*2u));
 if(kind==2){slot=SNOW_DATA_START+snow_compact_count*3u;if(slot+3u>snow_compact_capacity){snow_compact_state=-1;return;}
  snow_compact[slot]=(unsigned char)(color>>8);snow_compact[slot+1]=(unsigned char)color;snow_compact[slot+2]=(unsigned char)alpha;snow_compact_count++;}
}
int rencas_snow_cache_pixel(unsigned position,unsigned *color,unsigned *alpha){
 unsigned kind,block,index,i,slot;if(snow_compact_state!=2||position>=SNOW_PIXELS)return -1;
 kind=(snow_compact[position>>2]>>((position&3u)*2u))&3u;
 if(kind!=2){*alpha=kind?255u:0u;*color=0;return 0;}
 block=position>>5;slot=SNOW_MAP_BYTES+block*2u;index=((unsigned)snow_compact[slot]<<8)|snow_compact[slot+1];
 for(i=block*32u;i<position;i++)if(((snow_compact[i>>2]>>((i&3u)*2u))&3u)==2u)index++;
 slot=SNOW_DATA_START+index*3u;*color=((unsigned)snow_compact[slot]<<8)|snow_compact[slot+1];*alpha=snow_compact[slot+2];return 0;
}
/* Seven decoded 64×64 RGBA tiles fit alongside the zoom-layer framebuffer
   under the shared 256 KiB cache budget. */
#define TILE_CACHE_SLOTS 16
#define TILE_CACHE_BYTES (64u*64u*3u)
static unsigned char *tile_cache;
static unsigned tile_slots;
static uint32_t tile_ids[TILE_CACHE_SLOTS],tile_indices[TILE_CACHE_SLOTS];
static unsigned tile_lengths[TILE_CACHE_SLOTS];
void rencas_tile_cache_clear(void){memset(tile_ids,0,sizeof(tile_ids));}
void rencas_tile_cache_resize(unsigned slots){
 if(slots>TILE_CACHE_SLOTS)slots=TILE_CACHE_SLOTS;if(slots==tile_slots)return;
 if(tile_cache)sys_free(tile_cache);tile_cache=0;tile_slots=0;rencas_tile_cache_clear();
 if(!slots)return;tile_cache=sys_malloc((int)(slots*TILE_CACHE_BYTES));if(tile_cache)tile_slots=slots;
}
void rencas_tile_cache_enabled(int enabled){rencas_tile_cache_resize(enabled?7:0);}
void rencas_asset_cache_clear(void){decoded_id=0;decoded_size=0;decoded_failed=0;}
void rencas_asset_cache_release(void){rencas_asset_cache_clear();if(decoded_cache){sys_free(decoded_cache);decoded_cache=0;decoded_capacity=0;}}
void rencas_asset_cache_enabled(int enabled){decoded_enabled=enabled;rencas_asset_cache_release();cached_count=0;}
const unsigned char *rencas_asset_cache_view(uint32_t id,unsigned *channels,unsigned *width,unsigned *height,unsigned *capacity){
 if(!decoded_enabled||!decoded_id||decoded_id!=id)return 0;
 *channels=decoded_channels;*width=decoded_width;*height=decoded_height;*capacity=decoded_capacity;return decoded_cache;
}
typedef struct {unsigned pixel_bytes,part,sx,sy,width,height,capture_snow;unsigned char pixel[3];uint32_t written;uint16_t *fb;int x,y,zoom;unsigned mode,opacity;Fit *fit;TransformMap *transform;} HqDraw;
/* Cached unscaled images are common in dialogue and layered effects. Draw
   their visible rows directly instead of interpreting each byte again. */
static int draw_cached_plain(const HqDraw *d){
 int sy,start=d->x<0?-d->x:0,end=(int)d->width;
 if(d->x+end>SCREEN_W)end=SCREEN_W-d->x;
 if(start>=end)return 0;
 for(sy=0;sy<(int)d->height;sy++){int dy=d->y+sy,sx;const unsigned char *p;uint16_t *out;
  if(dy<0||dy>=SCREEN_H)continue;
  p=decoded_cache+((unsigned)sy*d->width+(unsigned)start)*d->pixel_bytes;out=d->fb+dy*SCREEN_W+d->x+start;
  for(sx=start;sx<end;sx++,p+=d->pixel_bytes,out++){
   unsigned color=((unsigned)p[0]<<8)|p[1],alpha=d->pixel_bytes==3?p[2]:255;
   if(!alpha)continue;
   if(!d->mode&&d->opacity==255&&alpha==255)*out=(uint16_t)color;
   else{unsigned char rgba[4]={(unsigned char)((color>>8)&0xf8),(unsigned char)((color>>3)&0xfc),(unsigned char)((color<<3)&0xf8),(unsigned char)alpha};*out=blend(*out,rgba,d->mode,d->opacity);}
  }
 }
 return 0;
}
static int draw_hq_bytes(HqDraw *d,const unsigned char *bytes,size_t length){
 size_t j;
 for(j=0;j<length;j++){
  d->pixel[d->part++]=bytes[j];
  if(d->part==d->pixel_bytes){unsigned color=((unsigned)d->pixel[0]<<8)|d->pixel[1],alpha=d->pixel_bytes==3?d->pixel[2]:255;
   int dx=d->x+(int)d->sx*d->zoom,dy=d->y+(int)d->sy*d->zoom,visible=d->fit?fit_pixel(d->fit,d->sx,&dx,&dy):1;
   if(d->written>=(uint32_t)d->width*d->height)return -1;
   if(d->capture_snow)snow_compact_pixel(d->written,color,alpha);
   if(d->transform)transformed_pixel(d->transform,d->sx,d->sy,(uint16_t)color,alpha,d->fb,d->mode,d->opacity);
   else if(visible&&alpha){int ax,ay,scale=d->fit?1:d->zoom;
    for(ay=0;ay<scale;ay++)for(ax=0;ax<scale;ax++)if(dx+ax>=0&&dx+ax<SCREEN_W&&dy+ay>=0&&dy+ay<SCREEN_H){uint16_t *dst=d->fb+(dy+ay)*SCREEN_W+dx+ax;
     if(!d->mode&&d->opacity==255&&alpha==255)*dst=(uint16_t)color;
     else{unsigned char rgba[4]={(unsigned char)((color>>8)&0xf8),(unsigned char)((color>>3)&0xfc),(unsigned char)((color<<3)&0xf8),(unsigned char)alpha};*dst=blend(*dst,rgba,d->mode,d->opacity);}
    }
   }
   d->written++;d->sx++;if(d->sx==d->width){d->sx=0;d->sy++;}d->part=0;
  }
 }
 return 0;
}
/* Large zoom images are stored in independently compressed tiles.  Only
   tiles intersecting the display are inflated during a transformed draw. */
static int draw_hq_tiled(int handle,uint32_t asset_id,uint32_t offset,uint32_t length,unsigned width,unsigned height,uint16_t *fb,int x,int y,unsigned mode,unsigned opacity,Fit *fit,int zoom,TransformMap *transform){
 unsigned char head[4],directory[2048];unsigned channels,tile,cols,rows,tx,ty;uint16_t *inverse=0,*xinv=0,*yinv=0;int rc=-1;
 if(length<4||!read_at(handle,head,4,offset)||head[0]<2||head[0]>3)return -1;
 channels=(head[0]&1)?3:2;tile=head[1];cols=head[2];rows=head[3];
 if(tile!=64||cols!=(width+63u)/64u||rows!=(height+63u)/64u||cols*rows>256u||4u+cols*rows*8u>length)return -1;
 if(!read_at(handle,directory,(int)(cols*rows*8u),offset+4u))return -1;
 if(!inflate_window){inflate_window=sys_malloc(TINFL_LZ_DICT_SIZE);if(!inflate_window)return -1;}
 if(fit){unsigned i,bytes=(width+height)*sizeof(uint16_t);
  if(decoded_capacity+bytes>DECODE_CACHE_LIMIT)rencas_asset_cache_release();
  inverse=sys_malloc((int)bytes);if(!inverse)return -1;xinv=inverse;yinv=inverse+width;memset(inverse,0xff,bytes);
  for(i=0;i<fit->dw;i++){unsigned sx=fit_divide(i*width+fit->dw-1,fit->dw);if(sx<width)xinv[sx]=(uint16_t)i;}
  for(i=0;i<fit->dh;i++){unsigned sy=fit_divide(i*height+fit->dh-1,fit->dh);if(sy<height)yinv[sy]=(uint16_t)i;}
 }
 for(ty=0;ty<rows;ty++)for(tx=0;tx<cols;tx++){
  unsigned x0=tx*tile,y0=ty*tile,tw=width-x0<tile?width-x0:tile,th=height-y0<tile?height-y0:tile;
  uint32_t off,len,position,remain;size_t input_pos=0,input_len=0,out_pos=0;tinfl_status status;unsigned i,next_x=x0,next_y=y0,cache_first=0,cache_end=0;int slot=-1;const unsigned char *tile_data;
  if(transform){unsigned ix0=(transform->flags&1)?width-(x0+tw):x0,ix1=(transform->flags&1)?width-x0:x0+tw;
   int left=transform->x+(int)((ix0*transform->zoom+255)>>8),right=transform->x+(int)((ix1*transform->zoom+255)>>8);
   int top=transform->y+(int)((y0*transform->zoom+255)>>8),bottom=transform->y+(int)(((y0+th)*transform->zoom+255)>>8);
   if(right<=0||left>=SCREEN_W||bottom<=0||top>=SCREEN_H)continue;
  }else if(!fit&&(x+(int)(x0*zoom)>=SCREEN_W||y+(int)(y0*zoom)>=SCREEN_H||x+(int)((x0+tw)*zoom)<=0||y+(int)((y0+th)*zoom)<=0))continue;
  {const unsigned char *entry=directory+(ty*cols+tx)*8u;off=be32(entry);len=be32(entry+4);}
  if(off<4u+cols*rows*8u||off>length||len>length-off)goto done;
  if(!len&&channels==3)continue;if(len<2)goto done;
  if(tile_cache&&(mode||asset_id==0x447a9d60u)){cache_first=mode?tile_slots/2:0;cache_end=mode?tile_slots:tile_slots/2;
   for(i=cache_first;i<cache_end;i++)if(tile_ids[i]==asset_id&&tile_indices[i]==ty*cols+tx&&tile_lengths[i]==tw*th*channels){slot=(int)i;break;}}
  if(slot>=0){tile_data=tile_cache+(unsigned)slot*TILE_CACHE_BYTES;goto render_tile;}
  position=offset+off;remain=len;tinfl_init(&inflator);
  for(;;){size_t in_size,out_size;unsigned options=TINFL_FLAG_PARSE_ZLIB_HEADER;
   if(input_pos==input_len&&remain){unsigned take=remain>sizeof(buffer)?sizeof(buffer):remain;if(!read_at(handle,buffer,(int)take,position))goto done;position+=take;remain-=take;input_pos=0;input_len=take;}
   if(remain)options|=TINFL_FLAG_HAS_MORE_INPUT;
   in_size=input_len-input_pos;out_size=TINFL_LZ_DICT_SIZE-out_pos;
   status=tinfl_decompress(&inflator,buffer+input_pos,&in_size,inflate_window,inflate_window+out_pos,&out_size,options);
   input_pos+=in_size;out_pos+=out_size;
   if(status==TINFL_STATUS_DONE){if(remain||input_pos!=input_len||out_pos!=(size_t)tw*th*channels)goto done;break;}
   if(status<0||out_pos>=TINFL_LZ_DICT_SIZE||(!in_size&&!out_size&&!(status==TINFL_STATUS_NEEDS_MORE_INPUT&&remain)))goto done;
  }
  tile_data=inflate_window;
  if(cache_end){for(i=cache_first;i<cache_end;i++)if(!tile_ids[i]){memcpy(tile_cache+i*TILE_CACHE_BYTES,inflate_window,out_pos);tile_ids[i]=asset_id;tile_indices[i]=ty*cols+tx;tile_lengths[i]=(unsigned)out_pos;break;}}
  render_tile:
  for(i=0;i<tw*th;i++){
   unsigned sx=next_x,sy=next_y;const unsigned char *p=tile_data+i*channels;
   unsigned color=((unsigned)p[0]<<8)|p[1],alpha=channels==3?p[2]:255;int dx,dy,ax,ay,scale;
   next_x++;if(next_x==x0+tw){next_x=x0;next_y++;}
   if(!alpha)continue;
   if(transform){
    unsigned ix=(transform->flags&1)?width-1-sx:sx;
    int left=transform->x+(int)((ix*transform->zoom+255)>>8),right=transform->x+(int)(((ix+1)*transform->zoom+255)>>8);
    int top=transform->y+(int)((sy*transform->zoom+255)>>8),bottom=transform->y+(int)(((sy+1)*transform->zoom+255)>>8);
    if(left>=right||top>=bottom||right<=0||left>=SCREEN_W||bottom<=0||top>=SCREEN_H)continue;
    transformed_pixel(transform,sx,sy,(uint16_t)color,alpha,fb,mode,opacity);continue;
   }
   if(fit){if(xinv[sx]==0xffff||yinv[sy]==0xffff)continue;dx=fit->ox+xinv[sx];dy=fit->oy+yinv[sy];scale=1;}
   else{dx=x+(int)sx*zoom;dy=y+(int)sy*zoom;scale=zoom;}
   for(ay=0;ay<scale;ay++)for(ax=0;ax<scale;ax++)if(dx+ax>=0&&dx+ax<SCREEN_W&&dy+ay>=0&&dy+ay<SCREEN_H){uint16_t *dst=fb+(dy+ay)*SCREEN_W+dx+ax;
    if(!mode&&opacity==255&&alpha==255)*dst=(uint16_t)color;
    else{unsigned char rgba[4]={(unsigned char)((color>>8)&0xf8),(unsigned char)((color>>3)&0xfc),(unsigned char)((color<<3)&0xf8),(unsigned char)alpha};*dst=blend(*dst,rgba,mode,opacity);}
   }
  }
 }
 rc=0;
 done:if(inverse)sys_free(inverse);return rc;
}
static int draw_hq(int handle,uint32_t asset_id,uint32_t offset,uint32_t length,unsigned width,unsigned height,uint16_t *fb,int x,int y,unsigned mode,unsigned opacity,Fit *fit,int zoom,TransformMap *transform){
 unsigned char flags;uint32_t raw_size,copied=0;int cache_candidate=0;
 size_t input_pos=0,input_len=0,out_pos=0;int remain,position;tinfl_status status;HqDraw d;
 if(length<2||!read_at(handle,&flags,1,offset)||flags>3)return -1;
 if(flags>=2)return draw_hq_tiled(handle,asset_id,offset,length,width,height,fb,x,y,mode,opacity,fit,zoom,transform);
 memset(&d,0,sizeof(d));d.pixel_bytes=flags?3:2;d.width=width;d.height=height;d.fb=fb;d.x=x;d.y=y;d.mode=mode;d.opacity=opacity;d.fit=fit;d.zoom=zoom;d.transform=transform;
 d.capture_snow=snow_compact_state==1&&snow_compact_id==asset_id&&width==SCREEN_W&&height==SCREEN_H&&!fit&&!transform&&zoom==1&&!mode&&opacity==255;
 raw_size=(uint32_t)width*height*d.pixel_bytes;
 if(decoded_enabled&&decoded_id==asset_id&&decoded_size==raw_size){
  if(!d.capture_snow&&!fit&&!transform&&zoom==1)return draw_cached_plain(&d);
  if(draw_hq_bytes(&d,decoded_cache,raw_size)<0)return -1;
  if(d.capture_snow&&snow_compact_state==1)snow_compact_state=2;
  return d.written==(uint32_t)width*height&&!d.part?0:-1;
 }
 if(!inflate_window){inflate_window=sys_malloc(TINFL_LZ_DICT_SIZE);if(!inflate_window)return -1;}
 if(decoded_enabled&&!d.capture_snow&&!decoded_id&&!decoded_failed&&raw_size>=65536u&&raw_size<=DECODE_CACHE_LIMIT){
  if(decoded_capacity<raw_size){if(decoded_cache)sys_free(decoded_cache);decoded_cache=sys_malloc((int)raw_size);decoded_capacity=decoded_cache?raw_size:0;}
  if(!decoded_cache)decoded_failed=1;
  cache_candidate=decoded_cache!=0;
 }
 position=offset+1;remain=(int)length-1;tinfl_init(&inflator);
 for(;;){
  size_t in_size,out_size;unsigned options=TINFL_FLAG_PARSE_ZLIB_HEADER;
  if(input_pos==input_len&&remain){int n=remain>(int)sizeof(buffer)?(int)sizeof(buffer):remain;
   if(!read_at(handle,buffer,n,position))return -1;
   position+=n;remain-=n;input_pos=0;input_len=n;
  }
  if(remain)options|=TINFL_FLAG_HAS_MORE_INPUT;
  in_size=input_len-input_pos;out_size=TINFL_LZ_DICT_SIZE-out_pos;
  status=tinfl_decompress(&inflator,buffer+input_pos,&in_size,inflate_window,inflate_window+out_pos,&out_size,options);
  input_pos+=in_size;
  if(cache_candidate){if(out_size>raw_size-copied)return -1;memcpy(decoded_cache+copied,inflate_window+out_pos,out_size);copied+=(uint32_t)out_size;}
  if(draw_hq_bytes(&d,inflate_window+out_pos,out_size)<0)return -1;
  out_pos=(out_pos+out_size)&(TINFL_LZ_DICT_SIZE-1);
  if(status==TINFL_STATUS_DONE){int ok=d.written==(uint32_t)width*height&&!d.part&&!remain&&input_pos==input_len;
   if(d.capture_snow){if(ok&&snow_compact_state==1)snow_compact_state=2;else if(!ok)snow_compact_state=-1;}
   if(ok&&cache_candidate&&copied==raw_size){decoded_id=asset_id;decoded_size=raw_size;decoded_channels=d.pixel_bytes;decoded_width=width;decoded_height=height;}
   return ok?0:-1;
  }
  if(status<0||(!in_size&&!out_size&&!(status==TINFL_STATUS_NEEDS_MORE_INPUT&&remain)))return -1;
 }
}
static int draw_asset(uint32_t asset_id,uint16_t *framebuffer,int x,int y,unsigned mode,unsigned opacity,int fitted,int boxw,int boxh,int zoom,const RencasTransform *transform){
 unsigned char head[16];uint32_t count,i,offset=0,length=0,version;unsigned width=0,height=0;
 int handle,filesize,rc=-1, remaining,position,sx=0,sy=0;uint32_t written=0;
 Fit scale,*fit=0;TransformMap mapping,*mapped=0;
 handle=Bfile_OpenFile_OS(image_path,READ,0);if(handle<0)return -1;
 filesize=Bfile_GetFileSize_OS(handle);
 if(filesize<16 || !read_at(handle,head,16,0) || be32(head+12)!=16)goto done;
 version=be32(head+4);if(!((be32(head)==0x524e4732&&version==2)||(be32(head)==0x524e4733&&version==3)))goto done;
 count=be32(head+8);if(count>(uint32_t)(filesize-16)/16)goto done;
 if(count>512)goto done;
 if(cached_count!=count){
  if(!read_at(handle,asset_index,(int)count*16,16))goto done;
  cached_count=count;
 }
 for(i=0;i<count;i++){
  const unsigned char *p=asset_index+i*16;
  if(be32(p)==asset_id){offset=be32(p+4);length=be32(p+8);width=be16(p+12);height=be16(p+14);break;}
 }
 if(i==count || !width || !height || offset<16+count*16 || length<(version==2?1024u:2u) || offset>(uint32_t)filesize || length>(uint32_t)filesize-offset)goto done;
 /* Negative alignment sentinels place an unscaled, already downsampled
    image relative to its original 1280x720 scene coordinates. */
 if(x==-1000)x=(SCREEN_W-(int)width)/2;
 else if(x==-1001)x=SCREEN_W/4-(int)width/2;
 else if(x==-1002)x=(SCREEN_W*3)/4-(int)width/2;
 if(y==-1000)y=SCREEN_H-(int)height;
 if(fitted){unsigned dw=width,dh=height;
  if(dw>(unsigned)boxw){dh=fit_divide((uint32_t)dh*boxw,dw);dw=boxw;}
  if(dh>(unsigned)boxh){dw=fit_divide((uint32_t)dw*boxh,dh);dh=boxh;}
  if(!dw)dw=1;
  if(!dh)dh=1;
  scale.sw=width;scale.sh=height;scale.dw=dw;scale.dh=dh;scale.ye=height-dh;scale.dy=0;scale.ox=x+(boxw-(int)dw)/2;scale.oy=y+(boxh-(int)dh)/2;fit=&scale;
 }
 if(transform){unsigned dw,dh;if(!transform->zoom||transform->zoom>1024)goto done;
  dw=(width*transform->zoom+255)>>8;dh=(height*transform->zoom+255)>>8;
  mapping.x=(int)((SCREEN_W*transform->pos_x)>>8)-(int)((dw*transform->anchor_x)>>8)+transform->dx;
  mapping.y=(int)((SCREEN_H*transform->pos_y)>>8)-(int)((dh*transform->anchor_y)>>8)+transform->dy;
  mapping.zoom=transform->zoom;mapping.width=width;mapping.flags=transform->flags;mapped=&mapping;
 }
 if(version==3){rc=draw_hq(handle,asset_id,offset,length,width,height,framebuffer,x,y,mode,opacity,fit,zoom,mapped);goto done;}
 if(!read_at(handle,palette,1024,offset))goto done;
 position=offset+1024;remaining=length-1024;
 if(remaining&1)goto done;
 while(remaining>0){
  int j,chunk=remaining>(int)sizeof(buffer)?(int)sizeof(buffer):remaining;
  if(!read_at(handle,buffer,chunk,position))goto done;
  for(j=0;j<chunk;j+=2){
   unsigned n=buffer[j],color=buffer[j+1];
   if(!n || n>(uint32_t)width*height-written)goto done;
   while(n--){
    int dx=x+sx*zoom,dy=y+sy*zoom,visible=fit?fit_pixel(fit,sx,&dx,&dy):1;
    if(mapped){const unsigned char *c=palette+color*4;unsigned rgb=((c[0]>>3)<<11)|((c[1]>>2)<<5)|(c[2]>>3);transformed_pixel(mapped,sx,sy,(uint16_t)rgb,c[3],framebuffer,mode,opacity);}
    else if(visible){int ax,ay,scale=fit?1:zoom;for(ay=0;ay<scale;ay++)for(ax=0;ax<scale;ax++)if(dx+ax>=0&&dx+ax<SCREEN_W&&dy+ay>=0&&dy+ay<SCREEN_H){uint16_t *dst=framebuffer+(dy+ay)*SCREEN_W+dx+ax;*dst=blend(*dst,palette+color*4,mode,opacity);}}
    written++;sx++;if(sx==(int)width){sx=0;sy++;}
   }
  }
  remaining-=chunk;position+=chunk;
 }
 if(written==(uint32_t)width*height)rc=0;
done:
 Bfile_CloseFile_OS(handle);return rc;
}

int rencas_draw_asset_blended(uint32_t id,uint16_t *fb,int x,int y,unsigned mode,unsigned opacity){return draw_asset(id,fb,x,y,mode,opacity,0,0,0,1,0);}
int rencas_draw_asset(uint32_t id,uint16_t *fb,int x,int y){return draw_asset(id,fb,x,y,0,255,0,0,0,1,0);}
int rencas_draw_asset_fitted(uint32_t id,uint16_t *fb){return draw_asset(id,fb,0,0,0,255,1,SCREEN_W,SCREEN_H,1,0);}

int rencas_draw_asset_rect(uint32_t id,uint16_t *fb,int x,int y,int w,int h){if(w<1||h<1)return -1;return draw_asset(id,fb,x,y,0,255,1,w,h,1,0);}
int rencas_draw_asset_zoom(uint32_t id,uint16_t *fb,int x,int y){return draw_asset(id,fb,x,y,0,255,0,0,0,2,0);}

int rencas_draw_asset_transformed(uint32_t id,uint16_t *fb,int x,int y,unsigned mode,unsigned opacity,const RencasTransform *t){if(!t)return -1;return draw_asset(id,fb,x,y,mode,opacity,0,0,0,1,t);}
