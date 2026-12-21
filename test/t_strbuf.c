#include "strbuf.h"

#include "log.h"
#include "mem.h"
#include "test.h"
#include "test_alloc.h"

TEST(strbuf_init_free)
{
	START;

	strbuf_t strbuf = {0};

	EXPECT_NULL(strbuf_init(NULL, 0, 0, ALLOC_STD));
	mem_oom(1);
	EXPECT_NULL(strbuf_init(&strbuf, 1, 1, ALLOC_STD));
	EXPECT_NULL(strbuf_init(&strbuf, 1, 0, ALLOC_STD));
	mem_oom(0);
	EXPECT_PTR(strbuf_init(&strbuf, 1, 1, ALLOC_STD), &strbuf);

	EXPECT_NOT_NULL(strbuf.buf.data);
	EXPECT_EQ(strbuf.buf.size, sizeof(size_t) + sizeof(char) * 1);
	EXPECT_EQ(strbuf.buf.used, 0);

	strbuf_free(NULL);
	strbuf_free(&strbuf);

	EXPECT_NULL(strbuf.buf.data);
	EXPECT_EQ(strbuf.buf.size, 0);
	EXPECT_EQ(strbuf.buf.used, 0);

	END;
}

TEST(strbuf_init_allocation_failure)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(1024)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	strbuf_t strbuf = {0};

	EXPECT_PTR(strbuf_init(&strbuf, 1, 8, pool.alloc), &strbuf);
	size_t calls = pool.calls;
	EXPECT(calls > 0);
	strbuf_free(&strbuf);
	EXPECT(test_alloc_clean(&pool));

	for (size_t i = 1; i <= calls; i++) {
		pool.fail_at = pool.calls + i;
		EXPECT_NULL(strbuf_init(&strbuf, 1, 8, pool.alloc));
		EXPECT_NULL(strbuf.buf.data);
		EXPECT_NULL(strbuf.off.data);
		EXPECT(test_alloc_clean(&pool));

		pool.fail_at = 0;
		EXPECT_PTR(strbuf_init(&strbuf, 1, 8, pool.alloc), &strbuf);
		strbuf_free(&strbuf);
		EXPECT(test_alloc_clean(&pool));
	}

	END;
}

