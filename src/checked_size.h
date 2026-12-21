#ifndef CUTILS_CHECKED_SIZE_H
#define CUTILS_CHECKED_SIZE_H

#include <stddef.h>
#include <stdint.h>

static inline int size_mul_checked(size_t count, size_t size, size_t *bytes)
{
	if (size && count > SIZE_MAX / size) {
		return 1;
	}

	*bytes = count * size;
	return 0;
}

#endif
