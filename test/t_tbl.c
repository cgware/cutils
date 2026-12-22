#include "tbl.h"

#include "log.h"
#include "mem.h"
#include "test.h"
#include "test_alloc.h"

TEST(tbl_init_free)
{
	START;

	tbl_t tbl = {0};

	EXPECT_NULL(tbl_init(NULL, 0, 0, 0, ALLOC_STD));
	mem_oom(1);
	EXPECT_NULL(tbl_init(&tbl, 1, 1, 1, ALLOC_STD));
	mem_oom(0);
	EXPECT_PTR(tbl_init(&tbl, 1, 1, 1, ALLOC_STD), &tbl);

	tbl_free(&tbl);
	tbl_free(NULL);

	END;
}

TEST(tbl_init_rows)
{
	START;

	tbl_t tbl = {0};

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);
	uint layout;
	schema_add_layout(&tbl.schema, NULL, 0, &layout);

	EXPECT_EQ(tbl_init_rows(NULL, 0, ALLOC_STD), 1);
	test_alloc_t pool;
	test_alloc_init(&pool, NULL, 0);
	log_set_quiet(0, 1);
	EXPECT_EQ(tbl_init_rows(&tbl, 1, pool.alloc), 1);
	log_set_quiet(0, 0);
	mem_oom(1);
	EXPECT_EQ(tbl_init_rows(&tbl, 1, ALLOC_STD), 1);
	EXPECT_NULL(tbl.rows.data);
	EXPECT_EQ(tbl.rows.cap, 0);
	mem_oom(0);
	log_set_quiet(0, 1);
	tbl.schema.layouts.cnt = 0;
	EXPECT_EQ(tbl_init_rows(&tbl, 1, ALLOC_STD), 1);
	tbl.schema.layouts.cnt = 1;
	EXPECT_EQ(tbl_init_rows(&tbl, 1, ALLOC_STD), 0);
	log_set_quiet(0, 0);

	tbl_free(&tbl);

	END;
}

TEST(tbl_add_row)
{
	START;

	tbl_t tbl = {0};
	uint layout;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);

	uint row;
	EXPECT_NULL(tbl_add_row(NULL, &row));
	mem_oom(1);
	tbl.rows.cnt = tbl.rows.cap;
	EXPECT_NULL(tbl_add_row(&tbl, &row));
	tbl.rows.cnt = 0;
	mem_oom(0);
	EXPECT_NOT_NULL(tbl_add_row(&tbl, &row));
	EXPECT_EQ(row, 0);

	tbl_free(&tbl);

	END;
}

TEST(tbl_set_cell)
{
	START;

	tbl_t tbl = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);

	char val = 0;
	EXPECT_EQ(tbl_set_cell(NULL, row, 0, layout, NULL), 1);
	log_set_quiet(0, 1);
	EXPECT_EQ(tbl_set_cell(&tbl, row, 1, layout, &val), 1);
	EXPECT_EQ(tbl_set_cell(&tbl, tbl.rows.cnt, 0, layout, &val), 1);
	log_set_quiet(0, 0);
	EXPECT_EQ(tbl_set_cell(&tbl, row, 0, layout, &val), 0);

	tbl_free(&tbl);

	END;
}

TEST(tbl_set_cell_str)
{
	START;

	tbl_t tbl = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);

	EXPECT_EQ(tbl_set_cell_str(NULL, row, 0, layout, STRV_NULL), 1);
	log_set_quiet(0, 1);
	EXPECT_EQ(tbl_set_cell_str(&tbl, row, 1, layout, STRV_NULL), 1);
	EXPECT_EQ(tbl_set_cell_str(&tbl, tbl.rows.cnt, 0, layout, STRV_NULL), 1);
	log_set_quiet(0, 0);
	mem_oom(1);
	tbl.strs.used = tbl.strs.size;
	EXPECT_EQ(tbl_set_cell_str(&tbl, row, 0, layout, STRV_NULL), 1);
	tbl.strs.used = 0;
	mem_oom(0);
	EXPECT_EQ(tbl_set_cell_str(&tbl, row, 0, layout, STRV_NULL), 0);
	EXPECT_EQ(tbl_set_cell_str(&tbl, row, 0, layout, STRV(" ")), 0);

	tbl_free(&tbl);

	END;
}

