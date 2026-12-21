#include "arr.h"

#include "log.h"
#include "mem.h"
#include "test.h"
#include "test_alloc.h"

#include <limits.h>

TEST(arr_init_free)
{
	START;

	arr_t arr = {0};

	EXPECT_NULL(arr_init(NULL, 0, sizeof(int), ALLOC_STD));
	mem_oom(1);
	EXPECT_NULL(arr_init(&arr, 1, sizeof(int), ALLOC_STD));
	mem_oom(0);
	EXPECT_PTR(arr_init(&arr, 1, sizeof(int), ALLOC_STD), &arr);

	EXPECT_NOT_NULL(arr.data);
	EXPECT_EQ(arr.cap, 1);
	EXPECT_EQ(arr.cnt, 0);
	EXPECT_EQ(arr.size, sizeof(int));

	arr_free(&arr);
	arr_free(NULL);

	EXPECT_NULL(arr.data);
	EXPECT_EQ(arr.cap, 0);
	EXPECT_EQ(arr.cnt, 0);
	EXPECT_EQ(arr.size, 0);

	END;
}

TEST(arr_init_size_overflow)
{
	START;

	test_alloc_t pool;
	test_alloc_init(&pool, NULL, 0);
	arr_t arr = {0};
	EXPECT_NULL(arr_init(&arr, 2, SIZE_MAX / 2 + 1, pool.alloc));
	EXPECT_EQ(pool.calls, 0u);
	EXPECT_NULL(arr.data);

	END;
}

TEST(arr_free_borrowed_storage)
{
	START;

	int value = 42;
	arr_t arr = {.data = &value, .cap = 1, .cnt = 1, .size = sizeof(value)};
	arr_free(&arr);

	EXPECT_NULL(arr.data);
	EXPECT_EQ(arr.cap, 0u);
	EXPECT_EQ(arr.cnt, 0u);
	EXPECT_EQ(arr.size, 0u);
	EXPECT_EQ(value, 42);

	END;
}

TEST(arr_reset)
{
	START;

	arr_t arr = {0};

	arr_reset(NULL, 0);
	arr_reset(&arr, 1);

	EXPECT_EQ(arr.cnt, 0);

	int values[] = {7, 9};
	arr	     = (arr_t){.data = values, .cap = 2, .cnt = 2, .size = sizeof(int)};
	arr_reset(&arr, 1);
	EXPECT_EQ(arr.cnt, 1u);
	EXPECT_EQ(arr.cap, 2u);
	EXPECT_PTR(arr.data, values);
	EXPECT_EQ(values[0], 7);

	END;
}

TEST(arr_resize)
{
	START;

	arr_t arr = {0};
	arr_init(&arr, 1, sizeof(int), ALLOC_STD);

	EXPECT_EQ(arr_resize(NULL, 0), 1);

	*(int *)arr_add(&arr, NULL) = 1;
	EXPECT_EQ(arr_resize(&arr, 3), 0);
	EXPECT_EQ(arr.cnt, 1);
	EXPECT_EQ(arr.cap, 3);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 1);

	EXPECT_EQ(arr_resize(&arr, 1), 0);
	EXPECT_EQ(arr.cnt, 1);
	EXPECT_EQ(arr.cap, 3);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 1);

	mem_oom(1);
	EXPECT_EQ(arr_resize(&arr, 4), 1);
	mem_oom(0);
	EXPECT_EQ(arr.cnt, 1);
	EXPECT_EQ(arr.cap, 3);

	arr_free(&arr);

	END;
}

TEST(arr_resize_fixed_storage)
{
	START;

	int value = 42;
	arr_t arr = {.data = &value, .cap = 1, .cnt = 1, .size = sizeof(value)};
	EXPECT_EQ(arr_resize(&arr, 1), 0);
	EXPECT_NE(arr_resize(&arr, 2), 0);
	EXPECT_PTR(arr.data, &value);
	EXPECT_EQ(arr.cap, 1u);
	EXPECT_EQ(arr.cnt, 1u);
	EXPECT_EQ(value, 42);

	END;
}

