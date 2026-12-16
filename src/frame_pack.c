#include "frame_pack.h"
#include <fxcg/file.h>
#include <stdint.h>
static const unsigned short path[]={ '\\','\\','f','l','s','0','\\','R','N','C','F','R','M','.','D','A','T',0 };
static uint32_t u32(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static unsigned u16(const unsigned char *p){return ((unsigned)p[0]<<8)|p[1];}
static int read_record(uint32_t index,int frame,unsigned char *out,unsigned capacity){
 unsigned char h[20],entry[8];uint32_t states,frames,count,off,len;int file,size,result=-1;
 if(!out || !capacity)return -1;
 file=Bfile_OpenFile_OS(path,READ,0);if(file<0)return -1;
 size=Bfile_GetFileSize_OS(file);
 if(size<20||Bfile_ReadFile_OS(file,h,20,0)!=20||u32(h)!=0x524e4631||u32(h+4)!=1||u32(h+16)!=20)goto done;
 states=u32(h+8);frames=u32(h+12);if(states>(uint32_t)(size-20)/8)goto done;
 if(frames>(uint32_t)(size-20)/8-states)goto done;
 count=states+frames;if(index>=(frame?frames:states))goto done;
 if(frame)index+=states;
 if(Bfile_ReadFile_OS(file,entry,8,20+index*8)!=8)goto done;
 off=u32(entry);len=u32(entry+4);
 if(off<20+count*8 || off>(uint32_t)size || len>(uint32_t)size-off || len>capacity)goto done;
 if(Bfile_ReadFile_OS(file,out,len,off)!=(int)len)goto done;
 result=(int)len;
done:Bfile_CloseFile_OS(file);return result;
}
int rencas_read_scene(uint32_t index,unsigned char *data,unsigned capacity){return read_record(index,0,data,capacity);}
int rencas_totals(uint32_t *states,uint32_t *frames){
 unsigned char h[20];int file,size,result=-1;
 if(!states||!frames)return -1;
 file=Bfile_OpenFile_OS(path,READ,0);if(file<0)return -1;
 size=Bfile_GetFileSize_OS(file);
 if(size>=20&&Bfile_ReadFile_OS(file,h,20,0)==20&&u32(h)==0x524e4631&&u32(h+4)==1&&u32(h+16)==20){
  *states=u32(h+8);*frames=u32(h+12);result=0;
 }
 Bfile_CloseFile_OS(file);return result;
}
int rencas_read_frame(uint32_t index,RencasFrame *frame,char *text,unsigned capacity){
 /* Maximum line is checked at conversion; fixed buffer prevents large stack use. */
 static unsigned char buf[2048];int n;unsigned len;
 if(!frame||!text||!capacity)return -1;
 n=read_record(index,1,buf,sizeof(buf));if(n<16)return -1;
 len=u16(buf+12);if(len!=(unsigned)n-16 || len>=capacity || buf[14]>=27 || buf[15]>7)return -1;
 frame->state=u32(buf);frame->side=u32(buf+4);frame->nvl_start=u32(buf+8);frame->speaker=buf[14];frame->interact=buf[15]&1;frame->standalone=(buf[15]>>1)&1;frame->centered=(buf[15]>>2)&1;
 for(unsigned i=0;i<len;i++)text[i]=(char)buf[16+i];
 text[len]=0;return (int)len;
}
