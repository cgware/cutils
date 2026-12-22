#include "schema.h"

#include "log.h"
#include "mem.h"
#include "test.h"
#include "test_alloc.h"

#include <limits.h>

TEST(schema_init_free)
{
	START;

	schema_t schema = {0};

	EXPECT_NULL(schema_init(NULL, 1, 1, 1, ALLOC_STD));
	mem_oom(1);
	EXPECT_NULL(schema_init(&schema, 1, 1, 1, ALLOC_STD));
	mem_oom(0);
	EXPECT_PTR(schema_init(&schema, 1, 1, 1, ALLOC_STD), &schema);

	schema_free(&schema);
	schema_free(NULL);

	END;
}

TEST(schema_init_capacity_overflow)
{
	START;

	test_alloc_t pool;
	test_alloc_init(&pool, NULL, 0);
	schema_t schema = {0};
	EXPECT_NULL(schema_init(&schema, 1, UINT_MAX / 8 + 1, 1, pool.alloc));
	EXPECT_EQ(pool.calls, 0u);

#if SIZE_MAX == UINT_MAX
	const uint max_layouts = SIZE_MAX / (sizeof(u64) + sizeof(size_t)) / 8;
	EXPECT_NULL(schema_init(&schema, 1, max_layouts + 1, 1, pool.alloc));
	EXPECT_EQ(pool.calls, 0u);
#else
	const uint max_layouts = UINT_MAX / 8;
#endif

	pool.fail_at = 1;
	EXPECT_NULL(schema_init(&schema, 1, max_layouts, 1, pool.alloc));
	EXPECT_EQ(pool.calls, 1u);

	END;
}

TEST(schema_init_allocation_failure)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(1024)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	schema_t schema = {0};

	EXPECT_PTR(schema_init(&schema, 1, 1, 1, pool.alloc), &schema);
	size_t calls = pool.calls;
	EXPECT(calls > 0);
	schema_free(&schema);
	EXPECT(test_alloc_clean(&pool));

	for (size_t i = 1; i <= calls; i++) {
		pool.fail_at = pool.calls + i;
		EXPECT_NULL(schema_init(&schema, 1, 1, 1, pool.alloc));
		EXPECT_NULL(schema.fields.data);
		EXPECT_NULL(schema.layouts.data);
		EXPECT_NULL(schema.members.data);
		EXPECT_NULL(schema.vals.data);
		EXPECT_NULL(schema.field_maps.data);
		EXPECT_NULL(schema.strs.data);
		EXPECT(test_alloc_clean(&pool));

		pool.fail_at = 0;
		EXPECT_PTR(schema_init(&schema, 1, 1, 1, pool.alloc), &schema);
		schema_free(&schema);
		EXPECT(test_alloc_clean(&pool));
	}

	END;
}

TEST(schema_add_fields)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_INT, NULL, 0};

	EXPECT_EQ(schema_add_fields(NULL, NULL, 0), 1);
	mem_oom(1);
	schema.strs.used = schema.strs.size;
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 1);
	schema.strs.used  = 0;
	schema.fields.cnt = schema.fields.cap;
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 1);
	schema.fields.cnt = 0;
	mem_oom(0);
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 0);

	const schema_field_t *f = schema_get_field(&schema, 0);
	EXPECT_EQ(f->len, 2);

	schema_field_desc_t fields2 = {STRV("field"), 0, SCHEMA_TYPE_INT, NULL, 0};
	EXPECT_EQ(schema_add_fields(&schema, &fields2, sizeof(fields2)), 0);
	f = schema_get_field(&schema, 1);
	EXPECT_EQ(f->len, 5);

	schema_free(&schema);

	END;
}

TEST(schema_add_fields_count_overflow)
{
	START;

	schema_t schema		  = {.fields.cnt = UINT_MAX};
	schema_field_desc_t field = {.name = STRV("field"), .size = 1, .type = SCHEMA_TYPE_INT};
	EXPECT_NE(schema_add_fields(&schema, &field, sizeof(field)), 0);
	EXPECT_EQ(schema.fields.cnt, UINT_MAX);
	EXPECT_EQ(schema.strs.used, 0u);

	END;
}