TEST(arr_resize_size_overflow)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(256)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	arr_t arr = {0};
	REQUIRE_OK(arr_init(&arr, 0, SIZE_MAX / 2 + 1, pool.alloc) == NULL);
	void *data = arr.data;

	EXPECT_NE(arr_resize(&arr, 2), 0);
	EXPECT_EQ(pool.calls, 1u);
	EXPECT_PTR(arr.data, data);
	EXPECT_EQ(arr.cap, 0u);
	EXPECT_EQ(arr.cnt, 0u);
	arr_free(&arr);
	EXPECT(test_alloc_clean(&pool));

	END;
}

TEST(arr_add)
{
	START;

	arr_t arr = {0};
	log_set_quiet(0, 1);
	arr_init(&arr, 0, sizeof(int), ALLOC_STD);
	log_set_quiet(0, 0);

	uint id;

	EXPECT_NULL(arr_add(NULL, NULL));
	mem_oom(1);
	EXPECT_NULL(arr_add(&arr, NULL));
	mem_oom(0);
	EXPECT_NOT_NULL(arr_add(&arr, &id));
	EXPECT_EQ(id, 0);
	EXPECT_NOT_NULL(arr_add(&arr, &id));
	EXPECT_EQ(id, 1);
	EXPECT_EQ(arr.cnt, 2);
	EXPECT_EQ(arr.cap, 2);

	arr_free(&arr);

	END;
}

TEST(arr_add_capacity_overflow)
{
	START;

	byte storage   = 0;
	const uint cap = UINT_MAX / 2 + 1;
	arr_t arr      = {.data = &storage, .cap = cap, .cnt = cap, .size = sizeof(storage)};
	uint id	       = 42;
	EXPECT_NULL(arr_add(&arr, &id));
	EXPECT_EQ(id, 42u);
	EXPECT_EQ(arr.cnt, cap);
	EXPECT_EQ(arr.cap, cap);
	EXPECT_PTR(arr.data, &storage);

	END;
}

TEST(arr_add_invalid_count)
{
	START;

	byte storage = 42;
	arr_t arr    = {.data = &storage, .cap = 1, .cnt = 2, .size = sizeof(storage)};
	uint id	     = 17;
	EXPECT_NULL(arr_add(&arr, &id));
	EXPECT_EQ(id, 17u);
	EXPECT_EQ(arr.cnt, 2u);
	EXPECT_EQ(arr.cap, 1u);

	arr.cnt = arr.cap = UINT_MAX;
	EXPECT_NULL(arr_add(&arr, &id));
	EXPECT_EQ(id, 17u);
	EXPECT_EQ(arr.cnt, UINT_MAX);
	EXPECT_EQ(arr.cap, UINT_MAX);
	EXPECT_EQ(storage, 42);

	END;
}

TEST(arr_get)
{
	START;

	arr_t arr = {0};
	arr_init(&arr, 1, sizeof(int), ALLOC_STD);

	EXPECT_NULL(arr_get(NULL, 0));
	log_set_quiet(0, 1);
	EXPECT_NULL(arr_get(&arr, 0));
	log_set_quiet(0, 0);
	arr_add(&arr, NULL);
	*(int *)arr_get(&arr, 0) = 1;

	EXPECT_EQ(*(int *)arr_get(&arr, 0), 1);

	arr_free(&arr);

	END;
}

TEST(arr_set)
{
	START;

	arr_t arr = {0};
	arr_init(&arr, 1, sizeof(int), ALLOC_STD);

	int value = 1;

	arr_add(&arr, NULL);

	EXPECT_NULL(arr_set(NULL, arr.cnt, NULL));
	EXPECT_NULL(arr_set(&arr, arr.cnt, NULL));
	EXPECT_NULL(arr_set(&arr, 0, NULL));
	log_set_quiet(0, 1);
	EXPECT_NULL(arr_set(&arr, arr.cnt, &value));
	log_set_quiet(0, 0);
	EXPECT_NOT_NULL(arr_set(&arr, 0, &value));

	EXPECT_EQ(*(int *)arr_get(&arr, 0), value);

	arr_free(&arr);

	END;
}

