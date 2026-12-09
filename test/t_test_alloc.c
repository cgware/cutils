#include "test_alloc.h"

#include "test.h"

#include <stdint.h>

TEST(test_alloc_init)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	EXPECT_NULL(test_alloc_init(NULL, slots, 4));
	EXPECT_NULL(test_alloc_init(&pool, NULL, 4));
	EXPECT_NULL(test_alloc_init(&pool, slots, SIZE_MAX));
	EXPECT_PTR(test_alloc_init(&pool, NULL, 0), &pool);
	EXPECT_NULL(alloc_alloc(&pool.alloc, 1));
	EXPECT(test_alloc_clean(&pool));
	END;
}

TEST(test_allocate)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	test_alloc_init(&pool, slots, 4);
	pool.fail_at = 2;
	void *first  = alloc_alloc(&pool.alloc, 1);
	EXPECT_NOT_NULL(first);
	EXPECT_NULL(alloc_alloc(&pool.alloc, 1));
	void *empty = alloc_alloc(&pool.alloc, 0);
	EXPECT_NOT_NULL(empty);
	EXPECT_PTR_NE(first, empty);
	EXPECT_EQ(pool.live_count, 2u);
	EXPECT_EQ(pool.live_bytes, 1u);
	EXPECT_NULL(alloc_alloc(&pool.alloc, 1));
	alloc_free(&pool.alloc, first, 1);
	EXPECT_PTR(alloc_alloc(&pool.alloc, 3), first);
	alloc_free(&pool.alloc, first, 3);
	alloc_free(&pool.alloc, empty, 0);
	EXPECT_NULL(alloc_alloc(&pool.alloc, SIZE_MAX));
	EXPECT(test_alloc_clean(&pool));
	END;
}

TEST(test_resize)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[8];
	test_alloc_init(&pool, slots, 8);
	size_t size = 0;
	void *ptr   = NULL;
	EXPECT_EQ(alloc_realloc(&pool.alloc, &ptr, &size, 1), 0);
	if (!ptr) {
		END;
	}
	*(unsigned char *)ptr = 42;
	void *original	      = ptr;
	pool.fail_at	      = pool.calls + 1;
	EXPECT_NE(alloc_realloc(&pool.alloc, &ptr, &size, 2), 0);
	EXPECT_PTR(ptr, original);
	EXPECT_EQ(size, 1u);
	EXPECT_NE(alloc_realloc(&pool.alloc, &ptr, &size, sizeof(slots)), 0);
	EXPECT_EQ(pool.live_bytes, 1u);
	EXPECT_EQ(alloc_realloc(&pool.alloc, &ptr, &size, 2), 0);
	EXPECT_PTR_NE(ptr, original);
	EXPECT_EQ(*(unsigned char *)ptr, 42);
	EXPECT_EQ(pool.live_count, 1u);
	EXPECT_EQ(pool.live_bytes, 2u);
	original = ptr;
	EXPECT_EQ(alloc_realloc(&pool.alloc, &ptr, &size, 1), 0);
	EXPECT_PTR(ptr, original);
	EXPECT_EQ(size, 1u);
	alloc_free(&pool.alloc, ptr, size);
	EXPECT(test_alloc_clean(&pool));
	END;
}

TEST(test_resize_invalid_size)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	test_alloc_init(&pool, slots, 4);
	void *original = alloc_alloc(&pool.alloc, 1);
	void *ptr      = original;
	size_t size    = 2;
	EXPECT_NE(alloc_realloc(&pool.alloc, &ptr, &size, 3), 0);
	EXPECT_PTR(ptr, original);
	EXPECT_EQ(size, 2u);
	EXPECT_EQ(pool.invalid_frees, 1u);
	EXPECT_EQ(pool.live_count, 1u);
	EXPECT_EQ(pool.live_bytes, 1u);
	alloc_free(&pool.alloc, ptr, 1);
	END;
}

TEST(test_resize_null_with_nonzero_old_size)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	test_alloc_init(&pool, slots, 4);
	void *ptr   = NULL;
	size_t size = 1;
	EXPECT_NE(alloc_realloc(&pool.alloc, &ptr, &size, 2), 0);
	EXPECT_NULL(ptr);
	EXPECT_EQ(size, 1u);
	EXPECT(test_alloc_clean(&pool));
	END;
}

TEST(test_release)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	test_alloc_init(&pool, slots, 4);
	unsigned char *ptr = alloc_alloc(&pool.alloc, 2);
	EXPECT_NOT_NULL(ptr);
	if (!ptr) {
		END;
	}
	alloc_free(&pool.alloc, NULL, 0);
	alloc_free(&pool.alloc, ptr, 1);
	alloc_free(&pool.alloc, ptr + 1, 1);
	alloc_free(&pool.alloc, &pool, 2);
	EXPECT_EQ(pool.invalid_frees, 3u);
	EXPECT_EQ(pool.live_count, 1u);
	EXPECT_EQ(pool.live_bytes, 2u);
	alloc_free(&pool.alloc, ptr, 2);
	alloc_free(&pool.alloc, ptr, 2);
	EXPECT_EQ(pool.invalid_frees, 4u);
	EXPECT_EQ(pool.live_count, 0u);
	EXPECT_EQ(pool.live_bytes, 0u);
	EXPECT(!test_alloc_clean(&pool));
	END;
}

TEST(test_alloc_matches)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	test_alloc_init(&pool, slots, 4);
	void *first	     = alloc_alloc(&pool.alloc, 1);
	void *second	     = alloc_alloc(&pool.alloc, 1);
	const void *owners[] = {second, NULL, first};
	EXPECT(!test_alloc_matches(NULL, NULL, 0));
	EXPECT(!test_alloc_matches(&pool, NULL, 3));
	EXPECT(test_alloc_matches(&pool, owners, 3));
	EXPECT(!test_alloc_matches(&pool, owners, 1));
	owners[2] = second;
	EXPECT(!test_alloc_matches(&pool, owners, 3));
	owners[2] = slots;
	EXPECT(!test_alloc_matches(&pool, owners, 3));
	alloc_free(&pool.alloc, first, 1);
	alloc_free(&pool.alloc, second, 1);
	EXPECT(test_alloc_matches(&pool, NULL, 0));
	END;
}

TEST(test_alloc_matches_after_invalid_free)
{
	START;
	test_alloc_t pool;
	test_alloc_slot_t slots[4];
	test_alloc_init(&pool, slots, 4);
	void *ptr	     = alloc_alloc(&pool.alloc, 1);
	const void *owners[] = {ptr};
	EXPECT(test_alloc_matches(&pool, owners, 1));
	alloc_free(&pool.alloc, ptr, 2);
	EXPECT(!test_alloc_matches(&pool, owners, 1));
	alloc_free(&pool.alloc, ptr, 1);
	EXPECT(!test_alloc_matches(&pool, NULL, 0));
	END;
}

STEST(test_alloc)
{
	SSTART;
	RUN(test_alloc_init);
	RUN(test_allocate);
	RUN(test_resize);
	RUN(test_resize_invalid_size);
	RUN(test_resize_null_with_nonzero_old_size);
	RUN(test_release);
	RUN(test_alloc_matches);
	RUN(test_alloc_matches_after_invalid_free);
	SEND;
}
