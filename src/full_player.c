/* Development player: full story snapshot coverage, with simplified effects. */
#include <stdint.h>
#include <string.h>
#include <fxcg/keyboard.h>
#include <fxcg/file.h>
#include <fxcg/heap.h>
#include "frame_pack.h"
#include "asset_pack.h"
#include "timeline_pack.h"
#include "story_font.h"
#include "story_font_small.h"
#include "story_config.h"
#include "menu_native.h"
#include "game_menu.h"
#include "animations.h"
#include "snow_sprites.h"
#include "zoom_assets.h"
#include "gallery.h"
#include "debug_points.h"
#include "asset_browser.h"
#include "landmarks.h"
#include "cards.h"
#include "audio.h"
extern void Bdisp_EnableColor(int);
extern void EnableStatusArea(int);
extern void *GetVRAMAddress(void);
extern void Bdisp_PutDisp_DD(void);
extern void Bdisp_PutDisp_DD_stripe(int,int);
extern void *GetSecondaryVRAMAddress(void);
extern int RTC_GetTicks(void);
extern int RTC_Elapsed_ms(int,int);
extern void CMT_Delay_100micros(int);
#define W 384
#define H 216
#define COUNT RENCAS_FRAME_COUNT
static uint16_t *vram, glyphs[4096], rows[80][90];
static unsigned char glyph_style[4096];
static uint16_t glyph_palette[4];
static unsigned glyph_colours;
#define STYLE_BOLD 1
#define STYLE_ITALIC 2
#define STYLE_BIG 4
#define TEXT_CPS 0xe000
#define TEXT_CLICK 0xef00
#define TEXT_PAUSE 0xf000
static unsigned nglyphs,rowcount, speaker_now, text_columns;
static char text[2048];
static unsigned char scene[2048], timeline[2048];
static uint16_t *primary, *secondary;
/* Legacy packs keep the public player’s original, game-independent UI. */
static RencasInterface *ui;
static const unsigned char (*normal_font)[14]=story_font;
static const unsigned char (*compact_font)[7]=story_font_small;
static const unsigned char (*scene_snow)[16]=snow_alpha;
static const unsigned char (*title_snow)[16]=snow_title_alpha;
static int cached_menu=-1;
static int start_fresh;
static int debug_play_timeline;
static unsigned auto_mode,skip_mode;
static unsigned char anim_active[32];
static uint32_t anim_start[32];
static unsigned active_animation_mask,active_transform_mask;
typedef struct {uint32_t id,start;unsigned char spec[16],used,seen;} TransformClock;
static TransformClock transform_clocks[32];
static unsigned transition_div(unsigned value,unsigned divisor);
static const unsigned char *timed_scene;
static int timed_scene_length;
static unsigned timed_card;
#define SNOW_LIMIT 100
typedef struct { short x,y; uint16_t under[16]; } SnowDot;
static SnowDot flakes[SNOW_LIMIT];
static unsigned snow_count,snow_phase,snow_mode,snow_last_key;
static uint32_t snow_last_tick,snow_tick_fraction;
static int repeat_tick,repeat_active;
static int snow_visible;
static unsigned snow_preview_index,active_snow_mask,active_snow_add_mask;
static unsigned snow_composing,snow_index_base;
static int snow_fast,snow_fast_rendering,snow_name_right;
static uint32_t snow_foreground_id;
static uint32_t snow_fast_failed_state=0xffffffffu;
static uint32_t snow_compact_failed_state=0xffffffffu;
static const unsigned char *snow_foreground;
static unsigned snow_foreground_channels;
static int snow_foreground_compact;
static uint32_t *snow_hash_keys;
static uint16_t *snow_hash_values;
typedef struct {const char *name;unsigned count;int xlo,xhi,ylo,yhi;uint16_t color;} SnowPreview;
static const SnowPreview snow_previews[]={
 {"SNOW 1",70,6,9,6,9,0xffff},{"SNOW 2",30,3,6,12,18,0xffff},
 {"SNOW UP 1",70,6,9,-9,-6,0xffff},{"SNOW UP 2",30,3,6,-18,-12,0xffff},
 {"SNOW UP 3",70,3,6,-9,-6,0xdb6d},{"RED SNOW 1",100,0,0,-450,-300,0xe0e3},
 {"RED SNOW 2",100,0,0,-600,-300,0xe0e3}
};
static RencasFrame current;
static uint32_t cursor;
static uint32_t cached_cursor=0xffffffffu,cached_state;
static unsigned cached_speaker;
static uint32_t cached_scene_index=0xffffffffu;
static unsigned char cached_scene_data[2048];
static int cached_scene_length;
static int cached_page=-1;
static unsigned cached_play_mode;
static int page;
static uint32_t gallery_bits[2];
static unsigned snow_enabled=1,transitions_enabled=1,text_speed=6,small_text,transition_rate,nvl_scroll,limit_waits,auto_delay=2,skip_read_only;
static unsigned page_glyph_count;
static unsigned typing_prefix,typing_scan,typing_limit,typing_rate,typing_acc,typing_wait,typing_elapsed,typing_blocked,typing_running,typing_nowait;
static uint32_t reveal_cursor=0xffffffffu;
static int reveal_page=-1;
static const char *speakers[]={"","","TEACHER","ASYA","CLASSMATE A","CLASSMATE B","CLASSMATE C","CLASSMATE D","VADIM","","???","MARINA","IRA","","DAD","MOM","BOY","GIRL","ME","LIBRARIAN","KID","WOMAN","CLASSMATE","LEV","TOSYA","STUDENT A","STUDENT B"};
static uint32_t u32(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static unsigned u16(const unsigned char *p){return ((unsigned)p[0]<<8)|p[1];}
static void rect(int x,int y,int w,int h,uint16_t color){int a,b;for(b=y;b<y+h&&b<H;b++)for(a=x;a<x+w&&a<W;a++)if(a>=0&&b>=0)vram[b*W+a]=color;}
static void frame(int x,int y,int w,int h,uint16_t color){
 rect(x,y,w,1,color);rect(x,y+h-1,w,1,color);rect(x,y,1,h,color);rect(x+w-1,y,1,h,color);
}
static void shade(int y,int h){
 int x,yy;for(yy=y;yy<y+h&&yy<H;yy++)for(x=0;x<W;x++){
  uint16_t c=vram[yy*W+x];unsigned r=((c>>11)&31)*7>>4,g=((c>>5)&63)*7>>4,b=(c&31)*7>>4;
  vram[yy*W+x]=(r<<11)|(g<<5)|b;
 }
}
static void glyph(int x,int y,uint16_t code,uint16_t color){
 unsigned low=0,high=sizeof(story_font_codes)/sizeof(story_font_codes[0]),i,j;
 while(low<high){unsigned mid=(low+high)/2;if(story_font_codes[mid]<code)low=mid+1;else high=mid;}
 if(low>=sizeof(story_font_codes)/sizeof(story_font_codes[0])||story_font_codes[low]!=code)return;
 for(i=0;i<14;i++)for(j=0;j<8;j++)if((normal_font[low][i]&(128>>j)) && x+(int)j<W&&y+(int)i<H && x+(int)j>=0&&y+(int)i>=0)vram[(y+i)*W+x+j]=color;
}
static void label(int x,int y,const char *s,uint16_t color){while(*s&&x<W-8){glyph(x,y,(unsigned char)*s++,color);x+=8;}}
static void small_glyph(int x,int y,uint16_t code,uint16_t color){
 unsigned low=0,high=sizeof(story_font_small_codes)/sizeof(story_font_small_codes[0]),i,j;
 while(low<high){unsigned mid=(low+high)/2;if(story_font_small_codes[mid]<code)low=mid+1;else high=mid;}
 if(low>=sizeof(story_font_small_codes)/sizeof(story_font_small_codes[0])||story_font_small_codes[low]!=code)return;
 for(i=0;i<7;i++)for(j=0;j<3;j++)if((compact_font[low][i]&(4>>j))&&x+(int)j>=0&&x+(int)j<W&&y+(int)i>=0&&y+(int)i<H)vram[(y+i)*W+x+j]=color;
}
static void styled_glyph(int x,int y,uint16_t code,unsigned style,int compact,unsigned scale){
 unsigned low=0,high=compact?sizeof(story_font_small_codes)/sizeof(story_font_small_codes[0]):sizeof(story_font_codes)/sizeof(story_font_codes[0]);
 unsigned count=high,i,j,height=compact?7:14,width=compact?3:8;uint16_t color=(style>>4)?glyph_palette[(style>>4)&3]:0xffff;
 while(low<high){unsigned mid=(low+high)/2;uint16_t c=compact?story_font_small_codes[mid]:story_font_codes[mid];if(c<code)low=mid+1;else high=mid;}
 if(low>=count||(compact?story_font_small_codes[low]:story_font_codes[low])!=code)return;
 for(i=0;i<height;i++)for(j=0;j<width;j++){
  unsigned bits=compact?compact_font[low][i]:normal_font[low][i],mask=compact?(4u>>j):(128u>>j);
  if(bits&mask){unsigned a,b;int dx=x+(int)(j*scale)+((style&STYLE_ITALIC)&&(compact?i<3:i<7)?(int)scale:0),dy=y+(int)(i*scale);
   for(b=0;b<scale;b++)for(a=0;a<scale;a++){int px=dx+(int)a,py=dy+(int)b;
    if(px>=0&&px<W&&py>=0&&py<H){vram[py*W+px]=color;if((style&STYLE_BOLD)&&px+1<W)vram[py*W+px+1]=color;}}
  }
 }
}
static uint16_t utf8(const unsigned char **s){
 unsigned c=*(*s)++;
 if(c<128)return c;
 if((c&0xe0)==0xc0 && (**s&0xc0)==0x80){unsigned b=*(*s)++;return ((c&31)<<6)|(b&63);}
 if((c&0xf0)==0xe0 && (**s&0xc0)==0x80 && ((*s)[1]&0xc0)==0x80){unsigned b=*(*s)++,d=*(*s)++;return ((c&15)<<12)|((b&63)<<6)|(d&63);}
 return '?';
}
static void overlay_text(const unsigned char *data,unsigned len,int date){
 const unsigned char *p=data,*end=data+len;int x=date?45:16,y=date?18:36,start=x;
 while(p<end && *p){
  uint16_t c;if(*p=='{'){const unsigned char *q=p+1;while(q<end&&*q!='}')q++;if(q<end){p=q+1;continue;}}
  if(*p=='['&&p+1<end&&p[1]=='['){c='[';p+=2;}else c=utf8(&p);
  if(c=='\n'){x=start;y+=14;continue;}
  if(x>=W-8){x=start;y+=14;}if(y>=145)break;
  if(date){glyph(x-1,y,c,0);glyph(x+1,y,c,0);glyph(x,y-1,c,0);glyph(x,y+1,c,0);}
  glyph(x,y,c,0xffff);x+=8;
 }
}
static void text_control(uint16_t code){if(nglyphs<4095){glyphs[nglyphs]=code;glyph_style[nglyphs++]=0;}}
static unsigned tag_unsigned(const unsigned char *p,unsigned len){unsigned n=0,i;for(i=0;i<len&&p[i]>='0'&&p[i]<='9';i++){if(n<10000)n=n*10+p[i]-'0';}return n;}
static unsigned tag_milliseconds(const unsigned char *p,unsigned len){
 unsigned whole=0,fraction=0,scale=1000,i=0;
 while(i<len&&p[i]>='0'&&p[i]<='9'){if(whole<4)whole=whole*10+p[i]-'0';i++;}
 if(i<len&&p[i]=='.'){i++;while(i<len&&p[i]>='0'&&p[i]<='9'&&scale>1){scale/=10;fraction+=(p[i]-'0')*scale;i++;}}
 if(whole>3)whole=3;return whole*1000+fraction;
}
static unsigned text_rate(unsigned rate){
 static const unsigned percent[]={0,80,40,25,50,75,100,150,200};
 return rate*percent[text_speed]/100;
}
static void append_utf8(const char *input){
 const unsigned char *s=(const unsigned char*)input;unsigned char style=0;
 while(*s && nglyphs<4095){
  uint16_t c;
  if(*s=='{' && s[1]=='{'){c='{';s+=2;}
  else if(*s=='{'){const unsigned char *end=s+1;while(*end&&*end!='}')end++;
   if(*end){const unsigned char *tag=s+1;unsigned len=(unsigned)(end-tag);
    if(len==1&&tag[0]=='b')style|=STYLE_BOLD;
    else if(len==2&&!memcmp(tag,"/b",2))style&=(unsigned char)~STYLE_BOLD;
    else if(len==1&&tag[0]=='i')style|=STYLE_ITALIC;
    else if(len==2&&!memcmp(tag,"/i",2))style&=(unsigned char)~STYLE_ITALIC;
    else if(len>=6&&!memcmp(tag,"size=",5)){unsigned pos=5;if(tag[pos]=='+')pos++;style&=(unsigned char)~STYLE_BIG;if(pos<len&&tag[pos]!='-'&&tag_unsigned(tag+pos,len-pos)>=8)style|=STYLE_BIG;}
    else if(len==5&&!memcmp(tag,"/size",5))style&=(unsigned char)~STYLE_BIG;
    else if(len>=4&&!memcmp(tag,"cps=",4)){unsigned cps=tag_unsigned(tag+4,len-4);text_control((uint16_t)(TEXT_CPS+(cps>1023?1023:cps)));}
    else if(len==4&&!memcmp(tag,"/cps",4))text_control(TEXT_CPS+50);
    else if(len==1&&tag[0]=='w')text_control(TEXT_CLICK);
    else if(len>=2&&!memcmp(tag,"w=",2)){unsigned ms=tag_milliseconds(tag+2,len-2);text_control((uint16_t)(ms?TEXT_PAUSE+ms:TEXT_CLICK));}
    else if(len==1&&tag[0]=='p')text_control(TEXT_CLICK);
    else if(len==2&&!memcmp(tag,"nw",2))typing_nowait=1;
    else if(len==6&&!memcmp(tag,"/color",6))style&=0xcf;
    else if((len==10||len==13)&&!memcmp(tag,"color=#",7)){
     unsigned v=0,k,valid=1,n=len-7;
     for(k=0;k<n;k++){unsigned c2=tag[7+k],digit;if(c2>='0'&&c2<='9')digit=c2-'0';else if(c2>='a'&&c2<='f')digit=c2-'a'+10;else if(c2>='A'&&c2<='F')digit=c2-'A'+10;else{valid=0;break;}v=(v<<4)|digit;}
     if(valid){unsigned r,g,b,index;if(n==3){r=((v>>8)&15)*17;g=((v>>4)&15)*17;b=(v&15)*17;}else{r=(v>>16)&255;g=(v>>8)&255;b=v&255;}
      {uint16_t color=(uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));for(index=1;index<glyph_colours;index++)if(glyph_palette[index]==color)break;
       if(index==glyph_colours&&glyph_colours<4)glyph_palette[glyph_colours++]=color;
       if(index<4)style=(unsigned char)((style&0xcf)|(index<<4));}
     }
    }
    s=end+1;continue;
   }c=utf8(&s);
  }
  else if(*s=='['&&s[1]=='['){c='[';s+=2;}
  else if(*s=='%'&&s[1]=='%'){c='%';s+=2;}
  else c=utf8(&s);
  glyphs[nglyphs]=c;glyph_style[nglyphs++]=style;
 }
}
static int next_text_row(void){
 if(rowcount<80){rowcount++;return 1;}
 if(nvl_scroll&&current.nvl_start!=0xffffffff&&!current.centered&&!current.standalone){
  memmove(rows,rows+1,sizeof(rows)-sizeof(rows[0]));memset(rows[79],0,sizeof(rows[79]));return 1;
 }
 return 0;
}
static void make_rows_limit(unsigned limit){
 unsigned i=0,col=0;rowcount=1;memset(rows,0,sizeof(rows));
 while(i<nglyphs&&i<limit){
  uint16_t c=glyphs[i];if(c>=TEXT_CPS){i++;continue;}
  if(c=='\n'){if(!next_text_row())break;col=0;i++;continue;}
  if(c==' '&&!col){i++;continue;}
  if(c!=' '){unsigned n=0,k=i;while(k<nglyphs&&glyphs[k]!=' '&&glyphs[k]!='\n'){if(glyphs[k]<TEXT_CPS)n++;k++;}
   if(col&&col+n>text_columns){if(!next_text_row())break;col=0;}}
  if(col>=text_columns){if(!next_text_row())break;col=0;}
  rows[rowcount-1][col++]=(uint16_t)(i+1);i++;
 }
}
static void make_rows(void){make_rows_limit(nglyphs);}
static int prepare(uint32_t index){
 RencasFrame f;uint32_t first=index,i;unsigned speaker;
 if(rencas_read_frame(index,&current,text,sizeof(text))<0)return 0;
 if(!current.centered && current.nvl_start!=0xffffffff && current.nvl_start<=index)first=current.nvl_start;
 else while(first>0){if(rencas_read_frame(first,&f,text,sizeof(text))<0)return 0;if(f.speaker!=1)break;first--;}
 nglyphs=0;glyph_colours=1;typing_prefix=0;typing_nowait=0;
 if(first==index)speaker=current.speaker;
 else{if(rencas_read_frame(first,&f,text,sizeof(text))<0)return 0;speaker=f.speaker;}
 speaker_now=speaker;
 for(i=first;i<=index;i++){if(rencas_read_frame(i,&f,text,sizeof(text))<0)return 0;if(i>first && !current.centered && current.nvl_start!=0xffffffff && f.speaker!=1)append_utf8(nvl_scroll?(small_text?"\n\n\n\n\n\n\n\n\n":"\n\n\n\n"):"\n\n");if(i==index){typing_prefix=nglyphs;typing_nowait=0;}append_utf8(text);}
 text_columns=(current.nvl_start!=0xffffffff||current.standalone||current.centered)?(small_text?88:44):(current.side?(small_text?64:32):(small_text?80:40));
 make_rows();return 1;
}
static unsigned text_page_lines(void){
 return (current.nvl_start!=0xffffffff||current.standalone||current.centered)?(small_text?28:14):(small_text?8:4);
}
static unsigned text_first_row(void){
 unsigned per=text_page_lines();
 if(nvl_scroll&&current.nvl_start!=0xffffffff&&!current.centered&&!current.standalone)return rowcount>per?rowcount-per:0;
 return (unsigned)page*per;
}
static int typing_step(unsigned elapsed){
 unsigned before=typing_scan;
 if(!typing_running||typing_blocked)return 0;
 if(typing_rate)typing_acc+=elapsed*typing_rate;
 while(typing_scan<typing_limit){uint16_t c=glyphs[typing_scan];
  if(c>=TEXT_CPS&&c<TEXT_CPS+1024){typing_rate=text_rate(c-TEXT_CPS);typing_acc=0;typing_scan++;continue;}
  if(c==TEXT_CLICK){typing_scan++;typing_blocked=1;break;}
  if(c>=TEXT_PAUSE){if(!typing_wait){typing_wait=c-TEXT_PAUSE;if(limit_waits&&typing_wait>3000)typing_wait=3000;typing_elapsed=0;}
   typing_elapsed+=elapsed;elapsed=0;if(typing_elapsed<typing_wait)break;
   typing_wait=typing_elapsed=0;typing_scan++;continue;}
  if(typing_rate){if(typing_acc<1000)break;typing_acc-=1000;}
  typing_scan++;
 }
 if(typing_scan>=typing_limit)typing_running=0;
 return typing_scan!=before;
}
static void typing_begin_page(void){
 static const unsigned rates[]={0,40,20,13,25,38,50,75,100};
 unsigned first=text_first_row(),next=first+text_page_lines(),start=0,j,k;
 if(first>0){j=first-1;if(j>=rowcount)j=rowcount?rowcount-1:0;
  for(;;){for(k=text_columns;k>0;k--)if(rows[j][k-1]){start=rows[j][k-1];break;}
   if(start||j==0)break;j--;}}
 typing_limit=nglyphs;
 for(j=next;j<rowcount;j++)if(rows[j][0]){typing_limit=rows[j][0]-1;break;}
 typing_scan=start;if(typing_scan<typing_prefix)typing_scan=typing_prefix;if(typing_scan>typing_limit)typing_scan=typing_limit;
 if(nvl_scroll&&current.nvl_start!=0xffffffff&&!current.centered&&!current.standalone){typing_scan=typing_prefix;typing_limit=nglyphs;}
 typing_rate=rates[text_speed];typing_acc=typing_wait=typing_elapsed=typing_blocked=0;typing_running=typing_scan<typing_limit;
 if(!typing_rate)typing_step(0);
}
static int animation_index(uint32_t id){unsigned i;for(i=0;i<ANIMATION_COUNT;i++)if(animations[i].id==id)return (int)i;return -1;}
static void sync_animations(const unsigned char *data,int n){
 int p=3,i;unsigned mask=0;
 if(n>=3)for(i=0;i<data[2];i++){
  uint32_t id;unsigned kind,len;int idx;if(p+8>n)break;id=u32(data+p);kind=data[p+4];len=u16(data+p+6);p+=8;
  if(p+(int)len>n)break;
  if(kind==3 && (idx=animation_index(id))>=0)mask|=1u<<idx;
  p+=len;
 }
 for(i=0;i<(int)ANIMATION_COUNT;i++){
  if(mask&(1u<<i)){if(!anim_active[i])anim_start[i]=(uint32_t)RTC_GetTicks();anim_active[i]=1;}
  else anim_active[i]=0;
 }
 active_animation_mask=mask;
}
/* Fade time precedes the hold for the incoming frame. The first frame is
   immediate on initial display; its fade is used on subsequent loops. */