TEST(arr_addv)
{
	START;

	arr_t arr = {0};
	log_set_quiet(0, 1);
	arr_init(&arr, 0, sizeof(int), ALLOC_STD);
	log_set_quiet(0, 0);

	const int v0 = 1;
	const int v1 = 2;

	uint id = 42;

	EXPECT_EQ(arr_addv(NULL, NULL, NULL), 1);
	EXPECT_NE(arr_addv(&arr, NULL, &id), 0);
	EXPECT_EQ(id, 42u);
	EXPECT_EQ(arr.cnt, 0u);

	mem_oom(1);
	EXPECT_EQ(arr_addv(&arr, &v0, NULL), 1);
	mem_oom(0);

	EXPECT_EQ(arr_addv(&arr, &v0, &id), 0);
	EXPECT_EQ(id, 0);
	EXPECT_EQ(arr_addv(&arr, &v1, &id), 0);
	EXPECT_EQ(id, 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 2);
	EXPECT_EQ(arr.cnt, 2);
	EXPECT_EQ(arr.cap, 2);

	arr_free(&arr);

	END;
}

TEST(arr_addu)
{
	START;

	arr_t arr = {0};
	log_set_quiet(0, 1);
	arr_init(&arr, 0, sizeof(int), ALLOC_STD);
	log_set_quiet(0, 0);

	const int v0 = 1;
	const int v1 = 2;

	uint id = 42;

	EXPECT_EQ(arr_addu(NULL, NULL, NULL), 1);
	EXPECT_NE(arr_addu(&arr, NULL, &id), 0);
	EXPECT_EQ(id, 42u);
	EXPECT_EQ(arr.cnt, 0u);

	mem_oom(1);
	EXPECT_EQ(arr_addu(&arr, &v0, NULL), 1);
	mem_oom(0);

	EXPECT_EQ(arr_addu(&arr, &v0, &id), 0);
	EXPECT_EQ(id, 0);
	EXPECT_EQ(arr_addu(&arr, &v0, &id), 0);
	EXPECT_EQ(id, 0);
	EXPECT_EQ(arr_addu(&arr, &v1, &id), 0);
	EXPECT_EQ(id, 1);
	EXPECT_EQ(arr_addu(&arr, &v1, &id), 0);
	EXPECT_EQ(id, 1);

	arr_free(&arr);

	END;
}

TEST(arr_find)
{
	START;

	arr_t arr = {0};
	arr_init(&arr, 2, sizeof(int), ALLOC_STD);

	const int value0 = 0;
	const int value1 = 1;

	*(int *)arr_add(&arr, NULL) = value0;
	*(int *)arr_add(&arr, NULL) = value1;

	uint id;
	EXPECT_EQ(arr_find(NULL, NULL, NULL), 1);
	EXPECT_EQ(arr_find(&arr, NULL, NULL), 1);
	EXPECT_EQ(arr_find(&arr, &value0, &id), 0);
	EXPECT_EQ(id, 0);
	EXPECT_EQ(arr_find(&arr, &value1, &id), 0);
	EXPECT_EQ(id, 1);

	arr_free(&arr);

	END;
}

static int find_cb(const void *value1, const void *value2, const void *priv)
{
	(void)priv;
	return *(int *)value1 == *(int *)value2;
}

TEST(arr_find_cmp)
{
	START;

	arr_t arr = {0};
	arr_init(&arr, 2, sizeof(int), ALLOC_STD);

	const int value0 = 0;
	const int value1 = 1;
	const int value2 = 2;

	*(int *)arr_add(&arr, NULL) = value0;
	*(int *)arr_add(&arr, NULL) = value1;

	uint id;

	EXPECT_EQ(arr_find_cmp(NULL, NULL, NULL, NULL, NULL), 1);
	EXPECT_EQ(arr_find_cmp(&arr, NULL, NULL, NULL, NULL), 1);
	EXPECT_EQ(arr_find_cmp(&arr, &value0, NULL, NULL, NULL), 1);
	EXPECT_EQ(arr_find_cmp(&arr, &value2, find_cb, NULL, NULL), 1);
	EXPECT_EQ(arr_find_cmp(&arr, &value1, find_cb, NULL, NULL), 0);
	EXPECT_EQ(arr_find_cmp(&arr, &value0, find_cb, NULL, &id), 0);
	EXPECT_EQ(id, 0);
	EXPECT_EQ(arr_find_cmp(&arr, &value1, find_cb, NULL, &id), 0);
	EXPECT_EQ(id, 1);

	arr_free(&arr);

	END;
}