TEST(schema_add_fields_size_overflow)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 1, 1, 1, ALLOC_STD) == NULL);
	schema_field_desc_t field = {.name = STRV("field"), .size = SIZE_MAX / 2, .type = SCHEMA_TYPE_INT};
	EXPECT_NE(schema_add_fields(&schema, &field, sizeof(field)), 0);
	EXPECT_EQ(schema.fields.cnt, 0u);
	EXPECT_EQ(schema.strs.used, 0u);
	schema_free(&schema);

	END;
}

#if SIZE_MAX > UINT_MAX
TEST(schema_add_fields_value_overflow)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 1, 1, 1, ALLOC_STD) == NULL);
	schema_val_t val	  = {1, STRV("one")};
	schema_field_desc_t field = {STRV("field"), sizeof(val.val), SCHEMA_TYPE_ENUM, &val, ((size_t)UINT_MAX + 1) * sizeof(val)};
	EXPECT_NE(schema_add_fields(&schema, &field, sizeof(field)), 0);
	EXPECT_EQ(schema.fields.cnt, 0u);
	EXPECT_EQ(schema.strs.used, 0u);
	EXPECT_EQ(schema.vals.used, 0u);

	field.vals_size	 = sizeof(val);
	schema.vals.used = (size_t)UINT_MAX + 1;
	EXPECT_NE(schema_add_fields(&schema, &field, sizeof(field)), 0);
	EXPECT_EQ(schema.fields.cnt, 0u);
	EXPECT_EQ(schema.strs.used, 0u);
	EXPECT_EQ(schema.vals.used, (size_t)UINT_MAX + 1);
	schema.vals.used = 0;
	schema_free(&schema);

	END;
}
#endif

TEST(schema_add_fields_str)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0};

	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 0);

	schema_free(&schema);

	END;
}

TEST(schema_add_fields_enum)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 3, 1, 2, ALLOC_STD);

	schema_val_t vals[]	   = {{0, STRV_NULL}};
	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_ENUM, vals, sizeof(vals)};

	mem_oom(1);
	schema.vals.used = schema.vals.size;
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 1);
	EXPECT_EQ(schema.fields.cnt, 0u);
	EXPECT_EQ(schema.strs.used, 0u);
	EXPECT_EQ(schema.vals.used, schema.vals.size);
	schema.vals.used = 0;
	schema.strs.used = schema.strs.size - sizeof(size_t);
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 1);
	EXPECT_EQ(schema.fields.cnt, 0u);
	EXPECT_EQ(schema.strs.used, schema.strs.size - sizeof(size_t));
	EXPECT_EQ(schema.vals.used, 0u);
	schema.strs.used = 0;
	mem_oom(0);
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 0);

	fields.size = sizeof(vals[0].val) + 1;
	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 1);

	schema_free(&schema);

	END;
}

TEST(schema_add_fields_enum_label_failure)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 3, 1, 3, ALLOC_STD) == NULL);
	schema_val_t vals[]	     = {{1, STRV("one")}, {2, STRV("a label long enough to require buffer growth")}};
	schema_field_desc_t fields[] = {
		{STRV("first"), sizeof(u8), SCHEMA_TYPE_ENUM, vals, sizeof(vals[0])},
		{STRV("mode"), sizeof(u8), SCHEMA_TYPE_ENUM, vals, sizeof(vals)},
		{STRV("last"), sizeof(u8), SCHEMA_TYPE_INT, NULL, 0},
	};

	mem_oom(1);
	int status = schema_add_fields(&schema, fields, sizeof(fields));
	mem_oom(0);

	EXPECT_EQ(status, 1);
	EXPECT_EQ(schema.fields.cnt, 2u);
	EXPECT_EQ(schema.strs.used, 3 * sizeof(size_t) + fields[0].name.len + vals[0].str.len + fields[2].name.len);
	EXPECT_EQ(schema.vals.used, sizeof(u8) + sizeof(size_t));
	const schema_field_t *first = schema_get_field(&schema, 0);
	const schema_field_t *last  = schema_get_field(&schema, 1);
	EXPECT(first && first->vals_cnt == 1 && strv_eq(schema_get_str(&schema, first->name), fields[0].name));
	EXPECT(last && strv_eq(schema_get_str(&schema, last->name), fields[2].name));

	size_t strs_used = schema.strs.used;
	size_t vals_used = schema.vals.used;
	REQUIRE_OK(schema_add_fields(&schema, &fields[1], sizeof(fields[1])));
	EXPECT_EQ(schema.fields.cnt, 3u);
	const schema_field_t *mode = schema_get_field(&schema, 2);
	EXPECT(mode && mode->name == strs_used && mode->vals == vals_used);
	EXPECT(mode && mode->vals_cnt == 2 && mode->len == vals[1].str.len);
	schema_free(&schema);

	END;
}