static uint32_t animation_asset(uint32_t id,uint32_t *prior,unsigned *weight){
 int idx=animation_index(id);uint32_t elapsed,total=0,i;const Animation *a;
 *prior=0;*weight=255;if(idx<0)return 0;a=&animations[idx];
 for(i=0;i<a->count;i++)total+=a->frames[i].ticks+a->frames[i].fade;
 if(!total)return 0;
 elapsed=(uint32_t)RTC_GetTicks()-anim_start[idx]+a->frames[0].fade;
 if(a->loop)elapsed-=transition_div(elapsed,total)*total;
 else if(elapsed>=total)return a->frames[a->count-1].asset;
 for(i=0;i<a->count;i++){
  unsigned fade=a->frames[i].fade;
  if(elapsed<fade){*prior=a->frames[i?i-1:a->count-1].asset;*weight=transition_div(elapsed*255u,fade);return a->frames[i].asset;}
  elapsed-=fade;if(elapsed<a->frames[i].ticks)return a->frames[i].asset;
  elapsed-=a->frames[i].ticks;
 }
 return a->frames[a->count-1].asset;
}
static void sync_transforms(const unsigned char *data,int n){
 int p=3,i,j;for(j=0;j<32;j++)transform_clocks[j].seen=0;
 if(n>=3)for(i=0;i<data[2];i++){
  uint32_t id;unsigned kind,len;int slot=-1;
  if(p+8>n)break;id=u32(data+p);kind=data[p+4];len=u16(data+p+6);p+=8;if(p+(int)len>n)break;
  if((kind==0||kind==3)&&len>=18){
   for(j=0;j<32;j++)if(transform_clocks[j].used&&transform_clocks[j].id==id){slot=j;break;}
   if(slot<0)for(j=0;j<32;j++)if(!transform_clocks[j].used){slot=j;break;}
   if(slot>=0){TransformClock *c=&transform_clocks[slot];
    if(!c->used||memcmp(c->spec,data+p+2,16)){c->id=id;c->start=(uint32_t)RTC_GetTicks();memcpy(c->spec,data+p+2,16);c->used=1;}
    c->seen=1;
   }
  }
  p+=len;
 }
 for(j=0;j<32;j++)if(!transform_clocks[j].seen)transform_clocks[j].used=0;
}
static void transform_values(uint32_t id,const unsigned char *spec,RencasTransform *out){
 unsigned elapsed=0,duration=u16(spec+4),from=u16(spec),to=u16(spec+2),fraction;int i;
 for(i=0;i<32;i++)if(transform_clocks[i].used&&transform_clocks[i].id==id){elapsed=(uint32_t)RTC_GetTicks()-transform_clocks[i].start;break;}
 fraction=duration&&elapsed<duration?transition_div(elapsed*256u,duration):256;
 if(spec[14]&4)fraction=(fraction*fraction)>>8;
 out->zoom=from<=to?from+(((to-from)*fraction)>>8):from-(((from-to)*fraction)>>8);
 out->anchor_x=u16(spec+6);out->anchor_y=u16(spec+8);out->pos_x=u16(spec+10);out->pos_y=u16(spec+12);
 out->flags=spec[14]&1;out->dx=out->dy=0;
 if((duration&&elapsed<duration&&from!=to)||(spec[14]&2))active_transform_mask=1;
 if(spec[14]&2){unsigned phase=(elapsed*125u>>4)/50u;int shift=phase%5==0?-1:phase%5<3?1:phase%5==3?-1:0;out->dx=shift;out->dy=-shift;}
}
static unsigned particle_mode(const unsigned char *data,int n);
static void snow_draw(void);
static unsigned motion_kind,motion_progress;
static const unsigned char *motion_other;
static int motion_other_length;
static uint16_t *zoom_layer_cache;
static uint32_t zoom_layer_id;
static RencasTransform zoom_layer_transform;
static unsigned zoom_layer_mode,zoom_layer_opacity;
static unsigned zoom_layer_capacity,zoom_layer_x,zoom_layer_y,zoom_layer_w,zoom_layer_h;
static int zoom_layer_valid;
static uint32_t zoom_layer_failed_state=0xffffffffu;
static int zoom_layer_store(void){
 unsigned x,y,left=W,top=H,right=0,bottom=0,need,capacity;
 for(y=0;y<H;y++)for(x=0;x<W;x++)if(vram[y*W+x]){if(x<left)left=x;if(x+1>right)right=x+1;if(y<top)top=y;if(y+1>bottom)bottom=y+1;}
 if(left==W){left=top=right=bottom=0;}
 need=(right-left)*(bottom-top)*2u;capacity=(need+16383u)&~16383u;if(!capacity)capacity=2;if(capacity>W*H*2u)capacity=W*H*2u;
 if(capacity!=zoom_layer_capacity){
  rencas_tile_cache_resize(0);sys_free(zoom_layer_cache);zoom_layer_cache=sys_malloc((int)capacity);
  if(!zoom_layer_cache){zoom_layer_capacity=0;zoom_layer_failed_state=current.state;rencas_asset_cache_enabled(1);return 0;}
  zoom_layer_capacity=capacity;
  rencas_tile_cache_resize((256u*1024u-zoom_layer_capacity)/(64u*64u*3u));
 }
 zoom_layer_x=left;zoom_layer_y=top;zoom_layer_w=right-left;zoom_layer_h=bottom-top;
 for(y=0;y<zoom_layer_h;y++)memcpy(zoom_layer_cache+y*zoom_layer_w,vram+(top+y)*W+left,zoom_layer_w*2u);
 return 1;
}
static void zoom_layer_restore(void){unsigned y;for(y=0;y<zoom_layer_h;y++)memcpy(vram+(zoom_layer_y+y)*W+zoom_layer_x,zoom_layer_cache+y*zoom_layer_w,zoom_layer_w*2u);}

static int find_scene_position(const unsigned char *data,int n,uint32_t id){
 int i,p=3;if(n<3)return -1;
 for(i=0;i<data[2];i++){unsigned kind,pos,len;uint32_t asset;if(p+8>n)return -1;
  asset=u32(data+p);kind=data[p+4];pos=data[p+5];len=u16(data+p+6);p+=8;if(p+(int)len>n)return -1;
  if((kind==0||kind==3)&&asset==id)return (int)pos;p+=len;
 }
 return -1;
}
static int position_x(unsigned pos){return pos==1?W/4:pos==2?(W*3)/4:W/2;}

static int draw_scene_data(const unsigned char *data,int n,int standalone){
 int i,at=3;unsigned j;
 cached_cursor=0xffffffffu;
 if(n<3)return 0;
 sync_animations(data,n);sync_transforms(data,n);active_transform_mask=0;
 particle_mode(data,n);snow_index_base=0;
 rect(0,0,W,H,0);
 for(i=0;i<data[2];i++){
  uint32_t id,prior=0;unsigned kind,pos,len,weight=255;if(at+8>n)return 0;
  id=u32(data+at);kind=data[at+4];pos=data[at+5];len=u16(data+at+6);at+=8;
  if(at+(int)len>n)return 0;
  if(kind==3){id=animation_asset(id,&prior,&weight);if(!id)return 0;kind=0;}
  if(kind==0){int rc,motion_dx=0,high_zoom=0,x=pos==1?-1001:pos==2?-1002:-1000;unsigned mode=len>=2?data[at]:0,opacity=len>=2?data[at+1]:255;
   RencasTransform t,*tp=0;
   if(len>=18){uint32_t clock_id=u32(data+at-8);unsigned z;transform_values(clock_id,data+at+2,&t);tp=&t;
    for(z=0;z<sizeof(zoom_assets)/sizeof(zoom_assets[0]);z++)if(zoom_assets[z][0]==id){id=zoom_assets[z][1];high_zoom=1;t.zoom=zoom_assets[z][2]==5?(t.zoom*2+2)/5:(t.zoom+1)/2;break;}
   }
   if(motion_kind){int oldpos=find_scene_position(motion_other,motion_other_length,u32(data+at-8));unsigned remaining=256u-motion_progress;
    if(motion_kind==5&&oldpos>=0)motion_dx=((position_x((unsigned)oldpos)-position_x(pos))*(int)remaining)/256;
    else if(motion_kind>=6&&motion_kind<=7&&oldpos<0)motion_dx=(int)((W*remaining)>>8)*(motion_kind==6?-1:1);
    else if(motion_kind>=8&&motion_kind<=9&&oldpos<0)motion_dx=(int)((W*motion_progress)>>8)*(motion_kind==8?-1:1);
    if(motion_dx){if(!tp){t.zoom=256;t.anchor_x=128;t.anchor_y=256;t.pos_x=pos==1?64:pos==2?192:128;t.pos_y=256;t.flags=0;t.dx=t.dy=0;tp=&t;}t.dx+=motion_dx;}
   }
   if(prior){rc=tp?rencas_draw_asset_transformed(prior,vram,x,-1000,mode,opacity,tp):rencas_draw_asset_blended(prior,vram,x,-1000,mode,opacity);if(rc<0)return 0;opacity=(opacity*weight+127)/255;}
   if(i==0&&high_zoom&&tp&&zoom_layer_cache&&vram==primary&&!motion_kind&&!prior){
    if(zoom_layer_valid&&zoom_layer_id==id&&zoom_layer_mode==mode&&zoom_layer_opacity==opacity&&!memcmp(&zoom_layer_transform,tp,sizeof(*tp))){zoom_layer_restore();rc=0;}
    else{rc=rencas_draw_asset_transformed(id,vram,x,-1000,mode,opacity,tp);zoom_layer_valid=0;if(rc>=0&&zoom_layer_store()){zoom_layer_id=id;zoom_layer_mode=mode;zoom_layer_opacity=opacity;zoom_layer_transform=*tp;zoom_layer_valid=1;}}
   }else rc=tp?rencas_draw_asset_transformed(id,vram,x,-1000,mode,opacity,tp):rencas_draw_asset_blended(id,vram,x,-1000,mode,opacity);
   if(rc<0)return 0;
  }
  if(kind==1&&snow_enabled&&!standalone&&!data[0]&&!snow_fast_rendering){
   static const uint32_t ids[]={0x5d5e67f9u,0x5a5e6340u,0xe13abcbau,0xe03abb27u,0xdf3ab994u,0x408a4510u,0x438a49c9u};
   for(j=0;j<7;j++)if(id==ids[j]){unsigned saved_mask=active_snow_mask,saved_mode=snow_mode;
    active_snow_mask=1u<<j;snow_mode=1;snow_composing=1;snow_draw();snow_composing=0;
    snow_index_base+=snow_previews[j].count;active_snow_mask=saved_mask;snow_mode=saved_mode;break;
   }
  }
  if(kind==2 && !standalone)overlay_text(data+at,len,pos==3);
  at+=len;
 }
 if(data[0])shade(0,H);
 return 1;
}
/* Compose a whole standalone card into the current framebuffer before a transition. */
static void draw_transition_card(void){
 unsigned per=small_text?28:14,pitch=small_text?7:15,start=(unsigned)page*per;
 unsigned count,j,k,scales[28];int spare,y;
 if(start>=rowcount)start=0;
 count=rowcount-start;if(count>per)count=per;
 spare=H-(int)(count*pitch);
 for(j=0;j<count;j++){unsigned columns=0,big=1;
  while(columns<text_columns&&rows[start+j][columns]){unsigned index=rows[start+j][columns]-1;if(!(glyph_style[index]&STYLE_BIG))big=0;columns++;}
  scales[j]=1;if(columns&&big&&spare>=(int)pitch&&columns*(small_text?4u:8u)*2u<=W-44u){scales[j]=2;spare-=(int)pitch;}
 }
 y=(H-((int)(count*pitch)+(H-(int)(count*pitch)-spare)))/2;
 for(j=0;j<count;j++){unsigned columns=0,scale=scales[j];int x;
  while(columns<text_columns&&rows[start+j][columns])columns++;
  x=(W-(int)(columns*(small_text?4:8)*scale))/2;
  for(k=0;k<columns;k++){unsigned index=rows[start+j][k]-1;styled_glyph(x+(int)(k*(small_text?4:8)*scale),y,glyphs[index],glyph_style[index],small_text,scale);}
  y+=(int)(pitch*scale);
 }
}
static int draw_transition_target(const unsigned char *data,int length,unsigned card){
 if(!draw_scene_data(data,length,(int)card))return 0;
 if(card)draw_transition_card();
 return 1;
}
static int read_current_scene(void){
 int n;if(cached_scene_index!=current.state){
  rencas_tile_cache_clear();
  rencas_snow_cache_release();snow_foreground_compact=0;
  snow_fast_failed_state=0xffffffffu;
  snow_compact_failed_state=0xffffffffu;
  if(snow_hash_keys){sys_free(snow_hash_keys);snow_hash_keys=0;snow_hash_values=0;snow_foreground=0;}
  rencas_asset_cache_clear();
  n=rencas_read_scene(current.state,cached_scene_data,sizeof(cached_scene_data));
  if(n<0){cached_scene_index=0xffffffffu;return n;}
  cached_scene_index=current.state;cached_scene_length=n;
 }
 memcpy(scene,cached_scene_data,(unsigned)cached_scene_length);return cached_scene_length;
}
/* Overlay-only snow is exactly equivalent when every particle layer is
   above all scene art and the dialogue has no portrait above its plate. */