TEST(arr_add_all)
{
	START;

	arr_t arr  = {0};
	arr_t arr0 = {0};
	arr_t arr1 = {0};

	arr_init(&arr, 4, sizeof(int), ALLOC_STD);
	arr_init(&arr0, 2, sizeof(int), ALLOC_STD);
	arr_init(&arr1, 2, sizeof(int), ALLOC_STD);

	*(int *)arr_add(&arr0, NULL) = 0;
	*(int *)arr_add(&arr0, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 2;

	EXPECT_NULL(arr_add_all(NULL, &arr1));
	EXPECT_NULL(arr_add_all(&arr, NULL));
	EXPECT_PTR(arr_add_all(&arr, &arr0), &arr);
	EXPECT_PTR(arr_add_all(&arr, &arr1), &arr);

	EXPECT_EQ(arr.cnt, 4);
	EXPECT_EQ(arr.cap, 4);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 0);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 2), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 3), 2);

	arr_free(&arr);
	arr_free(&arr0);
	arr_free(&arr1);

	END;
}

TEST(arr_add_all_rejected)
{
	START;

	int storage[] = {1, 2};
	int values[]  = {3, 4};
	arr_t arr     = {.data = storage, .cap = 2, .cnt = 1, .size = sizeof(int)};
	arr_t src     = {.data = values, .cap = 2, .cnt = 2, .size = sizeof(int)};
	EXPECT_NULL(arr_add_all(&arr, &src));
	EXPECT_EQ(arr.cnt, 1u);

	src.cnt	 = 1;
	src.size = sizeof(byte);
	EXPECT_NULL(arr_add_all(&arr, &src));
	EXPECT_EQ(arr.cnt, 1u);

	src.size = sizeof(int);
	arr.cnt	 = 3;
	EXPECT_NULL(arr_add_all(&arr, &src));
	EXPECT_EQ(arr.cnt, 3u);
	EXPECT_EQ(storage[0], 1);
	EXPECT_EQ(storage[1], 2);

	END;
}

TEST(arr_add_unique)
{
	START;

	arr_t arr  = {0};
	arr_t arr0 = {0};
	arr_t arr1 = {0};

	log_set_quiet(0, 1);
	arr_init(&arr, 0, sizeof(int), ALLOC_STD);
	log_set_quiet(0, 0);
	arr_init(&arr0, 2, sizeof(int), ALLOC_STD);
	arr_init(&arr1, 2, sizeof(int), ALLOC_STD);

	*(int *)arr_add(&arr0, NULL) = 0;
	*(int *)arr_add(&arr0, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 2;

	EXPECT_NULL(arr_add_unique(NULL, &arr1));
	EXPECT_NULL(arr_add_unique(&arr, NULL));
	mem_oom(1);
	EXPECT_NULL(arr_add_unique(&arr, &arr0));
	mem_oom(0);
	EXPECT_PTR(arr_add_unique(&arr, &arr0), &arr);
	EXPECT_PTR(arr_add_unique(&arr, &arr1), &arr);

	EXPECT_EQ(arr.cnt, 3);
	EXPECT_EQ(arr.cap, 4);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 0);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 2), 2);

	arr_free(&arr);
	arr_free(&arr0);
	arr_free(&arr1);

	END;
}