TEST(tbl_set_cell_str_wider_input)
{
	START;

	tbl_t tbl = {0};
	REQUIRE_OK(tbl_init(&tbl, 2, 2, 2, ALLOC_STD) == NULL);
	schema_field_desc_t fields[] = {
		{.name = STRV("a"), .type = SCHEMA_TYPE_STR},
		{.name = STRV("b"), .type = SCHEMA_TYPE_STR},
	};
	REQUIRE_OK(schema_add_fields(&tbl.schema, fields, sizeof(fields)));

	schema_member_desc_t target   = {0, 0};
	schema_member_desc_t source[] = {{1, 0}, {0, 0}};
	uint layout;
	REQUIRE_OK(schema_add_layout(&tbl.schema, &target, sizeof(target), NULL));
	REQUIRE_OK(schema_add_layout(&tbl.schema, source, sizeof(source), &layout));
	REQUIRE_OK(tbl_init_rows(&tbl, 1, ALLOC_STD));

	uint row;
	REQUIRE_OK(tbl_add_row(&tbl, &row) == NULL);
	REQUIRE_OK(tbl_set_cell_str(&tbl, row, 1, layout, STRV("hello")));
	const size_t *cell = tbl_get_cell(&tbl, row, 0);
	REQUIRE_OK(cell == NULL);
	EXPECT(strv_eq(strvbuf_get(&tbl.strs, *cell), STRV("hello")));

	size_t used   = tbl.strs.used;
	size_t offset = *cell;
	mem_oom(1);
	EXPECT_EQ(tbl_set_cell_str(&tbl, row, 0, layout, STRV("ignored")), 0);
	EXPECT_NE(tbl_set_cell_str(&tbl, row, 1, layout, STRV("replacement")), 0);
	mem_oom(0);
	EXPECT_EQ(tbl.strs.used, used);
	EXPECT_EQ(*cell, offset);
	EXPECT_EQ(schema_get_field(&tbl.schema, 0)->len, 5u);
	EXPECT_EQ(schema_get_field(&tbl.schema, 1)->len, 1u);

	int quiet = log_set_quiet(0, 1);
	EXPECT_NE(tbl_set_cell_str(&tbl, row, 2, layout, STRV("invalid column")), 0);
	EXPECT_NE(tbl_set_cell_str(&tbl, row, 0, tbl.schema.layouts.cnt, STRV("invalid layout")), 0);
	log_set_quiet(0, quiet);
	EXPECT_EQ(tbl.strs.used, used);
	EXPECT_EQ(*cell, offset);
	EXPECT_EQ(schema_get_field(&tbl.schema, 0)->len, 5u);
	EXPECT_EQ(schema_get_field(&tbl.schema, 1)->len, 1u);
	tbl_free(&tbl);

	END;
}

TEST(tbl_set_cell_str_invalid_target)
{
	START;

	tbl_t tbl = {0};
	REQUIRE_OK(tbl_init(&tbl, 2, 1, 1, ALLOC_STD) == NULL);
	schema_field_desc_t fields[] = {
		{.name = STRV("id"), .type = SCHEMA_TYPE_INT, .size = sizeof(int)},
		{.name = STRV("s"), .type = SCHEMA_TYPE_STR},
	};
	REQUIRE_OK(schema_add_fields(&tbl.schema, fields, sizeof(fields)));
	schema_member_desc_t members[] = {{0, sizeof(int)}, {1, sizeof(size_t) + 1}};
	REQUIRE_OK(schema_add_layout(&tbl.schema, members, sizeof(members), NULL));
	REQUIRE_OK(tbl_init_rows(&tbl, 1, ALLOC_STD));

	uint row;
	void *data = tbl_add_row(&tbl, &row);
	REQUIRE_OK(data == NULL);
	byte original[sizeof(int) + sizeof(size_t) + 1];
	mem_set(original, 1, sizeof(original));
	mem_copy(data, sizeof(original), original, sizeof(original));

	EXPECT_NE(tbl_set_cell_str(&tbl, row, 0, 0, STRV("invalid integer")), 0);
	EXPECT_NE(tbl_set_cell_str(&tbl, row, 1, 0, STRV("invalid offset")), 0);
	EXPECT_EQ(tbl.strs.used, 0u);
	EXPECT_EQ(mem_cmp(data, original, sizeof(original)), 0);
	EXPECT_EQ(schema_get_field(&tbl.schema, 1)->len, 1u);
	tbl_free(&tbl);

	END;
}

