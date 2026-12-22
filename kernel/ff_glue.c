/* FatFs R0.16 (ChaN, BSD-benzeri lisans) - FAT12/16/32 + exFAT, okuma/yazma, LFN. Disk glue: ORBIX disk katmani. */
#include "orbix.h"
#undef FALSE
#undef TRUE
#include "../third_party/fatfs/ff.c"
#include "../third_party/fatfs/ffunicode.c"
#include "../third_party/fatfs/diskio.h"
int ff_disk=-1;
DSTATUS disk_status(BYTE p){ return ff_disk<0?STA_NOINIT:0; }
DSTATUS disk_initialize(BYTE p){ return ff_disk<0?STA_NOINIT:0; }
DRESULT disk_read(BYTE p,BYTE *buf,LBA_t sec,UINT n){ while(n){ UINT c=n>128?128:n; if(odisk_read(ff_disk,sec,c,buf)) return RES_ERROR; sec+=c; n-=c; buf+=c*512; } return RES_OK; }
DRESULT disk_write(BYTE p,const BYTE *buf,LBA_t sec,UINT n){ while(n){ UINT c=n>128?128:n; if(odisk_write(ff_disk,sec,c,buf)) return RES_ERROR; sec+=c; n-=c; buf+=c*512; } return RES_OK; }
DRESULT disk_ioctl(BYTE p,BYTE cmd,void *buf){ const disk_t *d=disk_get(ff_disk); if(!d) return RES_NOTRDY;
    switch(cmd){ case CTRL_SYNC: return RES_OK; case GET_SECTOR_COUNT: *(LBA_t*)buf=d->sectors; return RES_OK; case GET_BLOCK_SIZE: *(DWORD*)buf=1; return RES_OK; case GET_SECTOR_SIZE: *(WORD*)buf=512; return RES_OK; } return RES_PARERR; }
DWORD get_fattime(void){ int y,mo,d,h,mi,s; rtc_get(&y,&mo,&d,&h,&mi,&s); if(y<1980) y=1980; return ((DWORD)(y-1980)<<25)|((DWORD)mo<<21)|((DWORD)d<<16)|((DWORD)h<<11)|((DWORD)mi<<5)|((DWORD)s>>1); }