static int snow_fast_eligible(const unsigned char *data,int n){
 static const uint32_t ids[]={0x5d5e67f9u,0x5a5e6340u,0xe13abcbau,0xe03abb27u,0xdf3ab994u,0x408a4510u,0x438a49c9u};
 int i,p=3,seen=0,last=-1,before=0,after=0;if(n<3||data[0]||current.standalone||current.centered||current.side||auto_mode||skip_mode||!snow_enabled)return 0;
 for(i=0;i<data[2];i++){unsigned kind,len;if(p+8>n)return 0;kind=data[p+4];len=u16(data+p+6);p+=8;if(p+(int)len>n)return 0;
  if(kind==1){int j;uint32_t id=u32(data+p-8);if(after)return 0;for(j=0;j<7&&ids[j]!=id;j++);if(j>=7||j<=last)return 0;last=j;seen=1;}
  else if(kind==0&&len<18){if(seen){if(before||after++||(len>=2&&(data[p]!=0||data[p+1]!=255)))return 0;snow_foreground_id=u32(data+p-8);}else before++;}
  else return 0;
  p+=len;
 }
 return seen?(after?(snow_fast_failed_state==current.state?0:2):1):0;
}
static int scene_first_high_zoom(const unsigned char *data,int n){
 unsigned i;if(n<13||!data[2]||data[7]!=0||u16(data+9)<18||n<11+(int)u16(data+9))return 0;
 for(i=0;i<sizeof(zoom_assets)/sizeof(zoom_assets[0]);i++)if(u32(data+3)==zoom_assets[i][0])return 1;
 return 0;
}
static void zoom_cache_release(void){if(zoom_layer_cache){rencas_tile_cache_enabled(0);sys_free(zoom_layer_cache);zoom_layer_cache=0;zoom_layer_capacity=0;zoom_layer_valid=0;rencas_asset_cache_enabled(1);}}
static int render(void){
 int n,y,row_y,spare,cache_hit,live_nvl;unsigned j,k,start,lines_per_page,shown=0,visible_rows,row_scales[28],pitch=small_text?7:15;
 n=read_current_scene();
 if(scene_first_high_zoom(scene,n)){
  if(!zoom_layer_cache&&zoom_layer_failed_state!=current.state){
   rencas_asset_cache_enabled(0);zoom_layer_cache=sys_malloc(W*H*2u);
   if(!zoom_layer_cache){zoom_layer_failed_state=current.state;rencas_asset_cache_enabled(1);}else{zoom_layer_capacity=W*H*2u;zoom_layer_valid=0;rencas_tile_cache_enabled(1);}
  }
 }else zoom_cache_release();
 snow_fast=snow_fast_eligible(scene,n);
 if(snow_fast==2&&snow_compact_failed_state!=current.state)rencas_snow_cache_begin(snow_foreground_id);
 else{rencas_snow_cache_release();snow_foreground_compact=0;}
 if(snow_fast!=2&&snow_hash_keys){sys_free(snow_hash_keys);snow_hash_keys=0;snow_hash_values=0;snow_foreground=0;}
 snow_name_right=(speaker_now<27&&speakers[speaker_now][0])?22+(int)strlen(speakers[speaker_now])*8+28:0;
 cache_hit=cached_cursor!=0xffffffffu&&cached_state==current.state&&cached_speaker==speaker_now&&cached_play_mode==(auto_mode|skip_mode<<1)&&n>=3&&!scene[0]&&!current.centered&&!current.standalone&&!current.side&&!active_animation_mask&&!active_transform_mask&&(!(snow_enabled&&active_snow_mask)||snow_fast);
 if(!cache_hit){int ok;snow_fast_rendering=snow_fast;ok=draw_scene_data(scene,n,current.standalone);snow_fast_rendering=0;if(!ok)return 0;}
 if(snow_fast==2){unsigned w,h,capacity;
  snow_foreground_compact=rencas_snow_cache_ready(snow_foreground_id);
  if(!snow_foreground_compact&&snow_compact_failed_state!=current.state){snow_compact_failed_state=current.state;rencas_snow_cache_release();}
  snow_foreground=rencas_asset_cache_view(snow_foreground_id,&snow_foreground_channels,&w,&h,&capacity);
  if(!snow_foreground_compact&&!snow_foreground&&!cache_hit){
   /* A very complex alpha image may exceed the compact buffer. Retry once
      with the full decoded cache before falling back to streaming. */
   snow_fast_rendering=1;
   if(!draw_scene_data(scene,n,current.standalone)){snow_fast_rendering=0;return 0;}
   snow_fast_rendering=0;snow_foreground=rencas_asset_cache_view(snow_foreground_id,&snow_foreground_channels,&w,&h,&capacity);
  }
  if((snow_foreground_compact||(snow_foreground&&w==W&&h==H&&capacity+12288u<=256u*1024u))&&!snow_hash_keys){snow_hash_keys=sys_malloc(12288);if(snow_hash_keys)snow_hash_values=(uint16_t*)(snow_hash_keys+2048);}
  if((!snow_foreground_compact&&(!snow_foreground||w!=W||h!=H||capacity+12288u>256u*1024u))||!snow_hash_keys){
   snow_fast_failed_state=current.state;snow_fast=0;snow_foreground=0;cache_hit=0;if(!draw_scene_data(scene,n,current.standalone))return 0;
  }
 }
 live_nvl=nvl_scroll&&current.nvl_start!=0xffffffff&&!current.centered&&!current.standalone&&typing_scan<nglyphs;
 if(live_nvl)make_rows_limit(typing_scan);
 if(current.centered||current.standalone){unsigned visible;lines_per_page=small_text?28:14;
  if(current.standalone)rect(0,0,W,H,0x0000);
  start=(unsigned)page*lines_per_page;visible=start<rowcount?rowcount-start:0;if(visible>lines_per_page)visible=lines_per_page;
  y=(H-(int)(visible*pitch))/2;
 }
 else if(scene[0]){lines_per_page=small_text?28:14;y=4;}
 else{
  /* Z.A.T.O.'s inset black dialogue window and overlapping nameplate. */
  rect(12,145,360,71,0x0000);frame(12,145,360,71,0xbdf7);
  if(speaker_now<27 && speakers[speaker_now][0]){
   int width=(int)strlen(speakers[speaker_now])*8+28;
   rect(22,127,width,24,0x0000);frame(22,127,width,24,0xd69a);
   label(29,130,"[",0xffff);label(37,130,speakers[speaker_now],0xffff);
   label(37+(int)strlen(speakers[speaker_now])*8,130,"]",0xffff);
  }
  if(current.side && rencas_draw_asset(current.side,vram,288,132)<0)return 0;
  lines_per_page=small_text?8:4;y=153;
 }
 start=text_first_row();
 visible_rows=start<rowcount?rowcount-start:0;if(visible_rows>lines_per_page)visible_rows=lines_per_page;
 spare=(current.centered||current.standalone?H:H-y)-(int)(visible_rows*pitch);
 for(j=0;j<visible_rows;j++){unsigned columns=0,big=1;
  while(columns<text_columns&&rows[start+j][columns]){unsigned index=rows[start+j][columns]-1;if(!(glyph_style[index]&STYLE_BIG))big=0;columns++;}
  row_scales[j]=1;
  if(columns&&big&&spare>=(int)pitch&&columns*(small_text?4u:8u)*2u<=W-44u){row_scales[j]=2;spare-=(int)pitch;}
 }
 if(current.centered||current.standalone)y=(H-((int)(visible_rows*pitch)+(H-(int)(visible_rows*pitch)-spare)))/2;
 row_y=y;
 for(j=0;j<lines_per_page && start+j<rowcount;j++){
  unsigned scale=row_scales[j];int x0=(scene[0]||current.standalone?8:22);if(current.centered||current.standalone){unsigned columns=0;while(columns<text_columns&&rows[start+j][columns])columns++;x0=(W-(int)(columns*(small_text?4:8)*scale))/2;}
  for(k=0;k<text_columns&&rows[start+j][k];k++){
   if(rows[start+j][k]-1<typing_scan){unsigned index=rows[start+j][k]-1;int x=x0+k*(small_text?4:8)*scale;
    styled_glyph(x,row_y,glyphs[index],glyph_style[index],small_text,scale);}
   shown++;
  }
  row_y+=(int)(pitch*scale);
 }
 page_glyph_count=shown;
 if(!(scene[0]||current.standalone||current.centered)){
  /* A small marker shows there is more text without covering it. */
  rect(355,201,5,1,0xde0f);rect(356,202,3,1,0xde0f);rect(357,203,1,1,0xde0f);
 }
 if(auto_mode||skip_mode)label(344,2,skip_mode?"S":"A",0xde0f);
 if(!scene[0]&&!current.centered&&!current.standalone&&!current.side&&!active_animation_mask&&!active_transform_mask&&(!(snow_enabled&&active_snow_mask)||snow_fast)){cached_cursor=cursor;cached_page=page;cached_state=current.state;cached_speaker=speaker_now;cached_play_mode=auto_mode|skip_mode<<1;}
 if(cache_hit&&!snow_enabled)Bdisp_PutDisp_DD_stripe(127,H-1);else Bdisp_PutDisp_DD();
 if(live_nvl)make_rows();
 return 1;
}
/* Save and restore in reverse order so overlapping translucent flakes never
   accumulate or damage the scene under them. */
static void snow_remove(void){
 int i,k;if(!snow_visible)return;
 for(i=(int)snow_count-1;i>=0;i--){SnowDot *d=&flakes[i];
  for(k=15;k>=0;k--){int x=d->x+(k&3),y=d->y+(k>>2);
   if(x>=0&&x<W&&y>=0&&y<H)primary[y*W+x]=d->under[k];
  }
 }
 snow_visible=0;
}
typedef struct {const SnowPreview *spec;uint32_t seed;short vx,vy;unsigned char menu,depth;} SnowCache;
static SnowCache snow_cache[SNOW_LIMIT];
static unsigned transition_div(unsigned value,unsigned divisor);
static const SnowPreview *snow_spec_at(unsigned i){
 unsigned j,offset=i;
 for(j=0;j<7;j++)if(active_snow_mask&(1u<<j)){
  if(offset<snow_previews[j].count)return &snow_previews[j];offset-=snow_previews[j].count;
 }
 return &snow_previews[0];
}
static uint16_t snow_blend(uint16_t dst,uint16_t color,unsigned alpha,int add){
 unsigned r=(dst>>11)&31,g=(dst>>5)&63,b=dst&31;
 unsigned sr=(color>>11)&31,sg=(color>>5)&63,sb=color&31;
 if(add){r+=(sr*alpha+127)>>8;g+=(sg*alpha+127)>>8;b+=(sb*alpha+127)>>8;
  if(r>31)r=31;if(g>63)g=63;if(b>31)b=31;
 }else{r=(r*(256-alpha)+sr*alpha)>>8;g=(g*(256-alpha)+sg*alpha)>>8;b=(b*(256-alpha)+sb*alpha)>>8;}
 return (uint16_t)((r<<11)|(g<<5)|b);
}
/* Reapply the cached foreground over the snow, using the same RGB565
   rounding as the regular image decoder. */
