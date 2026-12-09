#include "test_alloc.h"

#include "mem.h"

#include <stdint.h>

static size_t payload_slots(size_t size)
{
	return size ? TEST_ALLOC_SLOTS(size) : 1;
}

static test_alloc_slot_t **find_block(test_alloc_t *pool, const void *ptr)
{
	test_alloc_slot_t **link = &pool->first;
	while (*link && *link + 1 != ptr) {
		link = &(*link)->block.next;
	}
	return link;
}

static void *new_block(test_alloc_t *pool, size_t size)
{
	if (pool->live_count >= pool->max_live || size > pool->max_size || pool->capacity == 0) {
		return NULL;
	}

	size_t reserved		 = size < pool->reserve_size ? pool->reserve_size : size;
	size_t count		 = payload_slots(reserved);
	test_alloc_slot_t *start = pool->slots;
	test_alloc_slot_t **link = &pool->first;
	for (;;) {
		test_alloc_slot_t *end = *link ? *link : pool->slots + pool->capacity;
		if (count < (size_t)(end - start)) {
			break;
		}

		if (*link == NULL) {
			return NULL;
		}

		start = *link + 1 + payload_slots((*link)->block.reserved);
		link  = &(*link)->block.next;
	}

	start->block.next     = *link;
	start->block.size     = size;
	start->block.reserved = reserved;
	*link		      = start;
	pool->live_count++;
	pool->live_bytes += size;

	return start + 1;
}

static int fail_request(test_alloc_t *pool)
{
	pool->calls++;
	return pool->fail_at != 0 && pool->calls == pool->fail_at;
}

static void *test_allocate(alloc_t *alloc, size_t size)
{
	test_alloc_t *pool = alloc->priv;
	if (fail_request(pool)) {
		return NULL;
	}
	return new_block(pool, size);
}

static void test_release(alloc_t *alloc, void *ptr, size_t size)
{
	if (ptr == NULL) {
		return;
	}

	test_alloc_t *pool	 = alloc->priv;
	test_alloc_slot_t **link = find_block(pool, ptr);
	if (*link == NULL || (*link)->block.size != size) {
		pool->invalid_frees++;
		return;
	}

	*link = (*link)->block.next;
	pool->live_count--;
	pool->live_bytes -= size;
}

static int test_resize(alloc_t *alloc, void **ptr, size_t *old_size, size_t size)
{
	test_alloc_t *pool = alloc->priv;
	if (fail_request(pool) || ptr == NULL || old_size == NULL || size > pool->max_size) {
		return 1;
	}

	if (*ptr) {
		test_alloc_slot_t *block = *find_block(pool, *ptr);
		if (block == NULL || block->block.size != *old_size) {
			pool->invalid_frees++;
			return 1;
		}
		if (size <= block->block.reserved) {
			pool->live_bytes  = pool->live_bytes - *old_size + size;
			block->block.size = size;
			*old_size	  = size;
			return 0;
		}
	} else if (*old_size) {
		return 1;
	}

	void *next = new_block(pool, size);
	if (next == NULL) {
		return 1;
	}

	if (*ptr) {
		mem_copy(next, size, *ptr, *old_size);
		test_release(alloc, *ptr, *old_size);
	}
	*ptr	  = next;
	*old_size = size;

	return 0;
}

test_alloc_t *test_alloc_init(test_alloc_t *pool, test_alloc_slot_t *slots, size_t count)
{
	if (pool == NULL || (slots == NULL && count) || count > PTRDIFF_MAX / sizeof(*slots)) {
		return NULL;
	}

	*pool = (test_alloc_t){
		.alloc	  = {.alloc = test_allocate, .realloc = test_resize, .free = test_release, .priv = pool},
		.slots	  = slots,
		.capacity = count,
		.max_live = SIZE_MAX,
		.max_size = SIZE_MAX,
	};

	return pool;
}

int test_alloc_matches(const test_alloc_t *pool, const void *const *owners, size_t count)
{
	if (pool == NULL || pool->invalid_frees || (count && owners == NULL)) {
		return 0;
	}

	size_t owned = 0;
	for (size_t i = 0; i < count; i++) {
		owned += owners[i] != NULL;
	}

	if (owned != pool->live_count) {
		return 0;
	}

	for (const test_alloc_slot_t *block = pool->first; block; block = block->block.next) {
		size_t i = 0;
		while (i < count && owners[i] != block + 1) {
			i++;
		}
		if (i == count) {
			return 0;
		}
	}

	return 1;
}

int test_alloc_clean(const test_alloc_t *pool)
{
	return pool && pool->live_count == 0 && pool->live_bytes == 0 && pool->invalid_frees == 0;
}
