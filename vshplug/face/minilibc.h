#ifndef PRISM_FACE_MINILIBC_H
#define PRISM_FACE_MINILIBC_H
#include <stddef.h>
/* malloc / calloc / free work inside this one block (the memory the face borrowed); (0, 0) forgets it all */
void face_heap_set(void *base, size_t size);
size_t face_heap_used(void);
#endif
