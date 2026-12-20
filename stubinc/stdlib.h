/* freestanding stub for stb_image: the ORBIX kernel provides these */
#pragma once
#include <stddef.h>
void *kmalloc(size_t n); void kfree(void *p); void *krealloc(void *p,size_t n);
static inline int abs(int x){ return x<0?-x:x; }
