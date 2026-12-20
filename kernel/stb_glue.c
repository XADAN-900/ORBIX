/* stb_image (public domain, Sean Barrett) -> PNG/JPEG/BMP/GIF/TGA/PSD/PIC/PNM decoder for ORBIX. Kernel heap, no stdio, no floats/HDR. */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_PSD
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_GIF
#define STBI_ASSERT(x) ((void)0)
#define STBI_MALLOC(sz) kmalloc(sz)
#define STBI_REALLOC(p,sz) krealloc(p,sz)
#define STBI_FREE(p) kfree(p)
#include "../third_party/stb/stb_image.h"
uint8_t *orb_decode_image(const uint8_t *d,int n,int *w,int *h){ int c; return stbi_load_from_memory(d,n,w,h,&c,3); }
const char *orb_decode_error(void){ return stbi_failure_reason(); }