TEST(schema_add_fields_flag_value_failure)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 1, 1, 2, ALLOC_STD) == NULL);
	schema_val_t vals[]	  = {{0, STRV("one")}, {1, STRV("two")}};
	schema_field_desc_t field = {STRV("flags"), 0, SCHEMA_TYPE_FLAG, vals, sizeof(vals)};
	size_t used		  = schema.vals.size - sizeof(u8) - sizeof(size_t);
	schema.vals.used	  = used;

	mem_oom(1);
	int status = schema_add_fields(&schema, &field, sizeof(field));
	mem_oom(0);

	EXPECT_EQ(status, 1);
	EXPECT_EQ(schema.fields.cnt, 0u);
	EXPECT_EQ(schema.strs.used, 0u);
	EXPECT_EQ(schema.vals.used, used);

	REQUIRE_OK(schema_add_fields(&schema, &field, sizeof(field)));
	EXPECT_EQ(schema.fields.cnt, 1u);
	EXPECT_EQ(schema.vals.used, used + 2 * (sizeof(u8) + sizeof(size_t)));
	schema_free(&schema);

	END;
}

TEST(schema_add_fields_flag)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_FLAG, NULL, 0};

	EXPECT_EQ(schema_add_fields(&schema, &fields, sizeof(fields)), 0);

	schema_free(&schema);

	END;
}

TEST(schema_get_field)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	EXPECT_NULL(schema_get_field(NULL, 0));
	log_set_quiet(0, 1);
	EXPECT_NULL(schema_get_field(&schema, schema.fields.cnt));
	log_set_quiet(0, 0);
	EXPECT_NOT_NULL(schema_get_field(&schema, 0));

	schema_free(&schema);

	END;
}

TEST(schema_add_layout)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 4, 4, 3, ALLOC_STD);

	uint layout;
	EXPECT_EQ(schema_add_layout(NULL, NULL, 0, NULL), 1);
	mem_oom(1);
	schema.layouts.cnt = schema.layouts.cap;
	EXPECT_EQ(schema_add_layout(&schema, NULL, 0, &layout), 1);
	schema.layouts.cnt = 0;
	mem_oom(0);
	EXPECT_EQ(schema_add_layout(&schema, NULL, 0, &layout), 0);

	schema_member_desc_t members[] = {
		{0, sizeof(int)},
		{1, 0},
	};

	log_set_quiet(0, 1);
	EXPECT_EQ(schema_add_layout(&schema, members, sizeof(members), &layout), 1);
	log_set_quiet(0, 0);

	schema_field_desc_t fields[] = {
		{STRV_NULL, 1, SCHEMA_TYPE_INT, NULL, 0},
		{STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0},
	};
	schema_add_fields(&schema, fields, sizeof(fields));

	mem_oom(1);
	schema.members.cnt = schema.members.cap;
	EXPECT_EQ(schema_add_layout(&schema, members, sizeof(members), &layout), 1);
	schema.members.cnt    = 0;
	schema.field_maps.cnt = schema.field_maps.cap;
	EXPECT_EQ(schema_add_layout(&schema, members, sizeof(members), &layout), 1);
	schema.field_maps.cnt = 0;
	mem_oom(0);
	EXPECT_EQ(schema_add_layout(&schema, members, sizeof(members), &layout), 0);

	schema_free(&schema);

	END;
}

TEST(schema_add_layout_count_overflow)
{
	START;

	test_alloc_t pool;
	test_alloc_init(&pool, NULL, 0);
	schema_t schema		    = {.members.cnt = UINT_MAX, .layouts.alloc = pool.alloc};
	schema_member_desc_t member = {0, 1};
	uint layout		    = 42;
	EXPECT_NE(schema_add_layout(&schema, &member, sizeof(member), &layout), 0);
	EXPECT_EQ(layout, 42u);
	EXPECT_EQ(pool.calls, 0u);
	EXPECT_EQ(schema.members.cnt, UINT_MAX);
	EXPECT_EQ(schema.layouts.cnt, 0u);
	EXPECT_EQ(schema.field_maps.cnt, 0u);

	END;
}