static uint16_t snow_foreground_over(unsigned position,uint16_t dst){
 const unsigned char *p;unsigned color,a;
 if(snow_foreground_compact){if(rencas_snow_cache_pixel(position,&color,&a)<0)return dst;if(a==255)return primary[position];}
 else{p=snow_foreground+position*snow_foreground_channels;color=((unsigned)p[0]<<8)|p[1];a=snow_foreground_channels==3?p[2]:255;}
 unsigned r,g,b;if(!a)return dst;if(a==255)return (uint16_t)color;a++;
 r=(((dst>>11)&31)*(256-a)+((color>>11)&31)*a)>>8;
 g=(((dst>>5)&63)*(256-a)+((color>>5)&63)*a)>>8;
 b=((dst&31)*(256-a)+(color&31)*a)>>8;
 return (uint16_t)((r<<11)|(g<<5)|b);
}
static void snow_draw(void){
 unsigned i;int menu_mode=(snow_mode&8)!=0,preview=(snow_mode&256)!=0;
 if(snow_fast==2&&!snow_composing&&!menu_mode&&!preview&&snow_hash_keys)memset(snow_hash_keys,0,2048*sizeof(*snow_hash_keys));
 snow_count=0;
 if(preview)snow_count=snow_previews[snow_preview_index].count;
 else if(menu_mode){snow_count=snow_phase*3u;if(snow_count>50)snow_count=50;}
 else{unsigned j;for(j=0;j<7;j++)if(active_snow_mask&(1u<<j))snow_count+=snow_previews[j].count;if(snow_count>SNOW_LIMIT)snow_count=SNOW_LIMIT;}
 for(i=0;i<snow_count;i++){
  uint32_t seed;int x,y,vx,vy,tx,ty,k;unsigned kind,slot=snow_composing?i+snow_index_base:i;
  SnowDot *d;SnowCache *cached;if(slot>=SNOW_LIMIT)break;d=&flakes[slot];cached=&snow_cache[slot];
  const SnowPreview *spec=preview?&snow_previews[snow_preview_index]:menu_mode?&snow_previews[1]:snow_spec_at(i);
  const unsigned char *alpha;
  if(cached->spec!=spec||cached->menu!=(unsigned)menu_mode){unsigned a,b;
   seed=(i+(snow_composing?snow_index_base:0)+1)*2654435761u;seed^=seed>>13;seed*=2246822519u;seed^=seed>>16;a=seed>>3;b=seed>>11;
   cached->seed=seed;cached->depth=(unsigned char)(seed%10u);cached->menu=(unsigned char)menu_mode;cached->spec=spec;
   if(menu_mode){
    int wind=(int)(a%7u)-3;
    cached->vx=(short)((wind*(15-(int)cached->depth))/10);
    cached->vy=(short)(21-(int)cached->depth);
   }
   else{unsigned xr=(unsigned)(spec->xhi-spec->xlo+1),yr=(unsigned)(spec->yhi-spec->ylo+1);
    cached->vx=(short)(spec->xlo+(int)(a-transition_div(a,xr)*xr));cached->vy=(short)(spec->ylo+(int)(b-transition_div(b,yr)*yr));}
  }
  seed=cached->seed;vx=cached->vx;vy=cached->vy;
  tx=(int)((((snow_phase%7640u)*128u+snow_tick_fraction)*(unsigned)(vx<0?-vx:vx))/2560u);
  ty=(int)((((snow_phase%4300u)*128u+snow_tick_fraction)*(unsigned)(vy<0?-vy:vy))/2560u);
  x=(int)((seed+tx)%382u);if(vx<0)x=(int)((seed+382u-(unsigned)(tx%382))%382u);
  y=(int)((seed>>9)%215u);y=vy<0?(y+215-(ty%215))%215:(y+ty)%215;
  if(menu_mode)x=85+x%297;
  kind=(unsigned)(spec-snow_previews);
  alpha=menu_mode?title_snow[cached->depth]:scene_snow[kind==1||kind==3?1:kind==4?2:kind==5?3:kind==6?4:0];
  d->x=(short)(x-2);d->y=(short)(y-2);
  for(k=0;k<16;k++){int px=d->x+(k&3),py=d->y+(k>>2);unsigned a=alpha[k];uint16_t *target=snow_composing?vram:primary;
   if(px<0||px>=W||py<0||py>=H){d->under[k]=0;continue;}
   d->under[k]=target[py*W+px];
   if(!a)continue;
   if(!snow_composing&&!menu_mode&&!preview&&((py>=145&&px>=12&&px<372)||(py>=127&&py<151&&px>=22&&px<(snow_fast?snow_name_right:260))))continue;
   if(snow_fast==2&&!snow_composing&&!menu_mode&&!preview){
    unsigned position=(unsigned)(py*W+px),key=position+1,hash=(position*2654435761u)>>21;
    while(snow_hash_keys[hash]&&snow_hash_keys[hash]!=key)hash=(hash+1)&2047u;
    if(!snow_hash_keys[hash]){snow_hash_keys[hash]=key;snow_hash_values[hash]=0;}
    snow_hash_values[hash]=snow_blend(snow_hash_values[hash],spec->color,a,(active_snow_add_mask&(1u<<kind))!=0);
    target[position]=snow_foreground_over(position,snow_hash_values[hash]);
   }else target[py*W+px]=snow_blend(d->under[k],spec->color,a,!menu_mode&&!preview&&(active_snow_add_mask&(1u<<kind)));
  }
 }
 if(!snow_composing)snow_visible=1;
}
static void snow_reset(unsigned mode){
 static unsigned previous=~0u,previous_mask,previous_preview;
 unsigned key=mode&(1u|8u|256u),mask=active_snow_mask;
 snow_visible=0;snow_mode=mode;
 if(key!=previous||(!(mode&8)&&mask!=previous_mask)||((mode&256)&&previous_preview!=snow_preview_index)){snow_phase=0;snow_tick_fraction=0;}
 snow_last_tick=(uint32_t)RTC_GetTicks();
 previous=key;previous_mask=mask;previous_preview=snow_preview_index;
 if((mode&8)||(mode&256)||((mode&512)&&(mode&1))||(snow_fast&&(mode&1))){snow_draw();Bdisp_PutDisp_DD();}
}
static void snow_advance(void){
 uint32_t now=(uint32_t)RTC_GetTicks(),ticks=now-snow_last_tick;
 snow_last_tick=now;if(ticks>1280u)ticks=1280u;
 ticks=ticks*20u+snow_tick_fraction;snow_phase+=ticks>>7;snow_tick_fraction=ticks&127u;
}
static unsigned particle_mode(const unsigned char *data,int n){
 int i,pos=3;unsigned result=0;active_snow_mask=active_snow_add_mask=0;if(n<3)return 0;
 for(i=0;i<data[2];i++){
  uint32_t id;unsigned kind,len;if(pos+8>n)return 0;id=u32(data+pos);kind=data[pos+4];len=u16(data+pos+6);pos+=8;
  if(pos+(int)len>n)return 0;
  if(kind==1){static const uint32_t ids[]={0x5d5e67f9u,0x5a5e6340u,0xe13abcbau,0xe03abb27u,0xdf3ab994u,0x408a4510u,0x438a49c9u};unsigned j;
   for(j=0;j<7;j++)if(id==ids[j]){active_snow_mask|=1u<<j;if(len&&data[pos]==2)active_snow_add_mask|=1u<<j;result|=1;break;}
  }
  pos+=len;
 }
 return snow_enabled?result:0;
}
static int translate_key(int raw){
 switch(raw){case KEY_PRGM_RETURN:return KEY_CTRL_EXE;case KEY_PRGM_LEFT:return KEY_CTRL_LEFT;
 case KEY_PRGM_RIGHT:return KEY_CTRL_RIGHT;case KEY_PRGM_UP:return KEY_CTRL_UP;case KEY_PRGM_DOWN:return KEY_CTRL_DOWN;
 case KEY_PRGM_F1:return KEY_CTRL_F1;case KEY_PRGM_F2:return KEY_CTRL_F2;case KEY_PRGM_F3:return KEY_CTRL_F3;
 case KEY_PRGM_F4:return KEY_CTRL_F4;case KEY_PRGM_F5:return KEY_CTRL_F5;case KEY_PRGM_F6:return KEY_CTRL_F6;case KEY_PRGM_OPTN:return KEY_CTRL_OPTN;case KEY_PRGM_ALPHA:return KEY_CTRL_ALPHA;case KEY_PRGM_EXIT:return KEY_CTRL_EXIT;default:return 0;}
}
static void release_held_key(void){
 int col,row,result;unsigned short code;
 do{col=row=0;code=0;result=GetKeyWait_OS(&col,&row,KEYWAIT_HALTOFF_TIMEROFF,0,0,&code);if(result==1)CMT_Delay_100micros(50);}while(result==1);
 snow_last_key=0;repeat_active=0;
}
static int key_pending(void){
 int col=0,row=0,result,raw;unsigned short code=0;
 result=GetKeyWait_OS(&col,&row,KEYWAIT_HALTOFF_TIMEROFF,0,0,&code);
 raw=result==1?col*10+row-1:0;
 if(!raw){snow_last_key=0;return 0;}
 if((unsigned)raw==snow_last_key)return 0;
 snow_last_key=(unsigned)raw;return translate_key(raw)!=0;
}
/* Directional repeat is limited to menus. Story advance remains one press. */
static int navigation_key(int raw,unsigned mode){
 int key;if(!raw){snow_last_key=0;repeat_active=0;return 0;}
 key=translate_key(raw);
 if((unsigned)raw!=snow_last_key){snow_last_key=raw;repeat_tick=RTC_GetTicks();repeat_active=0;return key;}
 if((mode&512)&&(key==KEY_CTRL_UP||key==KEY_CTRL_DOWN||key==KEY_CTRL_LEFT||key==KEY_CTRL_RIGHT)
    &&RTC_Elapsed_ms(repeat_tick,repeat_active?90:400)){repeat_tick=RTC_GetTicks();repeat_active=1;return key;}
 return 0;
}
static void autosave_update(void);
static void capture_thumbnail(void);
static int autosave_active;
static int animated_key(unsigned mode){
 int col,row,result,raw,key,start=RTC_GetTicks(),auto_start=start,auto_ready=0;unsigned short code;
 snow_reset(mode);
 for(;;){
  if(autosave_active)autosave_update();
  col=row=0;code=0;result=GetKeyWait_OS(&col,&row,KEYWAIT_HALTOFF_TIMEROFF,0,0,&code);
  raw=result==1?col*10+row-1:0;
  key=navigation_key(raw,mode);
  if(key){
   if(autosave_active&&(key==KEY_CTRL_F1||key==KEY_CTRL_OPTN||key==KEY_CTRL_EXIT))capture_thumbnail();
   snow_remove();
   if(snow_hash_keys&&key!=KEY_CTRL_EXE&&key!=KEY_CTRL_RIGHT&&key!=KEY_CTRL_LEFT){sys_free(snow_hash_keys);snow_hash_keys=0;snow_hash_values=0;snow_foreground=0;snow_fast=0;}
   if((mode&32)&&(key==KEY_CTRL_EXE||key==KEY_CTRL_RIGHT||key==KEY_CTRL_LEFT)&&typing_running){typing_scan=typing_limit;typing_running=typing_blocked=0;if(!render())return KEY_CTRL_EXIT;if((mode&8)||(mode&256)||(snow_fast&&(mode&1))){snow_draw();Bdisp_PutDisp_DD();}continue;}
   return key;
  }
  if(mode&64){
   if(!typing_running){
    if(!auto_ready){auto_start=RTC_GetTicks();auto_ready=1;}
    {static const unsigned auto_percent[]={50,75,100,150,200};unsigned delay=skip_mode?80u:((400u+page_glyph_count*15u)*auto_percent[auto_delay])/100u;
     if(limit_waits&&delay>3000)delay=3000;
     if(RTC_Elapsed_ms(auto_start,(int)delay)){snow_remove();return KEY_CTRL_EXE;}}
   }else auto_ready=0;
  }
  if((mode&128)&&!typing_running){snow_remove();return KEY_CTRL_EXE;}
  if(RTC_Elapsed_ms(start,30)){
   int reveal_changed=0,now=RTC_GetTicks();unsigned elapsed=((unsigned short)((unsigned short)now-(unsigned short)start)*125u)>>4;
   start=now;
   snow_remove();snow_advance();
   if(mode&32){unsigned remaining=elapsed;while(remaining&&typing_running&&!typing_blocked){unsigned step=remaining>50?50:remaining;reveal_changed|=typing_step(step);remaining-=step;}}
   if((mode&16)||reveal_changed||((mode&1)&&!(mode&(256|512))&&!snow_fast)){if(!render())return KEY_CTRL_EXIT;}
   if((mode&8)||(mode&256)||((mode&512)&&(mode&1))||(snow_fast&&(mode&1))){snow_draw();Bdisp_PutDisp_DD();}
  }
  CMT_Delay_100micros(50);
 }
}
static int menu_key(unsigned mode){return animated_key(mode|512u);}
static void wait_ms(unsigned ms,unsigned hard){
 int start,last;if(!ms||skip_mode)return;if(limit_waits&&ms>3000)ms=3000;start=RTC_GetTicks();last=start;
 while(!RTC_Elapsed_ms(start,(int)ms)){
  if(!hard&&key_pending()){release_held_key();return;}
  if((snow_mode || active_animation_mask || active_transform_mask) && RTC_Elapsed_ms(last,30)){
   snow_remove();snow_advance();
   if((active_animation_mask||active_transform_mask||(snow_mode&1)) && timed_scene){vram=primary;draw_transition_target(timed_scene,timed_scene_length,timed_card);}
   if((snow_mode&8)||(snow_mode&256))snow_draw();
   Bdisp_PutDisp_DD();last=RTC_GetTicks();
  }
  CMT_Delay_100micros(50);
 }
}
static uint16_t mix_pixel(uint16_t a,uint16_t b,unsigned weight){
 unsigned r=(((a>>11)&31)*(256-weight)+((b>>11)&31)*weight)>>8;
 unsigned g=(((a>>5)&63)*(256-weight)+((b>>5)&63)*weight)>>8;
 unsigned bl=((a&31)*(256-weight)+(b&31)*weight)>>8;
 return (r<<11)|(g<<5)|bl;
}
static int back_buffer_ok(void){
 uintptr_t address=(uintptr_t)secondary;
 if(!address||(address&1))return 0;
 return (address>=0x88000000u&&address<=0x8fffffffu)||(address>=0xa0000000u&&address<=0xafffffffu);
}
/* Draw the new scene to the OS's secondary VRAM, then interpolate the
   visible framebuffer toward it. No extra 162 KiB heap buffer is required. */
