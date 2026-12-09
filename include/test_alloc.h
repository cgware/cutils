#ifndef TEST_ALLOC_H
#define TEST_ALLOC_H

#include "alloc.h"

typedef union test_alloc_slot_u test_alloc_slot_t;
union test_alloc_slot_u {
	struct {
		test_alloc_slot_t *next;
		size_t size;
		size_t reserved;
	} block;
	long double real;
	long long integer;
};

#define TEST_ALLOC_SLOTS(bytes) ((bytes) / sizeof(test_alloc_slot_t) + ((bytes) % sizeof(test_alloc_slot_t) != 0))

typedef struct {
	alloc_t alloc;
	test_alloc_slot_t *slots;
	size_t capacity;
	test_alloc_slot_t *first;
	size_t live_count;
	size_t live_bytes;
	size_t invalid_frees;
	size_t calls;
	size_t fail_at;
	size_t max_live;
	size_t max_size;
	size_t reserve_size;
} test_alloc_t;

test_alloc_t *test_alloc_init(test_alloc_t *pool, test_alloc_slot_t *slots, size_t count);
int test_alloc_matches(const test_alloc_t *pool, const void *const *owners, size_t count);
int test_alloc_clean(const test_alloc_t *pool);

#endif