TEST(schema_add_layout_string_sizes)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 2, 1, 2, ALLOC_STD) == NULL);
	schema_field_desc_t fields[] = {
		{.name = STRV("name"), .type = SCHEMA_TYPE_STR},
		{.name = STRV("code"), .type = SCHEMA_TYPE_STR},
	};
	REQUIRE_OK(schema_add_fields(&schema, fields, sizeof(fields)));

	schema_member_desc_t members[] = {{0, 0}, {1, 3}};
	uint layout;
	REQUIRE_OK(schema_add_layout(&schema, members, sizeof(members), &layout));
	const schema_member_t *name = schema_get_member(&schema, layout, 0);
	const schema_member_t *code = schema_get_member(&schema, layout, 1);
	REQUIRE_OK(name == NULL || code == NULL);
	EXPECT_EQ(name->size, sizeof(size_t));
	EXPECT_EQ(code->off, sizeof(size_t));
	EXPECT_EQ(code->size, 3u);
	EXPECT_EQ(schema_get_layout(&schema, layout)->size, sizeof(size_t) + 3);
	schema_free(&schema);

	END;
}

TEST(schema_add_layout_size_overflow)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 1, 1, 1, ALLOC_STD) == NULL);
	schema_field_desc_t field = {.name = STRV("field"), .size = 1, .type = SCHEMA_TYPE_INT};
	REQUIRE_OK(schema_add_fields(&schema, &field, sizeof(field)));
	schema_member_desc_t members[] = {{0, 1}, {0, SIZE_MAX}};
	uint layout		       = 42;
	EXPECT_NE(schema_add_layout(&schema, members, sizeof(members), &layout), 0);
	EXPECT_EQ(layout, 42u);
	EXPECT_EQ(schema.layouts.cnt, 0u);
	EXPECT_EQ(schema.members.cnt, 0u);
	EXPECT_EQ(schema.field_maps.cnt, 0u);

	members[1].size = 1;
	REQUIRE_OK(schema_add_layout(&schema, members, sizeof(members), &layout));
	EXPECT_EQ(layout, 0u);
	EXPECT_EQ(schema_get_layout(&schema, layout)->size, 2u);
	schema_free(&schema);

	END;
}

TEST(schema_get_layout)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	uint layout;
	schema_add_layout(&schema, NULL, 0, &layout);

	EXPECT_NULL(schema_get_layout(NULL, schema.layouts.cnt));
	log_set_quiet(0, 1);
	EXPECT_NULL(schema_get_layout(&schema, schema.layouts.cnt));
	log_set_quiet(0, 0);
	EXPECT_NOT_NULL(schema_get_layout(&schema, layout));

	schema_free(&schema);

	END;
}

TEST(schema_map_layout_drop)
{
	START;

	schema_t schema = {0};
	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_add_layout(&schema, NULL, 0, NULL);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, 1};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	schema_free(&schema);

	END;
}

TEST(schema_get_member)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout, next;
	schema_member_desc_t members = {0, 1};
	REQUIRE_OK(schema_add_layout(&schema, &members, sizeof(members), &layout));
	REQUIRE_OK(schema_add_layout(&schema, &members, sizeof(members), &next));

	EXPECT_NULL(schema_get_member(NULL, schema.layouts.cnt, schema.members.cnt));
	log_set_quiet(0, 1);
	EXPECT_NULL(schema_get_member(&schema, schema.layouts.cnt, schema.members.cnt));
	EXPECT_NULL(schema_get_member(&schema, layout, 1));
	EXPECT_NULL(schema_get_member(&schema, next, UINT_MAX));
	log_set_quiet(0, 0);
	EXPECT_NOT_NULL(schema_get_member(&schema, layout, 0));
	EXPECT_NOT_NULL(schema_get_member(&schema, next, 0));

	schema_free(&schema);

	END;
}

TEST(schema_get_str)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	EXPECT_NULL(schema_get_str(NULL, schema.strs.size).data);

	schema_free(&schema);

	END;
}