TEST(tbl_set_cell_str_reordered)
{
	START;

	tbl_t tbl = {0};
	REQUIRE_OK(tbl_init(&tbl, 2, 2, 2, ALLOC_STD) == NULL);
	schema_field_desc_t fields[] = {
		{.name = STRV("a"), .type = SCHEMA_TYPE_STR},
		{.name = STRV("b"), .type = SCHEMA_TYPE_STR},
	};
	REQUIRE_OK(schema_add_fields(&tbl.schema, fields, sizeof(fields)));

	schema_member_desc_t target[] = {{0, 0}, {1, 0}};
	schema_member_desc_t source[] = {{1, 0}, {0, 0}};
	uint layout;
	REQUIRE_OK(schema_add_layout(&tbl.schema, target, sizeof(target), NULL));
	REQUIRE_OK(schema_add_layout(&tbl.schema, source, sizeof(source), &layout));
	REQUIRE_OK(tbl_init_rows(&tbl, 1, ALLOC_STD));

	uint row;
	REQUIRE_OK(tbl_add_row(&tbl, &row) == NULL);
	REQUIRE_OK(tbl_set_cell_str(&tbl, row, 1, layout, STRV("x")));
	REQUIRE_OK(tbl_set_cell_str(&tbl, row, 0, layout, STRV("hello")));
	const size_t *a = tbl_get_cell(&tbl, row, 0);
	const size_t *b = tbl_get_cell(&tbl, row, 1);
	REQUIRE_OK(a == NULL || b == NULL);
	EXPECT(strv_eq(strvbuf_get(&tbl.strs, *a), STRV("x")));
	EXPECT(strv_eq(strvbuf_get(&tbl.strs, *b), STRV("hello")));
	EXPECT_EQ(schema_get_field(&tbl.schema, 0)->len, 1u);
	EXPECT_EQ(schema_get_field(&tbl.schema, 1)->len, 5u);
	tbl_free(&tbl);

	END;
}

TEST(tbl_get_cell)
{
	START;

	tbl_t tbl = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);

	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);

	EXPECT_NULL(tbl_get_cell(NULL, row, 0));
	log_set_quiet(0, 1);
	EXPECT_NULL(tbl_get_cell(&tbl, tbl.rows.cnt, 0));
	EXPECT_NULL(tbl_get_cell(&tbl, row, 1));
	log_set_quiet(0, 0);
	EXPECT_NOT_NULL(tbl_get_cell(&tbl, row, 0));

	tbl_free(&tbl);

	END;
}

static int map_fn(tbl_t *tbl, uint row, uint col, const void *data, void *priv)
{
	(void)tbl;
	(void)row;
	(void)col;
	(void)data;
	(void)priv;
	return 0;
}

TEST(tbl_map)
{
	START;

	tbl_t tbl = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);

	EXPECT_EQ(tbl_map(NULL, 0, 0, NULL, NULL), 1);
	EXPECT_EQ(tbl_map(&tbl, 0, 0, map_fn, NULL), 0);

	tbl_free(&tbl);

	END;
}