TEST(strbuf_reset)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 2, 3, ALLOC_STD);

	strbuf_reset(NULL, 0);
	strbuf_reset(&strbuf, 1);

	EXPECT_EQ(strbuf.off.cnt, 0);

	uint id;
	strbuf_add(&strbuf, STRV("abc"), &id);

	strbuf_reset(&strbuf, 1);

	strbuf_add(&strbuf, STRV("def"), NULL);

	strv_t str = strbuf_get(&strbuf, id);
	EXPECT_STRN(str.data, "abc", str.len);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_add)
{
	START;

	strbuf_t strbuf = {0};
	log_set_quiet(0, 1);
	strbuf_init(&strbuf, 1, 0, ALLOC_STD);
	log_set_quiet(0, 0);

	EXPECT_EQ(strbuf_add(NULL, STRV("abc"), NULL), 1);
	mem_oom(1);
	EXPECT_EQ(strbuf_add(&strbuf, STRV("abc"), NULL), 1);
	EXPECT_EQ(strbuf_add(&strbuf, STRV("de"), NULL), 1);
	mem_oom(0);
	uint id;
	EXPECT_EQ(strbuf_add(&strbuf, STRV("abc"), NULL), 0);
	EXPECT_EQ(strbuf_add(&strbuf, STRV("de"), &id), 0);

	EXPECT_EQ(id, 1);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_add_off)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 1, 16, ALLOC_STD);

	EXPECT_EQ(strbuf_add(&strbuf, STRV("abc"), NULL), 0);
	mem_oom(1);
	EXPECT_EQ(strbuf_add(&strbuf, STRV("de"), NULL), 1);
	mem_oom(0);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_get)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 1, 1, ALLOC_STD);

	EXPECT_NULL(strbuf_get(NULL, 0).data);
	log_set_quiet(0, 1);
	EXPECT_NULL(strbuf_get(&strbuf, 0).data);
	log_set_quiet(0, 0);

	EXPECT_EQ(strbuf_add(&strbuf, STRV("abc"), NULL), 0);
	EXPECT_EQ(strbuf_add(&strbuf, STRV("de"), NULL), 0);
	EXPECT_EQ(strbuf_add(&strbuf, STRV("fg"), NULL), 0);

	{
		strv_t strv = strbuf_get(&strbuf, 0);
		EXPECT_STRN(strv.data, "abc", strv.len);
	}

	{
		strv_t strv = strbuf_get(&strbuf, 1);
		EXPECT_STRN(strv.data, "de", strv.len);
	}

	{
		strv_t strv = strbuf_get(&strbuf, 2);
		EXPECT_STRN(strv.data, "fg", strv.len);
	}

	strbuf_free(&strbuf);

	END;
}
TEST(strbuf_get_off)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 1, 1, ALLOC_STD);

	uint id;
	*(size_t *)arr_add(&strbuf.off, &id) = 0;

	log_set_quiet(0, 1);
	EXPECT_NULL(strbuf_get(&strbuf, id).data);
	log_set_quiet(0, 0);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_find)
{
	START;

	strbuf_t strbuf = {0};
	log_set_quiet(0, 1);
	strbuf_init(&strbuf, 0, 0, ALLOC_STD);
	log_set_quiet(0, 0);

	strbuf_add(&strbuf, STRV("abc"), NULL);
	strbuf_add(&strbuf, STRV("de"), NULL);

	uint id;

	EXPECT_EQ(strbuf_find(NULL, STRV("abc"), &id), 1);
	log_set_quiet(0, 1);
	EXPECT_EQ(strbuf_find(&strbuf, STRVN("abc", 2), &id), 1);
	log_set_quiet(0, 0);
	EXPECT_EQ(strbuf_find(&strbuf, STRV("de"), &id), 0);
	EXPECT_EQ(id, 1);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_set)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 2, 1, ALLOC_STD);

	EXPECT_EQ(strbuf_set(NULL, 0, STRV_NULL), 1);
	log_set_quiet(0, 1);
	EXPECT_EQ(strbuf_set(&strbuf, 0, STRV("a")), 1);
	log_set_quiet(0, 0);
	strbuf_add(&strbuf, STRV("a"), NULL);
	strbuf_add(&strbuf, STRV("d"), NULL);
	mem_oom(1);
	EXPECT_EQ(strbuf_set(&strbuf, 0, STRV("bc")), 1);
	mem_oom(0);
	EXPECT_EQ(strbuf_set(&strbuf, 0, STRV("bc")), 0);

	{
		strv_t val = strbuf_get(&strbuf, 0);
		EXPECT_STRN(val.data, "bc", val.len);
	}
	{
		strv_t val = strbuf_get(&strbuf, 1);
		EXPECT_STRN(val.data, "d", val.len);
	}

	EXPECT_EQ(strbuf_set(&strbuf, 1, STRV("efg")), 0);
	EXPECT_EQ(strbuf_set(&strbuf, 0, STRV("x")), 0);
	strv_t last = strbuf_get(&strbuf, 1);
	EXPECT_EQ(last.len, 3);
	EXPECT_STRN(last.data, "efg", last.len);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_app)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 2, 1, ALLOC_STD);

	EXPECT_EQ(strbuf_app(NULL, 0, STRV_NULL), 1);
	log_set_quiet(0, 1);
	EXPECT_EQ(strbuf_app(&strbuf, 0, STRV("a")), 1);
	log_set_quiet(0, 0);
	strbuf_add(&strbuf, STRV("a"), NULL);
	strbuf_add(&strbuf, STRV("d"), NULL);
	mem_oom(1);
	EXPECT_EQ(strbuf_app(&strbuf, 0, STRV("bc")), 1);
	mem_oom(0);
	EXPECT_EQ(strbuf_app(&strbuf, 0, STRV("bc")), 0);

	{
		strv_t val = strbuf_get(&strbuf, 0);
		EXPECT_STRN(val.data, "abc", val.len);
	}
	{
		strv_t val = strbuf_get(&strbuf, 1);
		EXPECT_STRN(val.data, "d", val.len);
	}

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_sort)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 4, 1, ALLOC_STD);

	strbuf_add(&strbuf, STRV("d"), NULL);
	strbuf_add(&strbuf, STRV("c"), NULL);
	strbuf_add(&strbuf, STRV("bb"), NULL);
	strbuf_add(&strbuf, STRV("a"), NULL);

	EXPECT_NULL(strbuf_sort(NULL));
	EXPECT_PTR(strbuf_sort(&strbuf), &strbuf);

	strv_t val;
	val = strbuf_get(&strbuf, 0);
	EXPECT_STRN(val.data, "a", val.len);
	val = strbuf_get(&strbuf, 1);
	EXPECT_STRN(val.data, "bb", val.len);
	val = strbuf_get(&strbuf, 2);
	EXPECT_STRN(val.data, "c", val.len);
	val = strbuf_get(&strbuf, 3);
	EXPECT_STRN(val.data, "d", val.len);

	strbuf_free(&strbuf);

	END;
}

TEST(strbuf_foreach)
{
	START;

	strbuf_t strbuf = {0};
	strbuf_init(&strbuf, 1, 1, ALLOC_STD);

	uint id = 0;
	strv_t strv;

	strbuf_foreach(&strbuf, id, strv);

	strbuf_add(&strbuf, STRV("abc"), NULL);
	strbuf_add(&strbuf, STRVN("de", 2), NULL);

	strbuf_foreach(&strbuf, id, strv)
	{
		if (id == 0) {
			EXPECT_STRN(strv.data, "abc", strv.len);
		} else {
			EXPECT_STRN(strv.data, "de", strv.len);
		}
	}

	strbuf_free(&strbuf);

	END;
}

STEST(strbuf)
{
	SSTART;

	RUN(strbuf_init_free);
	RUN(strbuf_init_allocation_failure);
	RUN(strbuf_reset);
	RUN(strbuf_add);
	RUN(strbuf_add_off);
	RUN(strbuf_get);
	RUN(strbuf_get_off);
	RUN(strbuf_find);
	RUN(strbuf_set);
	RUN(strbuf_app);
	RUN(strbuf_sort);
	RUN(strbuf_foreach);

	SEND;
}