TEST(schema_set_val)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, sizeof(int), SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout, next;
	schema_member_desc_t members = {0, sizeof(int)};
	REQUIRE_OK(schema_add_layout(&schema, &members, sizeof(members), &layout));
	REQUIRE_OK(schema_add_layout(&schema, &members, sizeof(members), &next));

	int data = 0;
	int val	 = 1;

	EXPECT_EQ(schema_set_val(NULL, schema.layouts.cnt, 1, NULL, NULL), 1);
	log_set_quiet(0, 1);
	EXPECT_EQ(schema_set_val(&schema, schema.layouts.cnt, 1, NULL, NULL), 1);
	EXPECT_EQ(schema_set_val(&schema, layout, 1, &data, &val), 1);
	EXPECT_EQ(data, 0);
	EXPECT_EQ(schema_set_val(&schema, next, UINT_MAX, &data, &val), 1);
	EXPECT_EQ(data, 0);
	log_set_quiet(0, 0);
	EXPECT_EQ(schema_set_val(&schema, layout, 0, NULL, NULL), 1);
	EXPECT_EQ(schema_set_val(&schema, layout, 0, &data, &val), 0);
	EXPECT_EQ(data, val);
	val = 2;
	EXPECT_EQ(schema_set_val(&schema, next, 0, &data, &val), 0);
	EXPECT_EQ(data, val);

	arr_reset(&schema.field_maps, 1);
	val = 3;
	log_set_quiet(0, 1);
	EXPECT_EQ(schema_set_val(&schema, next, 0, &data, &val), 1);
	log_set_quiet(0, 0);
	EXPECT_EQ(data, 2);

	schema_free(&schema);

	END;
}

TEST(schema_set_val_oversized_source)
{
	START;

	schema_t schema = {0};
	REQUIRE_OK(schema_init(&schema, 1, 2, 1, ALLOC_STD) == NULL);
	schema_field_desc_t field = {.name = STRV("id"), .size = sizeof(u16), .type = SCHEMA_TYPE_INT};
	REQUIRE_OK(schema_add_fields(&schema, &field, sizeof(field)));
	schema_member_desc_t target = {0, sizeof(u8)};
	schema_member_desc_t source = {0, sizeof(u16)};
	uint layout;
	REQUIRE_OK(schema_add_layout(&schema, &target, sizeof(target), NULL));
	REQUIRE_OK(schema_add_layout(&schema, &source, sizeof(source), &layout));

	u8 data	  = 7;
	u16 value = 256;
	EXPECT_NE(schema_set_val(&schema, layout, 0, &data, &value), 0);
	EXPECT_EQ(data, 7);
	schema_free(&schema);

	END;
}

TEST(schema_set_val_drop)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, sizeof(int), SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	log_set_quiet(0, 1);
	schema_add_layout(&schema, NULL, 0, &layout);
	log_set_quiet(0, 0);

	schema_member_desc_t members = {0, sizeof(int)};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	int data = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(schema_set_val(&schema, 0, 0, &data, NULL), 1);
	log_set_quiet(0, 0);
	EXPECT_EQ(schema_set_val(&schema, layout, 0, &data, NULL), 0);

	schema_free(&schema);

	END;
}

TEST(schema_get_val)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	log_set_quiet(0, 1);
	EXPECT_NULL(schema_get_val(&schema, 1, NULL));
	log_set_quiet(0, 0);

	schema_field_desc_t fields = {STRV_NULL, sizeof(int), SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, sizeof(int)};
	schema_add_layout(&schema, &members, sizeof(members), &layout);
	REQUIRE_OK(schema_add_layout(&schema, &members, sizeof(members), NULL));

	int data = 1;

	EXPECT_NULL(schema_get_val(NULL, 1, NULL));
	log_set_quiet(0, 1);
	EXPECT_NULL(schema_get_val(&schema, 1, &data));
	log_set_quiet(0, 0);
	EXPECT_NULL(schema_get_val(&schema, 0, NULL));
	EXPECT_PTR(schema_get_val(&schema, 0, &data), &data);

	schema_free(&schema);

	END;
}

TEST(schema_print_val)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, sizeof(int), SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, sizeof(int)};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	EXPECT_EQ(schema_print_val(NULL, schema.layouts.cnt, 1, NULL, DST_NONE()), 0);
	log_set_quiet(0, 1);
	EXPECT_EQ(schema_print_val(&schema, schema.layouts.cnt, 1, NULL, DST_NONE()), 0);
	EXPECT_EQ(schema_print_val(&schema, layout, 1, NULL, DST_NONE()), 0);
	schema_member_t *m = (schema_member_t *)schema_get_member(&schema, layout, 0);
	uint tmp_def	   = m->field;
	m->field	   = schema.fields.cnt;
	EXPECT_EQ(schema_print_val(&schema, layout, 0, NULL, DST_NONE()), 0);
	m->field = tmp_def;
	log_set_quiet(0, 0);
	EXPECT_EQ(schema_print_val(&schema, layout, 0, NULL, DST_NONE()), 0);

	schema_free(&schema);

	END;
}

