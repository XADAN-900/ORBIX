#include "orbix.h"
#include "../third_party/fatfs/ff.h"
/* FAT12/16/32/exFAT okuma+yazma: FatFs uzerinden (kernel/ff_glue.c). Tek birim "0:". */
extern int ff_disk; static FATFS fs; static int fdisk=-1;
int fat_mount(int disk){ if(disk<0||disk>=disk_count()) return -1; if(fdisk>=0) f_unmount(""); ff_disk=disk; fdisk=-1; FRESULT r=f_mount(&fs,"",1); if(r!=FR_OK){ ff_disk=-1; return -(int)r-10; }
    fdisk=disk; const char *t=fs.fs_type==FS_FAT12?"FAT12":fs.fs_type==FS_FAT16?"FAT16":fs.fs_type==FS_FAT32?"FAT32":"exFAT";
    kprintf("[fat] mounted disk %d: %s, %u clusters of %u sectors\n",disk,t,(unsigned)(fs.n_fatent-2),(unsigned)fs.csize); return fs.fs_type; }
int fat_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)){ if(fdisk<0) return -1; DIR d; FILINFO fi; if(f_opendir(&d,path&&*path?path:"/")!=FR_OK) return -2;
    while(f_readdir(&d,&fi)==FR_OK&&fi.fname[0]) emit(fi.fname,(fi.fattrib&AM_DIR)!=0,(uint32_t)fi.fsize); f_closedir(&d); return 0; }
int fat_read(const char *path,uint8_t **buf,uint32_t *size){ if(fdisk<0) return -1; FIL f; if(f_open(&f,path,FA_READ)!=FR_OK) return -2; FSIZE_t sz=f_size(&f); if(sz>FS_MAXFILE){ f_close(&f); return -3; }
    uint8_t *m=kmalloc(sz?sz:1); if(!m){ f_close(&f); return -4; } UINT got=0; if(sz&&f_read(&f,m,(UINT)sz,&got)!=FR_OK){ kfree(m); f_close(&f); return -5; } f_close(&f); *buf=m; *size=got; return 0; }
int fat_write(const char *path,const void *data,uint32_t n){ if(fdisk<0) return -1; FIL f; if(f_open(&f,path,FA_WRITE|FA_CREATE_ALWAYS)!=FR_OK) return -2; UINT w=0; FRESULT r=n?f_write(&f,data,n,&w):FR_OK; FRESULT c=f_close(&f); return (r==FR_OK&&c==FR_OK&&w==n)?0:-3; }
int fat_mkdir(const char *path){ if(fdisk<0) return -1; return f_mkdir(path)==FR_OK?0:-2; }
int fat_rm(const char *path){ if(fdisk<0) return -1; return f_unlink(path)==FR_OK?0:-2; }
int fat_mounted_disk(void){ return fdisk; }
