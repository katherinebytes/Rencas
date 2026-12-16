#include "timeline_pack.h"
#include <fxcg/file.h>
#include <stdint.h>
static const unsigned short path[]={ '\\','\\','f','l','s','0','\\','R','N','C','T','I','M','.','D','A','T',0 };
static uint32_t u32(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
int rencas_read_timeline(uint32_t index,unsigned char *data,unsigned capacity){
 unsigned char h[12],e[8];uint32_t count,off,len;int file,size,result=-1;
 if(!data||!capacity)return -1;
 file=Bfile_OpenFile_OS(path,READ,0);if(file<0)return -1;
 size=Bfile_GetFileSize_OS(file);
 if(size<12||Bfile_ReadFile_OS(file,h,12,0)!=12||u32(h)!=0x524e4c31||u32(h+4)!=1)goto done;
 count=u32(h+8);if(count>(uint32_t)(size-12)/8||index>=count)goto done;
 if(Bfile_ReadFile_OS(file,e,8,12+index*8)!=8)goto done;
 off=u32(e);len=u32(e+4);
 if(off<12+count*8||off>(uint32_t)size||len>(uint32_t)size-off||len>capacity)goto done;
 if(Bfile_ReadFile_OS(file,data,len,off)!=(int)len)goto done;
 result=(int)len;
done:Bfile_CloseFile_OS(file);return result;
}