TEST(arr_add_unique_rejected)
{
	START;

	int storage = 42;
	int value   = 7;
	arr_t arr   = {.data = &storage, .cap = 1, .cnt = 1, .size = sizeof(storage)};
	arr_t src   = {.data = &value, .cap = 1, .cnt = 1, .size = sizeof(byte)};
	EXPECT_NULL(arr_add_unique(&arr, &src));
	EXPECT_EQ(arr.cnt, 1u);

	src.size = sizeof(value);
	arr.cnt	 = 2;
	EXPECT_NULL(arr_add_unique(&arr, &src));
	EXPECT_EQ(arr.cnt, 2u);
	EXPECT_EQ(storage, 42);

	END;
}

TEST(arr_add_unique_growth_failure)
{
	START;

	int values[] = {2, 3};
	arr_t src    = {.data = values, .cap = 2, .cnt = 2, .size = sizeof(int)};
	arr_t arr    = {0};
	REQUIRE_OK(arr_init(&arr, 2, sizeof(int), ALLOC_STD) == NULL);
	REQUIRE_OK(arr_addv(&arr, &(int){1}, NULL));
	void *data = arr.data;

	mem_oom(1);
	EXPECT_NULL(arr_add_unique(&arr, &src));
	mem_oom(0);
	EXPECT_PTR(arr.data, data);
	EXPECT_EQ(arr.cap, 2u);
	EXPECT_EQ(arr.cnt, 1u);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 1);
	arr_free(&arr);

	END;
}

TEST(arr_add_unique_single)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(256)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	arr_t arr = {0};
	REQUIRE_OK(arr_init(&arr, 1, sizeof(int), pool.alloc) == NULL);
	REQUIRE_OK(arr_addv(&arr, &(int){7}, NULL));

	int value    = 7;
	arr_t src    = {.data = &value, .cap = 1, .cnt = 1, .size = sizeof(value)};
	size_t calls = pool.calls;
	pool.fail_at = calls + 1;
	EXPECT_PTR(arr_add_unique(&arr, &src), &arr);
	EXPECT_EQ(pool.calls, calls);
	EXPECT_EQ(arr.cnt, 1u);

	value = 9;
	EXPECT_NULL(arr_add_unique(&arr, &src));
	EXPECT_EQ(arr.cnt, 1u);
	EXPECT_EQ(arr.cap, 1u);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 7);

	pool.fail_at = 0;
	EXPECT_PTR(arr_add_unique(&arr, &src), &arr);
	EXPECT_EQ(arr.cnt, 2u);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 9);
	arr_free(&arr);
	EXPECT(test_alloc_clean(&pool));

	END;
}

TEST(arr_add_unique_reserves_once)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(256)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	arr_t arr = {0};
	REQUIRE_OK(arr_init(&arr, 1, sizeof(int), pool.alloc) == NULL);
	REQUIRE_OK(arr_addv(&arr, &(int){1}, NULL));

	int values[] = {1, 2, 2, 3, 4, 3};
	arr_t src    = {.data = values, .cap = 6, .cnt = 6, .size = sizeof(int)};
	size_t calls = pool.calls;
	EXPECT_PTR(arr_add_unique(&arr, &src), &arr);
	EXPECT_EQ(pool.calls, calls + 1);
	EXPECT_EQ(arr.cap, 4u);
	EXPECT_EQ(arr.cnt, 4u);
	for (uint i = 0; i < arr.cnt; i++) {
		EXPECT_EQ(*(int *)arr_get(&arr, i), (int)i + 1);
	}

	arr_free(&arr);
	EXPECT(test_alloc_clean(&pool));

	END;
}

TEST(arr_add_unique_duplicates_fit)
{
	START;

	int storage[] = {1, 0};
	int values[]  = {2, 1, 2};
	arr_t arr     = {.data = storage, .cap = 2, .cnt = 1, .size = sizeof(int)};
	arr_t src     = {.data = values, .cap = 3, .cnt = 3, .size = sizeof(int)};
	EXPECT_PTR(arr_add_unique(&arr, &src), &arr);
	EXPECT_EQ(arr.cnt, 2u);
	EXPECT_EQ(arr.cap, 2u);
	EXPECT_EQ(storage[0], 1);
	EXPECT_EQ(storage[1], 2);

	END;
}