TEST(tbl_print)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	EXPECT_EQ(tbl_print(NULL, DST_BUF(buf)), 0);
	log_set_quiet(0, 1);
	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 0);
	log_set_quiet(0, 0);

	schema_add_layout(&tbl.schema, NULL, 0, &layout);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 1);
	EXPECT_STRN(buf, "\n", 1);

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_field)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};

	uint layout;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields[] = {
		{STRV("c1"), 0, SCHEMA_TYPE_STR, NULL, 0},
		{STRV("c2"), 0, SCHEMA_TYPE_STR, NULL, 0},
	};
	schema_add_fields(&tbl.schema, fields, sizeof(fields));

	schema_member_desc_t members[] = {
		{0, 1},
		{1, 1},
	};
	schema_add_layout(&tbl.schema, members, sizeof(members), &layout);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 6);
	EXPECT_STR(buf, "c1 c2\n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_row)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 2, 2, 2, ALLOC_STD);

	schema_field_desc_t fields[] = {
		{STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0},
		{STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0},
	};
	schema_add_fields(&tbl.schema, fields, sizeof(fields));

	schema_member_desc_t members[] = {
		{0, 0},
		{1, 0},
	};
	schema_add_layout(&tbl.schema, members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);

	tbl_add_row(&tbl, &row);
	tbl_set_cell_str(&tbl, row, 0, layout, STRV_NULL);
	tbl_set_cell_str(&tbl, row, 1, layout, STRV_NULL);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 4);
	EXPECT_STR(buf,
		   " \n"
		   " \n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_int)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_INT, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	int val = 1;
	tbl_set_cell(&tbl, row, 0, layout, &val);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 10);
	EXPECT_STR(buf,
		   "    \n"
		   "0x01\n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_str_null)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 0};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	tbl_set_cell_str(&tbl, row, 0, layout, STRV_NULL);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 2);
	EXPECT_STR(buf,
		   "\n"
		   "\n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_str)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 0, SCHEMA_TYPE_STR, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 0};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	tbl_set_cell_str(&tbl, row, 0, layout, STRV("v"));

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 4);
	EXPECT_STR(buf,
		   " \n"
		   "v\n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_enum_raw)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_ENUM, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	int val = 1;
	tbl_set_cell(&tbl, row, 0, layout, &val);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 6);
	EXPECT_STR(buf,
		   "\n"
		   "0x01\n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_enum_val)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_val_t vals[] = {
		{0, STRV("ZERO")},
		{1, STRV("ONE")},
	};
	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_ENUM, vals, sizeof(vals)};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	char v = 1;
	tbl_set_cell(&tbl, row, 0, layout, &v);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 10);
	EXPECT_STR(buf,
		   "    \n"
		   "ONE \n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_flag_raw)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_FLAG, NULL, 0};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	char val = 1;
	tbl_set_cell(&tbl, row, 0, layout, &val);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 2);
	EXPECT_STR(buf,
		   "\n"
		   "\n");

	tbl_free(&tbl);

	END;
}

TEST(tbl_print_flag_val)
{
	START;

	tbl_t tbl     = {0};
	char buf[128] = {0};
	uint layout, row;

	tbl_init(&tbl, 1, 1, 1, ALLOC_STD);

	schema_val_t vals[] = {
		{0, STRV("Z")},
		{1, STRV("O")},
	};
	schema_field_desc_t fields = {STRV_NULL, 1, SCHEMA_TYPE_FLAG, vals, sizeof(vals)};
	schema_add_fields(&tbl.schema, &fields, sizeof(fields));

	schema_member_desc_t members = {0, 1};
	schema_add_layout(&tbl.schema, &members, sizeof(members), &layout);
	tbl_init_rows(&tbl, 1, ALLOC_STD);
	tbl_add_row(&tbl, &row);
	char v = 1 << 1;
	tbl_set_cell(&tbl, row, 0, layout, &v);

	EXPECT_EQ(tbl_print(&tbl, DST_BUF(buf)), 4);
	EXPECT_STR(buf,
		   " \n"
		   "O\n");

	tbl_free(&tbl);

	END;
}

STEST(tbl)
{
	SSTART;

	RUN(tbl_init_free);
	RUN(tbl_init_rows);
	RUN(tbl_add_row);
	RUN(tbl_set_cell);
	RUN(tbl_set_cell_str);
	RUN(tbl_set_cell_str_wider_input);
	RUN(tbl_set_cell_str_invalid_target);
	RUN(tbl_set_cell_str_reordered);
	RUN(tbl_get_cell);
	RUN(tbl_map);
	RUN(tbl_print);
	RUN(tbl_print_field);
	RUN(tbl_print_row);
	RUN(tbl_print_int);
	RUN(tbl_print_str_null);
	RUN(tbl_print_str);
	RUN(tbl_print_enum_raw);
	RUN(tbl_print_enum_val);
	RUN(tbl_print_flag_raw);
	RUN(tbl_print_flag_val);

	SEND;
}