/* Shift/subtract division avoids the calculator toolchain's variable divide helper. */
static unsigned transition_div(unsigned value,unsigned divisor){
 unsigned bit=1,result=0;if(!divisor)return 0;
 while(divisor<=value/2&&divisor<=0x7fffffffu){divisor<<=1;bit<<=1;}
 while(bit){if(value>=divisor){value-=divisor;result|=bit;}divisor>>=1;bit>>=1;}return result;
}
static unsigned transition_elapsed(int start){return ((unsigned short)((unsigned short)RTC_GetTicks()-(unsigned short)start)*125u)>>4;}
static int transition_scene(const unsigned char *data,int length,unsigned effect,unsigned ms,unsigned card){
 unsigned i,previous=0;int start,last,leaving=(effect==8||effect==9||effect==3||effect==4),layer_move=0;
 if(effect!=10){if(transition_rate==1)ms>>=1;else if(transition_rate==2)ms+=ms>>1;else if(transition_rate==3)ms*=2;}
 snow_remove();snow_fast=0;snow_mode=0;
 if(snow_hash_keys){sys_free(snow_hash_keys);snow_hash_keys=0;snow_hash_values=0;snow_foreground=0;}
 if(skip_mode)effect=0;
 if(!transitions_enabled&&effect!=10)effect=0;
 if(!back_buffer_ok()){
  vram=primary;if(!draw_transition_target(data,length,card))return 0;
  Bdisp_PutDisp_DD();snow_reset(particle_mode(data,length));if(effect==10)wait_ms(ms,1);if(length>0&&length<=(int)sizeof(cached_scene_data)){memcpy(cached_scene_data,data,(unsigned)length);cached_scene_length=length;cached_scene_index=0xffffffffu;}return 1;
 }
 cached_menu=-1;
 leaving=(effect==8||effect==9||effect==3||effect==4);
 layer_move=effect>=5&&effect<=9&&cached_scene_length>=3;
 if(leaving){for(i=0;i<W*H;i++)secondary[i]=primary[i];}
 else{vram=secondary;if(!draw_transition_target(data,length,card)){vram=primary;return 0;}vram=primary;}
 if(effect==0||effect==10||ms==0){
  for(i=0;i<W*H;i++)primary[i]=secondary[i];Bdisp_PutDisp_DD();
  snow_reset(particle_mode(data,length));if(effect==10)wait_ms(ms,1);return 1;
 }
 start=last=RTC_GetTicks();
 for(;;){unsigned now=transition_elapsed(start),progress,delta;
  if(now>ms)now=ms;
  progress=transition_div(now*256u,ms);if(progress>256)progress=256;
  delta=progress>previous?progress-previous:0;
  if(layer_move){
   unsigned eased=(progress*progress)>>8;
   motion_kind=effect;motion_progress=eased;motion_other=leaving?data:cached_scene_data;
   motion_other_length=leaving?length:cached_scene_length;vram=primary;
   if(!draw_transition_target(leaving?cached_scene_data:data,leaving?cached_scene_length:length,card)){motion_kind=0;return 0;}
   motion_kind=0;
  }else if(effect>=6&&effect<=9){int x,y,offset;
   unsigned eased=(progress*progress)>>8,travelled=transition_div(eased*48u,256u);if(travelled>48)travelled=48;
   if(effect==6||effect==7)offset=(int)(48-travelled)*(effect==6?-1:1);else offset=(int)travelled*(effect==8?-1:1);
   for(y=0;y<H;y++)for(x=0;x<W;x++){int sx=x-offset;primary[y*W+x]=(sx>=0&&sx<W)?secondary[y*W+sx]:secondary[y*W+x];}
  }else if(effect==3||effect==4){int x,y,dx=0,dy=0;unsigned phase=now-transition_div(now,200u)*200u;
   int amplitude=effect==3?3:5;int magnitude;
   if(phase>100)phase=200-phase;
   magnitude=amplitude-(int)transition_div(2u*(unsigned)amplitude*phase,100u);
   if(effect==3)dy=magnitude;else dx=magnitude;
   for(y=0;y<H;y++)for(x=0;x<W;x++){int sx=x-dx,sy=y-dy;primary[y*W+x]=(sx>=0&&sx<W&&sy>=0&&sy<H)?secondary[sy*W+sx]:0;}
  }else if(effect==2){
   if(progress<128){unsigned before=previous>128?128:previous,remaining=128-before;
    unsigned w=remaining?transition_div((progress-before)*256u,remaining):256;if(w>256)w=256;
    for(i=0;i<W*H;i++)primary[i]=mix_pixel(primary[i],0,w);
   }else{unsigned w=(progress-128)*2;for(i=0;i<W*H;i++)primary[i]=mix_pixel(0,secondary[i],w);}
  }else if(delta){unsigned remaining=256-previous,w=remaining?transition_div(delta*256u,remaining):256;if(w>256)w=256;
   for(i=0;i<W*H;i++)primary[i]=mix_pixel(primary[i],secondary[i],w);
  }
  Bdisp_PutDisp_DD();previous=progress;
  if(now>=ms)break;
  while(!RTC_Elapsed_ms(last,30)&&!RTC_Elapsed_ms(start,(int)ms)){
   if(key_pending()){release_held_key();goto transition_done;}
   CMT_Delay_100micros(50);
  }
  last=RTC_GetTicks();
 }
transition_done:
 vram=primary;
 if(leaving){if(!draw_transition_target(data,length,card))return 0;}
 else for(i=0;i<W*H;i++)primary[i]=secondary[i];
 Bdisp_PutDisp_DD();snow_reset(particle_mode(data,length));
 if(length>0&&length<=(int)sizeof(cached_scene_data)){memcpy(cached_scene_data,data,(unsigned)length);cached_scene_length=length;cached_scene_index=0xffffffffu;}
 return 1;
}
/* Only a step containing a text layer introduces the upcoming card. */
static int step_has_text(const unsigned char *data,int length){
 int at=3,i;if(length<3)return 0;
 for(i=0;i<data[2];i++){unsigned kind,len;if(at+8>length)return 0;kind=data[at+4];len=u16(data+at+6);at+=8;if(at+(int)len>length)return 0;if(kind==2)return 1;at+=len;}
 return 0;
}
static int play_timeline(uint32_t index){
 int n=rencas_read_timeline(index,timeline,sizeof(timeline)),pos=2;unsigned count,i;
 if(n<2)return 0;count=u16(timeline);
 for(i=0;i<count;i++){
  unsigned kind,flags,ms,len;if(pos+8>n)return 0;
  kind=timeline[pos];flags=timeline[pos+1];ms=u32(timeline+pos+2);len=u16(timeline+pos+6);pos+=8;
  if(pos+(int)len>n)return 0;
  if(kind==0){unsigned card=index<COUNT&&current.standalone&&step_has_text(timeline+pos,len);
   timed_scene=timeline+pos;timed_scene_length=len;timed_card=card;
   if(!transition_scene(timeline+pos,len,flags,ms,card))return 0;}
  else if(kind==1&&!len)wait_ms(ms,flags&1);else return 0;
  pos+=len;
 }
 return pos==n;
}
static void message(const char *a,const char *b){cached_cursor=0xffffffffu;rect(0,0,W,H,0x0000);label(8,60,a,0xffff);label(8,85,b,0xffff);Bdisp_PutDisp_DD();animated_key(0);}
/* Track actually advanced story records for the optional read-only skip mode.
   Persist alongside a save, never once per displayed line. */
#define READ_BYTES ((COUNT+7u)/8u)
static unsigned char *read_progress;static unsigned read_dirty;
static const unsigned short readpath[]={'\\','\\','f','l','s','0','\\','R','N','R','E','A','D','.','D','A','T',0};
static uint32_t read_checksum(const unsigned char *b){uint32_t h=2166136261u;unsigned i;for(i=0;i<READ_BYTES;i++)h=(h^b[i])*16777619u;return h;}
static void read_progress_init(void){
 uint32_t *head;int h,n;unsigned total=READ_BYTES+12u;
 read_progress=sys_malloc((int)total);if(!read_progress)return;memset(read_progress,0,total);head=(uint32_t*)read_progress;
 h=Bfile_OpenFile_OS(readpath,READ,0);if(h<0)return;n=Bfile_ReadFile_OS(h,read_progress,(int)total,0);Bfile_CloseFile_OS(h);
 if(n!=(int)total||head[0]!=0x524e5231u||head[1]!=COUNT||u32(read_progress+8+READ_BYTES)!=read_checksum(read_progress+8))memset(read_progress,0,total);
}
static int has_read(uint32_t index){return read_progress&&index<COUNT&&(read_progress[8+(index>>3)]&(1u<<(index&7)));}
static void mark_read(uint32_t index){if(read_progress&&index<COUNT&&!has_read(index)){read_progress[8+(index>>3)]|=(unsigned char)(1u<<(index&7));read_dirty=1;}}
static int write_read_progress(void){
 uint32_t checksum,*head;unsigned total=READ_BYTES+12u,offset;size_t size=total;int h,n;unsigned char check[64];
 if(!read_dirty||!read_progress)return 1;head=(uint32_t*)read_progress;head[0]=0x524e5231u;head[1]=COUNT;checksum=read_checksum(read_progress+8);
 read_progress[8+READ_BYTES]=(unsigned char)(checksum>>24);read_progress[9+READ_BYTES]=(unsigned char)(checksum>>16);read_progress[10+READ_BYTES]=(unsigned char)(checksum>>8);read_progress[11+READ_BYTES]=(unsigned char)checksum;
 h=Bfile_OpenFile_OS(readpath,WRITE,0);if(h<0){if(Bfile_CreateEntry_OS(readpath,CREATEMODE_FILE,&size)<0)return 0;h=Bfile_OpenFile_OS(readpath,WRITE,0);}if(h<0)return 0;
 n=Bfile_WriteFile_OS(h,read_progress,(int)total);Bfile_CloseFile_OS(h);if(n<0)return 0;
 h=Bfile_OpenFile_OS(readpath,READ,0);if(h<0)return 0;
 for(offset=0;offset<total;offset+=sizeof(check)){unsigned count=total-offset;if(count>sizeof(check))count=sizeof(check);
  n=Bfile_ReadFile_OS(h,check,(int)count,(int)offset);if(n!=(int)count||memcmp(check,read_progress+offset,count)){Bfile_CloseFile_OS(h);return 0;}
 }
 Bfile_CloseFile_OS(h);read_dirty=0;return 1;
}
/* Full-story saves use separate files from the opening prototype. */
static unsigned short savepath[]={ '\\','\\','f','l','s','0','\\','R','N','F','U','L','L','1','.','S','A','V',0 };
#define THUMB_W 48
#define THUMB_H 27
#define THUMB_PIXELS (THUMB_W*THUMB_H)
static unsigned short thumbpath[]={'\\','\\','f','l','s','0','\\','R','N','T','H','M','B','1','.','D','A','T',0};
static uint16_t *thumbnail_data;static int thumbnail_ready;
static unsigned short slot_character(int slot){return (unsigned short)(slot<4?'1'+slot:slot<10?'A'+slot-4:'Q');}
static void capture_thumbnail(void){
 unsigned x,y;if(!thumbnail_data){thumbnail_data=sys_malloc(THUMB_PIXELS*4);if(!thumbnail_data){zoom_cache_release();rencas_asset_cache_release();snow_fast=0;snow_foreground=0;if(snow_hash_keys){sys_free(snow_hash_keys);snow_hash_keys=0;snow_hash_values=0;}thumbnail_data=sys_malloc(THUMB_PIXELS*4);}}if(!thumbnail_data){thumbnail_ready=0;return;}
 for(y=0;y<THUMB_H;y++)for(x=0;x<THUMB_W;x++)thumbnail_data[y*THUMB_W+x]=primary[(y*8u)*W+x*8u];
 thumbnail_ready=1;
}
static void write_thumbnail(int slot){
 size_t size=THUMB_PIXELS*2;int h;if(!thumbnail_ready)return;thumbpath[13]=slot_character(slot);
 h=Bfile_OpenFile_OS(thumbpath,WRITE,0);if(h<0){if(Bfile_CreateEntry_OS(thumbpath,CREATEMODE_FILE,&size)<0)return;h=Bfile_OpenFile_OS(thumbpath,WRITE,0);}
 if(h<0)return;Bfile_WriteFile_OS(h,thumbnail_data,(int)size);Bfile_CloseFile_OS(h);
}
static void display_thumbnail(int slot,int left,int top){
 int h,n,x,y;uint16_t *image;if(!thumbnail_data){thumbnail_data=sys_malloc(THUMB_PIXELS*4);if(!thumbnail_data){zoom_cache_release();rencas_asset_cache_release();snow_fast=0;snow_foreground=0;if(snow_hash_keys){sys_free(snow_hash_keys);snow_hash_keys=0;snow_hash_values=0;}thumbnail_data=sys_malloc(THUMB_PIXELS*4);}}if(!thumbnail_data)return;
 image=thumbnail_data+THUMB_PIXELS;thumbpath[13]=slot_character(slot);h=Bfile_OpenFile_OS(thumbpath,READ,0);if(h<0)return;
 n=Bfile_ReadFile_OS(h,image,THUMB_PIXELS*2,0);Bfile_CloseFile_OS(h);if(n!=THUMB_PIXELS*2)return;
 for(y=0;y<THUMB_H;y++)for(x=0;x<THUMB_W;x++)vram[(top+y)*W+left+x]=image[y*THUMB_W+x];
}
static int read_slot(int slot,uint32_t *data){
 int h,r;savepath[13]=slot_character(slot);h=Bfile_OpenFile_OS(savepath,READ,0);if(h<0)return 0;
 r=Bfile_ReadFile_OS(h,data,16,0);Bfile_CloseFile_OS(h);
 if(r!=16||(data[0]!=0x524e4631&&data[0]!=0x524e4632)||data[1]>=COUNT||data[3]!=(data[0]^data[1]^data[2]^0x592ac))return -1;
 return 1;
}
static int save_slot(int slot){
 uint32_t data[4]={0x524e4632,cursor,(uint32_t)page,0},check[4];size_t size=sizeof(data);int h,r;
 savepath[13]=slot_character(slot);data[3]=data[0]^data[1]^data[2]^0x592ac;h=Bfile_OpenFile_OS(savepath,WRITE,0);
 if(h<0){if(Bfile_CreateEntry_OS(savepath,CREATEMODE_FILE,&size)<0)return 0;h=Bfile_OpenFile_OS(savepath,WRITE,0);}
 if(h<0)return 0;
 r=Bfile_WriteFile_OS(h,data,sizeof(data));Bfile_CloseFile_OS(h);
 if(r>=0&&read_slot(slot,check)==1&&check[1]==cursor&&check[2]==(uint32_t)page){write_thumbnail(slot);write_read_progress();return 1;}return 0;
}
/* Sample short tick deltas so the 16-bit RTC wrap cannot bypass the interval.
   Start each session with a fresh five-minute quiet period. */
#define AUTOSAVE_TICKS (5u*60u*128u)
static uint32_t autosave_elapsed,autosave_cursor=0xffffffffu,autosave_page;
static unsigned short autosave_last_tick;
static void autosave_begin(void){autosave_elapsed=0;autosave_last_tick=(unsigned short)RTC_GetTicks();autosave_cursor=0xffffffffu;autosave_page=0;}
static void autosave_update(void){
 unsigned short now=(unsigned short)RTC_GetTicks();unsigned delta=(unsigned short)(now-autosave_last_tick);
 autosave_last_tick=now;
 if(autosave_elapsed<AUTOSAVE_TICKS){autosave_elapsed+=delta;if(autosave_elapsed<AUTOSAVE_TICKS)return;}
 if(autosave_cursor==cursor&&autosave_page==(uint32_t)page)return;
 /* Back off for a full interval even on an I/O error. */
 autosave_elapsed=0;capture_thumbnail();if(save_slot(3)){autosave_cursor=cursor;autosave_page=(uint32_t)page;}
}
static int load_slot(int slot){
 uint32_t data[4];int n;if(read_slot(slot,data)!=1)return 0;cursor=data[1];page=data[2];reveal_cursor=0xffffffffu;
 if(!prepare(cursor))return 0;
 /* Earlier saves used twelve lines per full-screen page. Preserve the
    reader's position conservatively after expanding to fourteen lines. */
 if(data[0]==0x524e4631&&page>0){n=rencas_read_scene(current.state,scene,sizeof(scene));
  if(n<1)return 0;
  if(scene[0]||current.standalone||current.centered)page=(int)((data[2]*12u)/14u);
 }
 return 1;
}
/* Gallery and settings survive independently of the ordinary story slots. */
static unsigned short prefpath[]={ '\\','\\','f','l','s','0','\\','R','N','P','R','E','F','S','.','S','A','V',0 };
static void read_preferences(void){
 uint32_t d[5];int h=Bfile_OpenFile_OS(prefpath,READ,0),n;
 if(h<0)return;
 n=Bfile_ReadFile_OS(h,d,sizeof(d),0);Bfile_CloseFile_OS(h);
 if(n==(int)sizeof(d)&&d[0]==0x524e5031&&d[4]==(d[0]^d[1]^d[2]^d[3]^0x7219ac)){
  unsigned extra=(d[3]>>8)&7,auto_setting=(d[3]>>13)&7;
  auto_delay=auto_setting&&auto_setting<=5?auto_setting-1:2;skip_read_only=(d[3]>>16)&1;
  gallery_bits[0]=d[1];gallery_bits[1]=d[2];snow_enabled=d[3]&1;transitions_enabled=(d[3]&2)==0;text_speed=extra?extra+2:(d[3]>>2)&3;if(text_speed>8)text_speed=0;small_text=(d[3]>>4)&1;transition_rate=(d[3]>>5)&3;nvl_scroll=(d[3]>>11)&1;limit_waits=(d[3]>>12)&1;
 }
}
static int write_preferences(void){
 uint32_t flags=snow_enabled|(transitions_enabled?0:2)|((text_speed<=2?text_speed:0)<<2)|(small_text<<4)|(transition_rate<<5)|((text_speed>2?text_speed-2:0)<<8)|(nvl_scroll<<11)|(limit_waits<<12)|((auto_delay+1)<<13)|(skip_read_only<<16);
 uint32_t d[5]={0x524e5031,gallery_bits[0],gallery_bits[1],flags,0};size_t size=sizeof(d);int h,n;
 d[4]=d[0]^d[1]^d[2]^d[3]^0x7219ac;h=Bfile_OpenFile_OS(prefpath,WRITE,0);
 if(h<0){if(Bfile_CreateEntry_OS(prefpath,CREATEMODE_FILE,&size)<0)return 0;h=Bfile_OpenFile_OS(prefpath,WRITE,0);}
 if(h<0)return 0;
 n=Bfile_WriteFile_OS(h,d,sizeof(d));Bfile_CloseFile_OS(h);return n>=0;
}
static void unlock_gallery(uint32_t position){
 unsigned i,changed=0;for(i=0;i<sizeof(gallery_unlock_frame)/sizeof(gallery_unlock_frame[0]);i++)
  if(gallery_unlock_frame[i]==position && !(gallery_bits[i/32]&(1u<<(i%32)))){gallery_bits[i/32]|=1u<<(i%32);changed=1;}
 if(changed&&!write_preferences())message("GALLERY SAVE FAILED","Check available storage.");
}
/* Reuse the transition buffer while navigating menus. Invalidate on both
   transition and inspector writes. Direct reads work without secondary VRAM. */