TEST(arr_merge_all)
{
	START;

	arr_t arr  = {0};
	arr_t arr0 = {0};
	arr_t arr1 = {0};
	arr_t arrs = {0};

	arr_init(&arr0, 2, sizeof(int), ALLOC_STD);
	arr_init(&arr1, 2, sizeof(int), ALLOC_STD);
	arr_init(&arrs, 2, sizeof(long long), ALLOC_STD);

	*(int *)arr_add(&arr0, NULL) = 0;
	*(int *)arr_add(&arr0, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 2;

	EXPECT_NULL(arr_merge_all(NULL, &arr0, &arr1));
	EXPECT_NULL(arr_merge_all(&arr, NULL, &arr1));
	EXPECT_NULL(arr_merge_all(&arr, &arr0, NULL));
	EXPECT_NULL(arr_merge_all(&arr, &arrs, &arr1));
	EXPECT_NULL(arr_merge_all(&arr, &arr0, &arrs));
	EXPECT_PTR(arr_merge_all(&arr, &arr0, &arr1), &arr);

	EXPECT_EQ(arr.cnt, 4);
	EXPECT_EQ(arr.cap, 4);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 0);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 2), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 3), 2);

	arr_free(&arr);
	arr_free(&arr0);
	arr_free(&arr1);
	arr_free(&arrs);

	END;
}

TEST(arr_merge_all_count_overflow)
{
	START;

	test_alloc_t pool;
	test_alloc_init(&pool, NULL, 0);
	arr_t left  = {.cnt = UINT_MAX, .size = 1, .alloc = pool.alloc};
	arr_t right = {.cnt = 1, .size = 1};
	arr_t out   = {0};
	EXPECT_NULL(arr_merge_all(&out, &left, &right));
	EXPECT_EQ(pool.calls, 0u);
	EXPECT_NULL(out.data);

	END;
}

TEST(arr_merge_unique)
{
	START;

	arr_t arr  = {0};
	arr_t arr0 = {0};
	arr_t arr1 = {0};
	arr_t arrs = {0};

	arr_init(&arr0, 2, sizeof(int), ALLOC_STD);
	arr_init(&arr1, 2, sizeof(int), ALLOC_STD);
	arr_init(&arrs, 2, sizeof(long long), ALLOC_STD);

	*(int *)arr_add(&arr0, NULL) = 0;
	*(int *)arr_add(&arr0, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 1;
	*(int *)arr_add(&arr1, NULL) = 2;

	EXPECT_NULL(arr_merge_unique(NULL, &arr0, &arr1));
	EXPECT_NULL(arr_merge_unique(&arr, NULL, &arr1));
	EXPECT_NULL(arr_merge_unique(&arr, &arr0, NULL));
	EXPECT_NULL(arr_merge_unique(&arr, &arrs, &arr1));
	EXPECT_NULL(arr_merge_unique(&arr, &arr0, &arrs));
	EXPECT_NOT_NULL(arr_merge_unique(&arr, &arr0, &arr1));

	EXPECT_EQ(arr.cnt, 3);
	EXPECT_EQ(arr.cap, 4);
	EXPECT_EQ(*(int *)arr_get(&arr, 0), 0);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 2), 2);

	arr_free(&arr);
	arr_free(&arr0);
	arr_free(&arr1);
	arr_free(&arrs);

	END;
}

static int t_arr_sort_cb(const void *a, const void *b, const void *priv)
{
	(void)priv;
	return *(int *)a < *(int *)b ? -1 : 1;
}

TEST(arr_merge_unique_count_overflow)
{
	START;

	test_alloc_t pool;
	test_alloc_init(&pool, NULL, 0);
	arr_t left  = {.cnt = UINT_MAX, .size = 1, .alloc = pool.alloc};
	arr_t right = {.cnt = 1, .size = 1};
	arr_t out   = {0};
	EXPECT_NULL(arr_merge_unique(&out, &left, &right));
	EXPECT_EQ(pool.calls, 0u);
	EXPECT_NULL(out.data);

	END;
}

