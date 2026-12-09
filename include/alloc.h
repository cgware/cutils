#ifndef alloc_H
#define alloc_H

#include "allocator.h"

void *alloc_alloc_std(alloc_t *alloc, size_t size);
int alloc_realloc_std(alloc_t *alloc, void **ptr, size_t *old_size, size_t new_size);
void alloc_free_std(alloc_t *alloc, void *ptr, size_t size);

#define ALLOC_STD ((alloc_t){.alloc = alloc_alloc_std, .realloc = alloc_realloc_std, .free = alloc_free_std})

#endif