TEST(schema_print_val_int)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, sizeof(int), SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, sizeof(int)};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	int val = 1;

	char buf[256] = {0};

	EXPECT_EQ(schema_print_val(&schema, layout, 0, &val, DST_BUF(buf)), 10);
	EXPECT_STR(buf, "0x00000001");

	schema_free(&schema);

	END;
}

TEST(schema_print_val_enum)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_val_t vals[] = {
		{0, STRV("val0")},
		{1, STRV("val1")},
	};
	schema_field_desc_t fields = {STRV_NULL, sizeof(int), SCHEMA_TYPE_ENUM, vals, sizeof(vals)};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, sizeof(int)};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	int val = 1;

	char buf[256] = {0};

	EXPECT_EQ(schema_print_val(&schema, layout, 0, &val, DST_BUF(buf)), 4);
	EXPECT_STR(buf, "val1");

	val = 2;
	EXPECT_EQ(schema_print_val(&schema, layout, 0, &val, DST_BUF(buf)), 10);
	EXPECT_STR(buf, "0x00000002");

	schema_free(&schema);

	END;
}

TEST(schema_print_val_flag)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_val_t vals[] = {
		{0, STRV("val0")},
		{1, STRV("val1")},
	};
	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_FLAG, vals, sizeof(vals)};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, 8};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	u8 val = 1 << 1;

	char buf[256] = {0};

	EXPECT_EQ(schema_print_val(&schema, layout, 0, &val, DST_BUF(buf)), 4);
	EXPECT_STR(buf, "val1");

	schema_free(&schema);

	END;
}

TEST(schema_print_data)
{
	START;

	schema_t schema = {0};

	schema_init(&schema, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV("field"), sizeof(int), SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&schema, &fields, sizeof(fields));

	uint layout;
	schema_member_desc_t members = {0, sizeof(int)};
	schema_add_layout(&schema, &members, sizeof(members), &layout);

	int data = 1;

	char buf[256] = {0};

	EXPECT_EQ(schema_print_data(NULL, schema.layouts.cnt, NULL, DST_NONE()), 0);
	log_set_quiet(0, 1);
	EXPECT_EQ(schema_print_data(&schema, schema.layouts.cnt, NULL, DST_NONE()), 0);
	log_set_quiet(0, 0);
	EXPECT_EQ(schema_print_data(&schema, layout, NULL, DST_NONE()), 0);
	EXPECT_EQ(schema_print_data(&schema, layout, &data, DST_BUF(buf)), 18);
	EXPECT_STR(buf, "field: 0x00000001\n")

	REQUIRE_OK(schema_add_layout(&schema, &members, sizeof(members), &layout));
	EXPECT_EQ(schema_print_data(&schema, layout, &data, DST_BUF(buf)), 18);
	EXPECT_STR(buf, "field: 0x00000001\n")

	schema_free(&schema);

	END;
}

STEST(schema)
{
	SSTART;

	RUN(schema_init_free);
	RUN(schema_init_capacity_overflow);
	RUN(schema_init_allocation_failure);
	RUN(schema_add_fields);
	RUN(schema_add_fields_count_overflow);
	RUN(schema_add_fields_size_overflow);
#if SIZE_MAX > UINT_MAX
	RUN(schema_add_fields_value_overflow);
#endif
	RUN(schema_add_fields_str);
	RUN(schema_add_fields_enum);
	RUN(schema_add_fields_enum_label_failure);
	RUN(schema_add_fields_flag_value_failure);
	RUN(schema_add_fields_flag);
	RUN(schema_get_field);
	RUN(schema_add_layout);
	RUN(schema_add_layout_count_overflow);
	RUN(schema_add_layout_string_sizes);
	RUN(schema_add_layout_size_overflow);
	RUN(schema_get_layout);
	RUN(schema_map_layout_drop);
	RUN(schema_get_member);
	RUN(schema_get_str);
	RUN(schema_set_val);
	RUN(schema_set_val_oversized_source);
	RUN(schema_set_val_drop);
	RUN(schema_get_val);
	RUN(schema_print_val);
	RUN(schema_print_val_int);
	RUN(schema_print_val_enum);
	RUN(schema_print_val_flag);
	RUN(schema_print_data);

	SEND;
}