TEST(arr_sort)
{
	START;

	arr_t arr = {0};
	EXPECT_PTR(arr_sort(&arr, t_arr_sort_cb, NULL), &arr);
	EXPECT_EQ(arr.cnt, 0u);
	arr_init(&arr, 2, sizeof(int), ALLOC_STD);

	*(int *)arr_add(&arr, NULL) = 3;
	*(int *)arr_add(&arr, NULL) = 1;
	*(int *)arr_add(&arr, NULL) = 2;
	*(int *)arr_add(&arr, NULL) = 0;

	EXPECT_NULL(arr_sort(NULL, NULL, NULL));
	EXPECT_PTR(arr_sort(&arr, NULL, NULL), &arr);
	EXPECT_PTR(arr_sort(&arr, t_arr_sort_cb, NULL), &arr);

	EXPECT_EQ(*(int *)arr_get(&arr, 0), 0);
	EXPECT_EQ(*(int *)arr_get(&arr, 1), 1);
	EXPECT_EQ(*(int *)arr_get(&arr, 2), 2);
	EXPECT_EQ(*(int *)arr_get(&arr, 3), 3);

	arr_free(&arr);

	END;
}

TEST(arr_foreach)
{
	START;

	arr_t arr = {0};
	arr_init(&arr, 2, sizeof(uint), ALLOC_STD);
	*(uint *)arr_add(&arr, NULL) = 0;
	*(uint *)arr_add(&arr, NULL) = 1;

	uint *value;
	uint i = 0;
	arr_foreach(&arr, i, value)
	{
		EXPECT_EQ(*value, i);
	}

	EXPECT_EQ(i, 2);

	arr_free(&arr);

	END;
}

static size_t print_arr(void *data, dst_t dst, const void *priv)
{
	(void)priv;
	return dputf(dst, "%d\n", *(int *)data);
}

TEST(arr_print)
{
	START;

	arr_t arr    = {0};
	char buf[16] = {0};
	EXPECT_EQ(arr_print(&arr, print_arr, DST_BUF(buf), NULL), 0);
	EXPECT_STR(buf, "");
	arr_init(&arr, 1, sizeof(int), ALLOC_STD);

	*(int *)arr_add(&arr, NULL) = 0;
	*(int *)arr_add(&arr, NULL) = 1;
	*(int *)arr_add(&arr, NULL) = 2;

	EXPECT_EQ(arr_print(NULL, NULL, DST_BUF(buf), NULL), 0);
	EXPECT_EQ(arr_print(&arr, NULL, DST_BUF(buf), NULL), 0);

	EXPECT_EQ(arr_print(&arr, print_arr, DST_BUF(buf), NULL), 6);
	EXPECT_STR(buf,
		   "0\n"
		   "1\n"
		   "2\n");

	arr_free(&arr);

	END;
}

STEST(arr)
{
	SSTART;

	RUN(arr_init_free);
	RUN(arr_init_size_overflow);
	RUN(arr_free_borrowed_storage);
	RUN(arr_reset);
	RUN(arr_resize);
	RUN(arr_resize_fixed_storage);
	RUN(arr_resize_size_overflow);
	RUN(arr_add);
	RUN(arr_add_capacity_overflow);
	RUN(arr_add_invalid_count);
	RUN(arr_get);
	RUN(arr_set);
	RUN(arr_addv);
	RUN(arr_addu);
	RUN(arr_find);
	RUN(arr_find_cmp);
	RUN(arr_add_all);
	RUN(arr_add_all_rejected);
	RUN(arr_add_unique);
	RUN(arr_add_unique_rejected);
	RUN(arr_add_unique_growth_failure);
	RUN(arr_add_unique_single);
	RUN(arr_add_unique_reserves_once);
	RUN(arr_add_unique_duplicates_fit);
	RUN(arr_merge_all);
	RUN(arr_merge_all_count_overflow);
	RUN(arr_merge_unique);
	RUN(arr_merge_unique_count_overflow);
	RUN(arr_sort);
	RUN(arr_foreach);
	RUN(arr_print);

	SEND;
}