static int packed_menu(int index){
 int cache;
 if(!ui)return 0;
 cache=back_buffer_ok()&&secondary!=vram;
 if(!cache||cached_menu!=index){
  cached_menu=-1;
  if(!rencas_read_menu(index,cache?secondary:vram)){
   message("MENU DATA ERROR","Reconvert RNCIMG.DAT.");
   return 0;
  }
  if(cache)cached_menu=index;
 }
 if(cache)memcpy(vram,secondary,sizeof(menu_native));
 return 1;
}
static void game_menu_background(void){
 unsigned i,p=0;cached_cursor=0xffffffffu;int n;
 if(packed_menu(1))return;
 rect(0,0,W,H,0);
 for(i=0;i+1<sizeof(game_menu_image)&&p<W*H;i+=2){n=game_menu_image[i];while(n--&&p<W*H)vram[p++]=game_menu_palette[game_menu_image[i+1]];}
}
static void preview_line(int x,int y,const char *value,uint16_t color){
 const unsigned char *p=(const unsigned char *)value;int drawn=0;
 while(*p&&drawn<24){uint16_t c;
  if(*p=='{'){const unsigned char *q=p+1;while(*q&&*q!='}')q++;if(*q){p=q+1;continue;}}
  if(*p=='['&&p[1]=='['){c='[';p+=2;}else c=utf8(&p);
  if(c=='\n')c=' ';
  glyph(x+drawn*8,y,c,color);drawn++;
 }
}
static int confirm(int deleting){
 int key;game_menu_background();rect(93,65,273,89,0);frame(93,65,273,89,0xbdf7);
 label(106,78,deleting?"DELETE THIS SAVE?":"REPLACE THIS SAVE?",0xffff);label(106,110,"EXE YES  /  EXIT NO",0xde0f);Bdisp_PutDisp_DD();
 for(;;){key=menu_key(0);if(key==KEY_CTRL_EXE)return 1;if(key==KEY_CTRL_EXIT)return 0;}
}
/* Return 1 only when a slot was loaded. */
static int slots(int writing){
 int selected=0,key,i,nslots=writing?9:11;uint32_t data[4];char name[]="SLOT 1",page_label[]="PAGE 1/4";static char preview[2048];RencasFrame f;
 for(;;){int first=(selected/3)*3;
  game_menu_background();label(12,45,writing?"SAVE":"LOAD",0xffff);page_label[5]='1'+selected/3;page_label[7]=writing?'3':'4';label(12,70,page_label,0xbdf7);label(12,173,"EXIT",0x9cf3);
  for(i=first;i<first+3&&i<nslots;i++){
   int y=42+(i-first)*47, slot=i<3?i:i<9?i+1:i==9?3:10,valid=read_slot(slot,data);uint16_t border=i==selected?0xde0f:0x7bef;
   rect(96,y,276,39,0x0000);frame(96,y,276,39,border);name[5]='1'+i;
   label(106,y+1,i==9?"AUTOSAVE":i==10?"QUICK SAVE":name,i==selected?0xde0f:0xbdf7);
   if(valid==1 && rencas_read_frame(data[1],&f,preview,sizeof(preview))>=0)preview_line(106,y+18,preview,0xffff);
   else label(106,y+18,valid<0?"UNREADABLE":"EMPTY",0x7bef);
   if(valid==1)display_thumbnail(slot,318,y+6);
  }
  label(100,190,"ARROWS PAGE  EXE OPEN  F6 DELETE",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return 0;
  if(key==KEY_CTRL_UP)selected=selected?selected-1:nslots-1;
  if(key==KEY_CTRL_DOWN)selected=selected+1==nslots?0:selected+1;
  if(key==KEY_CTRL_LEFT)selected=selected>=3?selected-3:0;
  if(key==KEY_CTRL_RIGHT)selected=selected+3<nslots?selected+3:nslots-1;
  if(key==KEY_CTRL_F6){int slot=selected<3?selected:selected<9?selected+1:selected==9?3:10;
   if(read_slot(slot,data)==1&&confirm(1)){savepath[13]=slot_character(slot);thumbpath[13]=slot_character(slot);
    if(Bfile_DeleteEntry(savepath)<0)message("DELETE FAILED","Check storage.");else Bfile_DeleteEntry(thumbpath);
   }release_held_key();continue;
  }
  if(key==KEY_CTRL_EXE){int slot=selected<3?selected:selected<9?selected+1:selected==9?3:10;
   if(writing){if(read_slot(slot,data)!=0&&!confirm(0))continue;if(!save_slot(slot))message("SAVE FAILED","Check available storage.");else message("GAME SAVED","Progress saved.");return 0;}
   if(load_slot(slot))return 1;
   message("EMPTY OR INVALID SLOT","Choose a valid save.");
  }
 }
}
static void menu_image_draw(void){if(!packed_menu(0))memcpy(vram,menu_native,sizeof(menu_native));}
static void help_screen(void){
 int key;game_menu_background();label(12,45,"CONTROLS",0xffff);
 rect(96,28,276,150,0);frame(96,28,276,150,0x7bef);
 label(106,34,"EXE/RIGHT  ADVANCE",0xffff);
 label(106,56,"LEFT       GO BACK",0xffff);
 label(106,78,"F1 SAVE    F2 LOAD",0xffff);
 label(106,100,"F3 DEBUG   F4 HISTORY",0xffff);
 label(106,122,"F5 AUTO    F6 SKIP",0xffff);
 label(106,144,"OPTN QUICK SAVE  ALPHA LOAD",0xffff);
 label(106,144,"EXIT       GAME MENU",0xffff);
 label(100,190,"EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();
 do{key=menu_key(0);}while(key!=KEY_CTRL_EXIT && key!=KEY_CTRL_EXE);
}
static char *append_number(char *out,unsigned value){
 char digits[10];unsigned n=0;do{digits[n++]='0'+value%10;value/=10;}while(value);
 while(n)*out++=digits[--n];
 *out=0;return out;
}
static const char *asset_basename(const char *path){const char *name=path;while(*path){if(*path=='/')name=path+1;path++;}return name;}
static void asset_metadata(char *out,unsigned position){
 const BrowserAsset *a=&browser_assets[position];char *p=out;
 p=append_number(p,a->source_w);*p++='x';p=append_number(p,a->source_h);*p++=' ';*p++=' ';
 p=append_number(p,position+1);*p++='/';p=append_number(p,BROWSER_ASSET_COUNT);*p=0;
}
static unsigned asset_alpha_sort;
static const char *const image_filters[]={"ALL", "BACKGROUNDS", "SPRITES", "CG", "GUI", "LOGOS", "OTHER"};
static int asset_category(const char *p){
 if(strstr(p,"images/bgs/"))return 1;
 if(strstr(p,"images/sprites/"))return 2;
 if(strstr(p,"images/cg/")||strstr(p,"images/cgs/"))return 3;
 if(strstr(p,"gui/"))return 4;
 if(strstr(p,"logo"))return 5;
 return 6;
}
static unsigned asset_filtered_count(int filter){unsigned i,n=0;for(i=0;i<BROWSER_ASSET_COUNT;i++)if(!filter||asset_category(browser_assets[i].path)==filter)n++;return n;}
static unsigned asset_filtered_at(int filter,unsigned position){unsigned i;for(i=0;i<BROWSER_ASSET_COUNT;i++){unsigned index=asset_alpha_sort?browser_alpha_order[i]:i;if(!filter||asset_category(browser_assets[index].path)==filter){if(!position)return index;position--;}}return 0;}
static void asset_preview(unsigned *selected,int filter){
 int key,show_info=1,zoom=0,pan_x=0,pan_y=0;unsigned count=asset_filtered_count(filter);
 for(;;){int x,y,rc;char info[48];unsigned position=asset_filtered_at(filter,*selected);const BrowserAsset *a=&browser_assets[position];
  for(y=0;y<H;y+=16)for(x=0;x<W;x+=16)rect(x,y,16,16,((x/16+y/16)&1)?0x528a:0x7bef);
  if(zoom)rc=rencas_draw_asset_zoom(a->id,vram,(W-(int)a->w*2)/2+pan_x,(H-(int)a->h*2)/2+pan_y);
  else rc=rencas_draw_asset_fitted(a->id,vram);
  if(rc<0){message("IMAGE UNAVAILABLE","Check RNCIMG.DAT.");return;}
  if(show_info){rect(0,0,W,17,0);label(4,1,a->path,0xffff);
   rect(0,184,W,32,0);asset_metadata(info,position);label(4,185,info,0xde0f);
   label(4,201,zoom?"ARROWS PAN  F1/F2 IMAGE  F4 ZOOM":"LEFT/RIGHT IMAGE  F4 ZOOM  EXE INFO",0xffff);}
  Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_EXE)show_info=!show_info;
  if(key==KEY_CTRL_F4){zoom=!zoom;pan_x=pan_y=0;}
  if(key==KEY_CTRL_F1||(!zoom&&key==KEY_CTRL_LEFT)){*selected=*selected?*selected-1:count-1;pan_x=pan_y=0;}
  if(key==KEY_CTRL_F2||(!zoom&&key==KEY_CTRL_RIGHT)){*selected=*selected+1==count?0:*selected+1;pan_x=pan_y=0;}
  if(zoom){if(key==KEY_CTRL_LEFT)pan_x+=20;if(key==KEY_CTRL_RIGHT)pan_x-=20;if(key==KEY_CTRL_UP)pan_y+=20;if(key==KEY_CTRL_DOWN)pan_y-=20;
   if(pan_x>W/2)pan_x=W/2;if(pan_x<-((int)a->w*2))pan_x=-((int)a->w*2);
   if(pan_y>H/2)pan_y=H/2;if(pan_y<-((int)a->h*2))pan_y=-((int)a->h*2);}
 }
}
static void asset_browser(void){
 unsigned selected=0;int key,filter=0,grid=0;for(;;){unsigned first,i,count=asset_filtered_count(filter);char info[48];
  game_menu_background();label(12,30,"IMAGES",0xffff);label(12,52,"F3 FILTER",0xbdf7);
  rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);label(104,16,image_filters[filter],0xffff);label(276,16,asset_alpha_sort?"A-Z":"SIZE",0xbdf7);
  if(!grid){first=(selected/6)*6;
   for(i=0;i<6&&first+i<count;i++){unsigned n=first+i,index=asset_filtered_at(filter,n);int y=38+i*20;
    if(n==selected)label(102,y,">",0xde0f);label(114,y,asset_basename(browser_assets[index].path),n==selected?0xde0f:0xffff);}
  }else{first=(selected/9)*9;
   for(i=0;i<9&&first+i<count;i++){unsigned n=first+i,index=asset_filtered_at(filter,n);int x=102+(i%3)*90,y=36+(i/3)*40;
    rect(x,y,86,37,0x2945);rencas_draw_asset_rect(browser_assets[index].id,vram,x+1,y+1,84,35);frame(x,y,86,37,n==selected?0xde0f:0x7bef);}
  }
  if(count){asset_metadata(info,asset_filtered_at(filter,selected));label(104,163,info,0xbdf7);}else label(104,80,"NO IMAGES",0xbdf7);
  label(98,190,"F2 GRID F3 FILTER F5 SORT EXE VIEW",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_F2)grid=!grid;
  if(key==KEY_CTRL_F5){asset_alpha_sort=!asset_alpha_sort;selected=0;}
  if(key==KEY_CTRL_F3){filter=(filter+1)%7;selected=0;continue;}
  if(!count)continue;
  if(key==KEY_CTRL_UP)selected=selected?selected-1:count-1;
  if(key==KEY_CTRL_DOWN)selected=selected+1==count?0:selected+1;
  if(key==KEY_CTRL_LEFT)selected=selected>=(grid?3u:6u)?selected-(grid?3u:6u):0;
  if(key==KEY_CTRL_RIGHT)selected=selected+(grid?3u:6u)<count?selected+(grid?3u:6u):count-1;
  if(key==KEY_CTRL_EXE)asset_preview(&selected,filter);
 }
}
static void inspector_menu(void);
static void gallery_screen(int unrestricted);
/* Debug navigation only changes the current in-memory position. It does not
   overwrite a save or fabricate persistent gallery unlocks. */
static int debug_select(const char *heading,int count,const char *const *labels,int *position){
 int selected=*position,key,i,first;if(selected<0||selected>=count)selected=0;for(;;){
  game_menu_background();label(12,30,"DEBUG",0xffff);label(12,52,"F3",0xbdf7);
  rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);label(104,16,heading,0xffff);
  first=(selected/6)*6;
  for(i=0;i<6 && first+i<count;i++){
   int row=first+i,y=38+i*22;if(row==selected)label(102,y,">",0xde0f);
   label(114,y,labels[row],row==selected?0xde0f:0xffff);
  }
  label(98,190,"UP/DOWN  EXE OPEN  EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return -1;
  if(key==KEY_CTRL_UP)selected=selected?selected-1:count-1;
  if(key==KEY_CTRL_DOWN)selected=selected+1==count?0:selected+1;
  if(key==KEY_CTRL_EXE){*position=selected;return selected;}
 }
}
static int debug_screen(void){
 const char *labels[16];static const char *point_names[]={"START","25%","50%","75%","END"};
 unsigned chapter_count=sizeof(debug_chapters)/sizeof(debug_chapters[0]),effect_count=sizeof(debug_effects)/sizeof(debug_effects[0]);
 int i,group,point,group_position=0,effect_position=0,chapter_positions[16]={0};uint32_t target;int timeline;
 for(;;){
  for(i=0;i<(int)chapter_count;i++)labels[i]=debug_chapters[i].name;
  labels[chapter_count]="GALLERY ALL";labels[chapter_count+1]="INSPECTOR";labels[chapter_count+2]="VISUAL EFFECTS";labels[chapter_count+3]="ALL IMAGES";
  group=debug_select("SELECT EPISODE",chapter_count+4,labels,&group_position);if(group<0)return 0;
  if(group==(int)chapter_count+3){asset_browser();continue;}
  if(group==(int)chapter_count){gallery_screen(1);continue;}
  if(group==(int)chapter_count+1){inspector_menu();continue;}
  if(group==(int)chapter_count+2){
   for(i=0;i<(int)effect_count;i++)labels[i]=debug_effects[i].name;
   point=debug_select("VISUAL EFFECTS",effect_count,labels,&effect_position);if(point<0)continue;
   target=debug_effects[point].frame;timeline=1;
  }else{
   point=debug_select(debug_chapters[group].name,5,point_names,&chapter_positions[group]);if(point<0)continue;
   target=debug_chapters[group].point[point];timeline=0;
  }
  if(target>=COUNT){message("INVALID DEBUG POINT","Rebuild debug destinations.");return 0;}
  /* Effects checkpoints replay the transition leading into the target. */
  if(timeline&&target>0){cursor=target-1;page=0;if(prepare(cursor)){typing_scan=nglyphs;render();}}
  cursor=target;page=0;reveal_cursor=0xffffffffu;
  if(!prepare(cursor)){message("MISSING STORY DATA","Check RNCFRM.DAT.");return 0;}
  debug_play_timeline=timeline;return 1;
 }
}
static int gallery_unlocked(unsigned i){return (gallery_bits[i/32]&(1u<<(i%32)))!=0;}
static void gallery_view(unsigned group,int unrestricted){
 const GalleryGroup *g=&gallery_groups[group];int key,selected=0,i,first=-1;
 if(!unrestricted&&((gallery_bits[0]&g->all_low)!=g->all_low || (gallery_bits[1]&g->all_high)!=g->all_high))return;
 for(i=0;i<g->count;i++)if(unrestricted||gallery_unlocked(gallery_images[g->first+i].flag)){first=i;break;}
 if(first<0)return;
 selected=first;release_held_key();
 for(;;){
  rect(0,0,W,H,0);if(rencas_draw_asset(gallery_images[g->first+selected].asset,vram,-1000,-1000)<0){message("IMAGE UNAVAILABLE","Check RNCIMG.DAT.");return;}
  rect(0,196,W,20,0);label(8,199,"LEFT/RIGHT IMAGE    EXIT BACK",0xffff);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_LEFT||key==KEY_CTRL_RIGHT){int step=key==KEY_CTRL_LEFT?-1:1;for(i=0;i<g->count;i++){selected+=step;if(selected<0)selected=g->count-1;if(selected>=g->count)selected=0;if(unrestricted||gallery_unlocked(gallery_images[g->first+selected].flag))break;}}
 }
}
static void gallery_screen(int unrestricted){
 int key,selected=0,i;for(;;){rect(0,0,W,H,0);
  if(rencas_draw_asset(GALLERY_BACKGROUND,vram,0,0)<0)game_menu_background();
  for(i=0;i<12;i++){const GalleryGroup *g=&gallery_groups[i];int x=16+(i%4)*91,y=27+(i/4)*54,j,open=0;
   if(unrestricted||((gallery_bits[0]&g->all_low)==g->all_low&&(gallery_bits[1]&g->all_high)==g->all_high))
    for(j=0;j<g->count;j++)if(unrestricted||gallery_unlocked(gallery_images[g->first+j].flag))open=1;
   if(rencas_draw_asset(open?g->thumbnail:GALLERY_LOCKED,vram,x,y)<0){rect(x,y,78,44,0);label(x+5,y+15,open?g->name:"LOCKED",0xffff);}
   if(!open){rect(x+12,y+15,54,14,0);label(x+15,y+15,"LOCKED",0xbdf7);}
   frame(x-2,y-2,82,48,i==selected?0xde0f:0x7bef);
  }
  rect(0,196,W,20,0);label(8,199,"ARROWS SELECT  EXE OPEN  EXIT BACK",0xffff);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_UP)selected=(selected+8)%12;
  if(key==KEY_CTRL_DOWN)selected=(selected+4)%12;
  if(key==KEY_CTRL_LEFT)selected=(selected+11)%12;
  if(key==KEY_CTRL_RIGHT)selected=(selected+1)%12;
  if(key==KEY_CTRL_EXE)gallery_view(selected,unrestricted);
 }
}
static void settings_screen(void){
 static const char *speeds[]={"INSTANT","NORMAL","SLOW","25%","50%","75%","100%","150%","200%"};
 static const char *transitions[]={"100%","50%","150%","200%"};
 static const char *autos[]={"50%","75%","100%","150%","200%"};
 int key,selected=0;unsigned original_size=small_text,original_scroll=nvl_scroll;for(;;){game_menu_background();label(12,45,"SETTINGS",0xffff);rect(96,32,276,146,0);frame(96,32,276,146,0x7bef);
  label(106,39,selected==0?"> SNOW EFFECTS":"  SNOW EFFECTS",selected==0?0xde0f:0xffff);label(278,39,snow_enabled?"ON":"OFF",0xffff);
  label(106,56,selected==1?"> TRANSITIONS":"  TRANSITIONS",selected==1?0xde0f:0xffff);label(278,56,transitions_enabled?transitions[transition_rate]:"OFF",0xffff);
  label(106,73,selected==2?"> TEXT SPEED":"  TEXT SPEED",selected==2?0xde0f:0xffff);label(260,73,speeds[text_speed],0xffff);
  label(106,90,selected==3?"> TEXT SIZE":"  TEXT SIZE",selected==3?0xde0f:0xffff);label(260,90,small_text?"SMALL":"LARGE",0xffff);
  label(106,107,selected==4?"> NVL DISPLAY":"  NVL DISPLAY",selected==4?0xde0f:0xffff);label(260,107,nvl_scroll?"SCROLL":"PAGES",0xffff);
  label(106,124,selected==5?"> LIMIT WAITS":"  LIMIT WAITS",selected==5?0xde0f:0xffff);label(260,124,limit_waits?"3 SEC":"OFF",0xffff);
  label(106,141,selected==6?"> AUTO DELAY":"  AUTO DELAY",selected==6?0xde0f:0xffff);label(260,141,autos[auto_delay],0xffff);
  label(106,158,selected==7?"> SKIP MODE":"  SKIP MODE",selected==7?0xde0f:0xffff);label(260,158,skip_read_only?"READ":"ALL",0xffff);
  label(100,190,"ARROWS / EXE CHANGE  EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT){if((original_size!=small_text||original_scroll!=nvl_scroll)&&cursor<COUNT){page=0;reveal_cursor=0xffffffffu;prepare(cursor);}return;}
  if(key==KEY_CTRL_UP)selected=(selected+7)%8;
  if(key==KEY_CTRL_DOWN)selected=(selected+1)%8;
  if(key==KEY_CTRL_LEFT||key==KEY_CTRL_RIGHT||key==KEY_CTRL_EXE){
   if(selected==0)snow_enabled=!snow_enabled;
   else if(selected==1){unsigned step=!transitions_enabled?0:transition_rate==1?1:transition_rate==0?2:transition_rate==2?3:4;
    step=(step+(key==KEY_CTRL_LEFT?4:1))%5;transitions_enabled=step!=0;transition_rate=step==1?1:step==3?2:step==4?3:0;
   }else if(selected==2)text_speed=(text_speed+(key==KEY_CTRL_LEFT?8:1))%9;else if(selected==3)small_text=!small_text;else if(selected==4)nvl_scroll=!nvl_scroll;else if(selected==5)limit_waits=!limit_waits;else if(selected==6)auto_delay=(auto_delay+(key==KEY_CTRL_LEFT?4:1))%5;else skip_read_only=!skip_read_only;
   if(!write_preferences())message("SETTINGS SAVE FAILED","Check available storage.");
  }
 }
}
static void credits_screen(void){
 int key,p=0;static const char *lines[][7]={{"STORY, ART, GAME:","FERRY (NOPANAMAMAN)","VOICE: VOROBUSHEK","BETA TESTING, PROOFREADING:","ADA ADORABBBIT, CHIVES5000,","DRIPMC, VOROBUSHEK,","SOME GUY TM"},{"ROYALTY-FREE MUSIC:","ABSTRACTION, KIRK OSAMAYO,","OLEG MAZUR, JULIA FELIX,","WELC0MEI0","INTRO: SCENE","CREDITS: JAY VARTON",""}};
 for(;;){int i;game_menu_background();label(12,45,"CREDITS",0xffff);rect(96,35,276,145,0);frame(96,35,276,145,0x7bef);
  for(i=0;i<7;i++)label(106,41+i*19,lines[p][i],i==0?0xde0f:0xffff);
  label(98,190,"LEFT/RIGHT PAGE   EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_LEFT||key==KEY_CTRL_RIGHT||key==KEY_CTRL_EXE)p=1-p;
 }
}
static void about_screen(void){
 int key;game_menu_background();label(12,45,"ABOUT",0xffff);rect(96,35,276,145,0);frame(96,35,276,145,0x7bef);
 label(106,43,"RENCAS",0xde0f);
 label(106,66,"A VISUAL NOVEL PLAYER FOR",0xffff);
 label(106,84,"THE CASIO FX-CG50.",0xffff);
 label(106,108,"THIS BUILD PLAYS Z.A.T.O.",0xffff);
 label(106,126,"FROM LOCAL GAME FILES.",0xffff);
 label(106,150,"UNOFFICIAL DEVELOPMENT BUILD.",0xbdf7);
 label(100,190,"EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();
 do{key=menu_key(0);}while(key!=KEY_CTRL_EXIT && key!=KEY_CTRL_EXE);
}
static int choose_menu(const char *section,const char *heading,int count,const char *const *labels,int *position){
 int selected=*position,key,i,first;if(selected<0||selected>=count)selected=0;
 for(;;){game_menu_background();label(12,30,section,0xffff);
  rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);label(104,16,heading,0xffff);
  first=(selected/6)*6;
  for(i=0;i<6&&first+i<count;i++){int n=first+i,y=38+i*22;
   if(n==selected)label(102,y,">",0xde0f);
   label(114,y,labels[n],n==selected?0xde0f:0xffff);
  }
  label(98,190,"ARROWS  EXE OPEN  EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return -1;
  if(key==KEY_CTRL_UP)selected=selected?selected-1:count-1;
  if(key==KEY_CTRL_DOWN)selected=selected+1==count?0:selected+1;
  if(key==KEY_CTRL_LEFT)selected=selected>=6?selected-6:0;
  if(key==KEY_CTRL_RIGHT)selected=selected+6<count?selected+6:count-1;
  if(key==KEY_CTRL_EXE){*position=selected;return selected;}
 }
}
static int scene_landmarks(unsigned group){
 const LandmarkGroup *g=&landmark_groups[group];int selected=0,key,i,first;
 for(;;){game_menu_background();label(12,30,"SCENES",0xffff);
  rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);label(104,16,g->label,0xffff);
  first=(selected/6)*6;
  for(i=0;i<6&&first+i<(int)g->count;i++){int n=first+i,y=38+i*22;
   if(n==selected)label(102,y,">",0xde0f);
   label(114,y,landmarks[g->first+n].label,n==selected?0xde0f:0xffff);
  }
  label(98,190,"ARROWS  EXE JUMP  EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return 0;
  if(key==KEY_CTRL_UP)selected=selected?selected-1:g->count-1;
  if(key==KEY_CTRL_DOWN)selected=selected+1==(int)g->count?0:selected+1;
  if(key==KEY_CTRL_LEFT)selected=selected>=6?selected-6:0;
  if(key==KEY_CTRL_RIGHT)selected=selected+6<(int)g->count?selected+6:g->count-1;
  if(key==KEY_CTRL_EXE){uint32_t target=landmarks[g->first+selected].frame;
   if(target>=COUNT)return 0;cursor=target;page=0;reveal_cursor=0xffffffffu;
   if(!prepare(cursor)){message("MISSING STORY DATA","Check RNCFRM.DAT.");return 0;}
   return 1;
  }
 }
}
static int scene_jump(void){
 const char *labels[LANDMARK_GROUP_COUNT];int i,group,position=0;
 for(i=0;i<(int)LANDMARK_GROUP_COUNT;i++)labels[i]=landmark_groups[i].label;
 for(;;){group=choose_menu("SCENES","CHOOSE EPISODE",LANDMARK_GROUP_COUNT,labels,&position);
  if(group<0)return 0;
  if(scene_landmarks((unsigned)group))return 1;
 }
}
static unsigned history_word(const unsigned char *p){
 unsigned n=0;
 while(*p&&*p!=' '&&*p!='\n'&&*p!='\r'){
  if(*p=='{'){const unsigned char *q=p+1;while(*q&&*q!='}')q++;if(*q){p=q+1;continue;}}
  if(*p=='['&&p[1]=='[')p+=2;else (void)utf8(&p);
  n++;
 }
 return n;
}
static int history_entry(uint32_t index,int y){
 RencasFrame f;const unsigned char *p;const char *name;int x=102,line=0;
 if(rencas_read_frame(index,&f,text,sizeof(text))<0||f.standalone)return 0;
 name=f.speaker<27?speakers[f.speaker]:"";
 if(f.speaker==1){uint32_t previous=index;RencasFrame old;
  while(previous>0){previous--;if(rencas_read_frame(previous,&old,text,sizeof(text))<0)break;
   if(old.speaker!=1){name=old.speaker<27?speakers[old.speaker]:"";break;}}
  if(rencas_read_frame(index,&f,text,sizeof(text))<0)return 0;
 }
 if(*name){small_glyph(x,y,'[',0xde0f);x+=4;while(*name){small_glyph(x,y,(unsigned char)*name++,0xde0f);x+=4;}small_glyph(x,y,']',0xde0f);x+=8;}
 p=(const unsigned char *)text;
 while(*p && line<3 && y+line*8<174){uint16_t ch;
  if(*p=='{'&&p[1]=='{'){p+=2;ch='{';}
  else if(*p=='{'){const unsigned char *q=p+1;while(*q&&*q!='}')q++;if(*q){p=q+1;continue;}ch=utf8(&p);}
  else if(*p=='['&&p[1]=='['){p+=2;ch='[';}
  else ch=utf8(&p);
  if(ch=='\n'||ch=='\r')ch=' ';
  if(ch==' '&&x>110&&x+(int)((history_word(p)+1)*4)>368){line++;x=110;if(line>=3||y+line*8>=174)break;continue;}
  if(x>=368){line++;x=110;if(line>=3||y+line*8>=174)break;}
  small_glyph(x,y+line*8,ch,0xffff);x+=4;
 }
 return line+1;
}
static void history_screen(void){
 int key;uint32_t top=cursor;
 for(;;){int y=30;uint32_t index=top;game_menu_background();label(12,30,"HISTORY",0xffff);
  rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);
  for(;;){int rows=history_entry(index,y);if(rows)y+=(rows*8)+4;
   if(index==0||y+8>=176)break;index--;}
  label(98,190,"UP/DOWN SCROLL  EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_UP && top>0)top--;
  if(key==KEY_CTRL_DOWN && top<cursor)top++;
 }
}
static void inspector_header(const char *title,unsigned index,unsigned total){
 char value[32],*p=value;rect(0,0,W,17,0);label(4,1,title,0xffff);
 p=append_number(p,index+1);*p++='/';p=append_number(p,total);*p=0;label(300,1,value,0xde0f);
}
static void inspector_footer(const char *instructions){rect(0,199,W,17,0);label(4,200,instructions,0xbdf7);}
static void inspector_scenes(void){
 uint32_t count,frames,selected=0;int key,n;
 if(rencas_totals(&count,&frames)<0||!count){message("SCENES UNAVAILABLE","Check RNCFRM.DAT.");return;}
 for(;;){n=rencas_read_scene(selected,scene,sizeof(scene));vram=primary;
  if(n<0||!draw_scene_data(scene,n,0)){message("SCENE UNAVAILABLE","Check RNCFRM.DAT.");return;}
  inspector_header("SCENE STATE",selected,count);inspector_footer("ARROWS SELECT   EXIT BACK");Bdisp_PutDisp_DD();
  key=menu_key(particle_mode(scene,n));if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_UP||key==KEY_CTRL_LEFT)selected=selected?selected-1:count-1;
  if(key==KEY_CTRL_DOWN||key==KEY_CTRL_RIGHT)selected=selected+1==count?0:selected+1;
  if(key==KEY_CTRL_F1)selected=selected>=10?selected-10:0;
  if(key==KEY_CTRL_F2)selected=selected+10<count?selected+10:count-1;
 }
}
static int inspector_animation_frame(unsigned index,unsigned frame_index){
 rect(0,0,W,H,0);if(rencas_draw_asset_fitted(animations[index].frames[frame_index].asset,vram)<0)return 0;
 inspector_header(animation_names[index],index,ANIMATION_COUNT);
 inspector_footer("EXE PLAY  ARROWS SELECT  EXIT");Bdisp_PutDisp_DD();return 1;
}
static void inspector_play_animation(unsigned index){
 const Animation *anim=&animations[index];unsigned frame_index,first=1;release_held_key();
 do{for(frame_index=0;frame_index<anim->count;frame_index++){
   unsigned ms=((unsigned)anim->frames[frame_index].ticks*125u)>>4;int start;
   unsigned fade=((unsigned)anim->frames[frame_index].fade*125u)>>4;
   if(!first&&fade&&back_buffer_ok()){
    unsigned previous=0,i;int last;
    cached_menu=-1;vram=secondary;rect(0,0,W,H,0);
    if(rencas_draw_asset_fitted(anim->frames[frame_index].asset,vram)<0){vram=primary;return;}
    inspector_header(animation_names[index],index,ANIMATION_COUNT);
    inspector_footer("EXE PLAY  ARROWS SELECT  EXIT");vram=primary;start=last=RTC_GetTicks();
    for(;;){unsigned now=transition_elapsed(start),progress,delta,w;
     if(now>fade)now=fade;progress=transition_div(now*256u,fade);delta=progress-previous;
     w=previous<256?transition_div(delta*256u,256-previous):0;
     for(i=0;i<W*H;i++)primary[i]=mix_pixel(primary[i],secondary[i],w);
     Bdisp_PutDisp_DD();previous=progress;if(now>=fade)break;
     while(!RTC_Elapsed_ms(last,50)){if(key_pending()){release_held_key();return;}CMT_Delay_100micros(50);}
     last=RTC_GetTicks();
    }
   }
   if(!inspector_animation_frame(index,frame_index))return;
   first=0;
   start=RTC_GetTicks();while(!RTC_Elapsed_ms(start,(int)ms)){
    if(key_pending()){release_held_key();return;}CMT_Delay_100micros(50);
   }
  }}while(anim->loop);
}
static void inspector_animations(void){
 unsigned selected=0;int key;
 for(;;){if(!inspector_animation_frame(selected,0)){message("ANIMATION UNAVAILABLE","Check RNCIMG.DAT.");return;}
  key=menu_key(0);if(key==KEY_CTRL_EXIT)return;
  if(key==KEY_CTRL_UP||key==KEY_CTRL_LEFT)selected=selected?selected-1:ANIMATION_COUNT-1;
  if(key==KEY_CTRL_DOWN||key==KEY_CTRL_RIGHT)selected=selected+1==ANIMATION_COUNT?0:selected+1;
  if(key==KEY_CTRL_EXE)inspector_play_animation(selected);
 }
}
static void inspector_snow(void){
 const char *labels[sizeof(snow_previews)/sizeof(snow_previews[0])];int selected,key,i,position=0;
 for(i=0;i<(int)(sizeof(snow_previews)/sizeof(snow_previews[0]));i++)labels[i]=snow_previews[i].name;
 for(;;){selected=choose_menu("SNOW","PARTICLE PRESETS",sizeof(snow_previews)/sizeof(snow_previews[0]),labels,&position);
  if(selected<0)return;snow_preview_index=(unsigned)selected;
  rect(0,0,W,H,0);inspector_header(snow_previews[selected].name,selected,sizeof(snow_previews)/sizeof(snow_previews[0]));
  inspector_footer("ANY KEY BACK");Bdisp_PutDisp_DD();key=menu_key(257);(void)key;release_held_key();
 }
}
static void inspector_transitions(void){
 static const char *labels[]={"DISSOLVE","FADE","VERTICAL SHAKE","HORIZONTAL SHAKE","EASE","SLIDE IN LEFT","SLIDE IN RIGHT","SLIDE OUT LEFT","SLIDE OUT RIGHT","PAUSE"};
 int selected,n,position=0;RencasFrame f;unsigned saved_skip,saved_enabled,saved_rate;
 for(;;){selected=choose_menu("EFFECTS","TRANSITIONS",10,labels,&position);if(selected<0)return;
  release_held_key();vram=primary;
  if(rencas_read_frame(1473,&f,text,sizeof(text))<0||(n=rencas_read_scene(f.state,scene,sizeof(scene)))<0||!draw_scene_data(scene,n,0))return;
  Bdisp_PutDisp_DD();
  if(rencas_read_frame(2674,&f,text,sizeof(text))<0||(n=rencas_read_scene(f.state,timeline,sizeof(timeline)))<0)return;
  saved_skip=skip_mode;saved_enabled=transitions_enabled;saved_rate=transition_rate;skip_mode=0;transitions_enabled=1;transition_rate=0;
  if(!transition_scene(timeline,n,(unsigned)selected+1,800,0)){skip_mode=saved_skip;transitions_enabled=saved_enabled;transition_rate=saved_rate;return;}
  skip_mode=saved_skip;transitions_enabled=saved_enabled;transition_rate=saved_rate;
  inspector_footer("ANY KEY BACK");Bdisp_PutDisp_DD();animated_key(0);release_held_key();
 }
}
static void inspector_cards(void){
 uint32_t old_cursor=cursor,old_reveal_cursor=reveal_cursor;int old_page=page,old_reveal_page=reveal_page,key;
 unsigned old_scan=typing_scan,old_limit=typing_limit,old_rate=typing_rate,old_acc=typing_acc,old_wait=typing_wait,old_elapsed=typing_elapsed,old_blocked=typing_blocked,old_running=typing_running;
 unsigned selected=0;int show_info=1;
 for(;;){cursor=card_frames[selected];page=0;if(!prepare(cursor))break;typing_scan=nglyphs;typing_running=0;
  if(!render())break;if(show_info){inspector_header("TEXT CARD",selected,CARD_COUNT);inspector_footer("ARROWS CARD  EXE INFO  EXIT");}Bdisp_PutDisp_DD();
  key=menu_key(0);if(key==KEY_CTRL_EXIT)break;
  if(key==KEY_CTRL_EXE)show_info=!show_info;
  if(key==KEY_CTRL_LEFT||key==KEY_CTRL_UP)selected=selected?selected-1:CARD_COUNT-1;
  if(key==KEY_CTRL_RIGHT||key==KEY_CTRL_DOWN)selected=selected+1==CARD_COUNT?0:selected+1;
 }
 cursor=old_cursor;page=old_page;prepare(cursor);reveal_cursor=old_reveal_cursor;reveal_page=old_reveal_page;
 typing_scan=old_scan;typing_limit=old_limit;typing_rate=old_rate;typing_acc=old_acc;typing_wait=old_wait;typing_elapsed=old_elapsed;typing_blocked=old_blocked;typing_running=old_running;
}
static void inspector_audio(void){
 unsigned selected=0;int key;
 for(;;){unsigned i,first=(selected/6)*6;char info[32],*p;
  game_menu_background();label(12,30,"AUDIO",0xffff);rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);
  label(104,16,"CATALOGUE ONLY",0xffff);
  for(i=0;i<6&&first+i<AUDIO_COUNT;i++){unsigned n=first+i;int y=38+i*20;
   if(n==selected)label(102,y,">",0xde0f);label(114,y,audio_entries[n].file,n==selected?0xde0f:0xffff);}
  p=info;*p++=audio_entries[selected].channel;*p++=' ';*p++=' ';p=append_number(p,audio_entries[selected].plays);*p++=' ';*p++='P';*p++='L';*p++='A';*p++='Y';*p++='S';*p=0;
  label(104,163,info,0xbdf7);label(98,190,"ARROWS SELECT   EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();key=menu_key(0);
  if(key==KEY_CTRL_EXIT)return;if(key==KEY_CTRL_UP)selected=selected?selected-1:AUDIO_COUNT-1;
  if(key==KEY_CTRL_DOWN)selected=selected+1==AUDIO_COUNT?0:selected+1;
  if(key==KEY_CTRL_LEFT)selected=selected>=6?selected-6:0;
  if(key==KEY_CTRL_RIGHT)selected=selected+6<AUDIO_COUNT?selected+6:AUDIO_COUNT-1;
 }
}
static void inspector_info(void){
 uint32_t states=0,frames=0;int key;char line[48],*p;
 rencas_totals(&states,&frames);game_menu_background();label(12,30,"INFO",0xffff);
 rect(94,12,282,170,0);frame(94,12,282,170,0x7bef);
 p=line;memcpy(p,"STORY FRAMES ",13);p+=13;p=append_number(p,frames);*p=0;label(104,26,line,0xffff);
 p=line;memcpy(p,"SCENE STATES ",13);p+=13;p=append_number(p,states);*p=0;label(104,50,line,0xffff);
 p=line;memcpy(p,"IMAGES ",7);p+=7;p=append_number(p,BROWSER_ASSET_COUNT);*p=0;label(104,74,line,0xffff);
 p=line;memcpy(p,"ANIMATIONS ",11);p+=11;p=append_number(p,ANIMATION_COUNT);*p=0;label(104,98,line,0xffff);
 p=line;memcpy(p,"TEXT CARDS ",11);p+=11;p=append_number(p,CARD_COUNT);*p=0;label(104,122,line,0xffff);
 label(104,146,"AUDIO: CATALOGUE ONLY",0xbdf7);label(98,190,"EXIT BACK",0xbdf7);Bdisp_PutDisp_DD();
 do{key=menu_key(0);}while(key!=KEY_CTRL_EXIT&&key!=KEY_CTRL_EXE);
}
static void inspector_menu(void){
 static const char *items[]={"SCENES","ANIMATIONS","SNOW","TRANSITIONS","TEXT CARDS","AUDIO CUES","INFO"};int selected,position=0;
 for(;;){selected=choose_menu("INSPECT","CHOOSE VIEW",7,items,&position);if(selected<0)return;
  if(selected==0)inspector_scenes();else if(selected==1)inspector_animations();else if(selected==2)inspector_snow();
  else if(selected==3)inspector_transitions();else if(selected==4)inspector_cards();else if(selected==5)inspector_audio();else inspector_info();
  release_held_key();
 }
}
/* Returns 0 to resume, 1 after a jump/load, 2 to return to title. */
static int pause_menu(void){
 static const char *items[]={"RESUME","HISTORY","SAVE","LOAD","SCENES","GALLERY","IMAGES","INSPECTOR","SETTINGS","ABOUT","CREDITS","CONTROLS","DEBUG","TITLE"};
 int selected,position=0;debug_play_timeline=0;
 for(;;){selected=choose_menu("MENU","GAME MENU",14,items,&position);if(selected<0||selected==0)return 0;
  if(selected==1)history_screen();
  if(selected==2)slots(1);
  if(selected==3&&slots(0))return 1;
  if(selected==4&&scene_jump())return 1;
  if(selected==5)gallery_screen(0);
  if(selected==6)asset_browser();
  if(selected==7)inspector_menu();
  if(selected==8)settings_screen();
  if(selected==9)about_screen();
  if(selected==10)credits_screen();
  if(selected==11)help_screen();
  if(selected==12&&debug_screen())return 1;
  if(selected==13)return 2;
  release_held_key();
 }
}
static int menu(void){
 int selected=0,key,i;cached_cursor=0xffffffffu;
 static const char *items[]={"START","LOAD","SCENES","GALLERY","SETTINGS","ABOUT","CREDITS","CONTROLS","QUIT"};
 for(;;){menu_image_draw();for(i=0;i<9;i++){if(i==selected)label(5,52+i*16,">",0xde0f);label(15,52+i*16,items[i],i==selected?0xde0f:0xffff);}Bdisp_PutDisp_DD();key=menu_key(snow_enabled?8:0);
  if(key==KEY_CTRL_EXIT)return 0;
  if(key==KEY_CTRL_UP)selected=(selected+8)%9;
  if(key==KEY_CTRL_DOWN)selected=(selected+1)%9;
  if(key==KEY_CTRL_F3){if(debug_screen()){release_held_key();start_fresh=debug_play_timeline;return 1;}release_held_key();}
  if(key==KEY_CTRL_EXE){release_held_key();
   if(selected==0){cursor=0;page=0;start_fresh=1;if(prepare(cursor))return 1;message("MISSING STORY DATA","Install RNCFRM.DAT and RNCIMG.DAT.");}
   if(selected==1&&slots(0)){release_held_key();start_fresh=0;return 1;}
   if(selected==2&&scene_jump()){release_held_key();start_fresh=0;debug_play_timeline=0;return 1;}
   if(selected==3)gallery_screen(0);if(selected==4)settings_screen();if(selected==5)about_screen();if(selected==6)credits_screen();if(selected==7)help_screen();if(selected==8)return 0;release_held_key();
  }
 }
}
static void splash_screen(void){
 static const uint32_t images[]={3510794344u,2733023297u};unsigned i;
 for(i=0;i<2;i++){rect(0,0,W,H,0);if(rencas_draw_asset(images[i],vram,0,0)<0)return;Bdisp_PutDisp_DD();wait_ms(100,1);}
}
void main(void){
 int key, per;EnableStatusArea(3);Bdisp_EnableColor(1);primary=GetVRAMAddress();secondary=GetSecondaryVRAMAddress();vram=primary;
 int loaded=rencas_load_interface(&ui);
 if(loaded==1){
  normal_font=ui->normal;
  compact_font=ui->compact;
  scene_snow=ui->snow;
  title_snow=ui->title_snow;
 }else if(loaded<0){
  message("INTERFACE UNAVAILABLE",loaded==-2?"Low memory. Using basic menus.":"Reconvert RNCIMG.DAT.");
 }
 read_preferences();read_progress_init();splash_screen();
 while(menu()){
 autosave_begin();
 if(start_fresh){reveal_cursor=0xffffffffu;if(!play_timeline(cursor)){message("MISSING TIMING DATA","Install RNCTIM.DAT and try again.");continue;}}
 for(;;){
  snow_remove();snow_mode=0;
  if(reveal_cursor!=cursor||reveal_page!=page){reveal_cursor=cursor;reveal_page=page;typing_begin_page();}
  if(skip_mode&&skip_read_only&&!has_read(cursor))skip_mode=0;
  if(skip_mode){typing_scan=typing_limit;typing_running=typing_blocked=0;}
  if(!render()){message("CANNOT READ GAME DATA","Check RNCFRM.DAT and RNCIMG.DAT.");return;}
  per=(int)text_page_lines();
  {unsigned mode=(scene[0]||current.standalone||current.centered)?0:particle_mode(scene,read_current_scene());
   if(active_animation_mask||active_transform_mask)mode|=16;
   if(typing_running)mode|=32;
   if(auto_mode||skip_mode)mode|=64;
   if(typing_nowait&&(text_first_row()+(unsigned)per)>=rowcount)mode|=128;
   autosave_active=1;key=animated_key(mode);autosave_active=0;}
  if(key==KEY_CTRL_EXIT){int result;result=pause_menu();
   if(result==2){write_read_progress();auto_mode=skip_mode=0;break;}
   if(result==1&&debug_play_timeline&&!play_timeline(cursor)){message("TIMING DATA ERROR","Check RNCTIM.DAT.");return;}
   release_held_key();continue;
  }
  if(key==KEY_CTRL_OPTN){if(!save_slot(10))message("QUICK SAVE FAILED","Check available storage.");else message("QUICK SAVED","Press a key to continue.");release_held_key();continue;}
  if(key==KEY_CTRL_ALPHA){if(!load_slot(10))message("NO QUICK SAVE","Save first with OPTN.");release_held_key();continue;}
  if(key==KEY_CTRL_F1){slots(1);release_held_key();continue;}
  if(key==KEY_CTRL_F2){slots(0);release_held_key();continue;}
  if(key==KEY_CTRL_F3){if(debug_screen()&&debug_play_timeline&&!play_timeline(cursor)){message("TIMING DATA ERROR","Check RNCTIM.DAT.");return;}release_held_key();continue;}
  if(key==KEY_CTRL_F4){history_screen();release_held_key();continue;}
  if(key==KEY_CTRL_F5){auto_mode=!auto_mode;if(auto_mode)skip_mode=0;release_held_key();continue;}
  if(key==KEY_CTRL_F6){skip_mode=!skip_mode;if(skip_mode)auto_mode=0;release_held_key();continue;}
  if(key==KEY_CTRL_LEFT){if(page>0)page--;else if(cursor>0){cursor--;page=0;if(!prepare(cursor))return;}continue;}
  if(key==KEY_CTRL_EXE||key==KEY_CTRL_RIGHT){
   if(!(nvl_scroll&&current.nvl_start!=0xffffffff&&!current.centered&&!current.standalone)&&(unsigned)((page+1)*per)<rowcount){page++;continue;}
   mark_read(cursor);
   if(cursor+1>=COUNT){if(!play_timeline(COUNT))message("TIMING DATA ERROR","Check RNCTIM.DAT.");unlock_gallery(COUNT);write_read_progress();message("END OF STORY","Press a key to return.");break;}
   {uint32_t previous_nvl=current.nvl_start;cursor++;unlock_gallery(cursor);if(!prepare(cursor))return;
    if(current.nvl_start!=previous_nvl || (current.nvl_start==0xffffffff && current.speaker!=1))page=0;
    if(!play_timeline(cursor)){message("TIMING DATA ERROR","Check RNCTIM.DAT.");return;}}
  }
 }
 }
}
