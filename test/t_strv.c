#include "strv.h"

#include "log.h"
#include "mem.h"
#include "test.h"

#include <limits.h>

TEST(strv_cstr)
{
	START;

	EXPECT_EQ(strv_cstr(NULL).len, 0);
	EXPECT_EQ(strv_cstr("A").len, 1);

	END;
}

TEST(strv_eq)
{
	START;

	strv_t str = STRV("abc");
	strv_t src = STRV("abc");

	EXPECT_EQ(strv_eq(STRV_NULL, src), 0);
	EXPECT_EQ(strv_eq(STRV_NULL, STRV_NULL), 1);
	EXPECT_EQ(strv_eq(str, src), 1);

	END;
}

TEST(strv_cmp)
{
	START;

	EXPECT_EQ(strv_cmp(STRV_NULL, STRV_NULL), 0);
	EXPECT_EQ(strv_cmp(STRVN("abc", 0), STRV_NULL), 1);
	EXPECT_EQ(strv_cmp(STRVN("abc", 3), STRV_NULL), 1);
	EXPECT_EQ(strv_cmp(STRV_NULL, STRVN("abc", 0)), -1);
	EXPECT_EQ(strv_cmp(STRV_NULL, STRVN("abc", 3)), -1);

	EXPECT_EQ(strv_cmp(STRVN("a", 1), STRVN("a", 1)), 0);
	EXPECT_GT(strv_cmp(STRVN("b", 1), STRVN("a", 1)), 0);
	EXPECT_LT(strv_cmp(STRVN("a", 1), STRVN("b", 1)), 0);
	EXPECT_GT(strv_cmp(STRVN("a", 1), STRVN("b", 0)), 0);
	EXPECT_LT(strv_cmp(STRVN("ac", 2), STRVN("b", 1)), 0);
	EXPECT_LT(strv_cmp(STRVN("ac", 2), STRVN("bcd", 3)), 0);

	END;
}

TEST(strv_cmpn)
{
	START;

	EXPECT_EQ(strv_cmpn(STRV_NULL, STRV_NULL, 0), 0);
	EXPECT_EQ(strv_cmpn(STRVN("abc", 0), STRV_NULL, 0), 1);
	EXPECT_EQ(strv_cmpn(STRV("abc"), STRV_NULL, 0), 1);
	EXPECT_EQ(strv_cmpn(STRV_NULL, STRVN("abc", 0), 0), -1);
	EXPECT_EQ(strv_cmpn(STRV_NULL, STRV("abc"), 0), -1);
	EXPECT_EQ(strv_cmpn(STRV("a"), STRV("a"), 1), 0);
	EXPECT_GT(strv_cmpn(STRV("b"), STRV("a"), 1), 0);
	EXPECT_LT(strv_cmpn(STRV("a"), STRV("b"), 1), 0);
	EXPECT_GT(strv_cmpn(STRV("a"), STRVN("b", 0), 1), 0);
	EXPECT_LT(strv_cmpn(STRV("ac"), STRV("b"), 2), 0);
	EXPECT_LT(strv_cmpn(STRV("ac"), STRV("bcd"), 2), 0);
	EXPECT_EQ(strv_cmpn(STRV("a"), STRVN("b", 0), 0), 0);
	EXPECT_EQ(strv_cmpn(STRV("a"), STRV("b"), 0), 0);
	EXPECT_EQ(strv_cmpn(STRV("b"), STRV("a"), 0), 0);

	END;
}

TEST(strv_skip)
{
	START;

	strv_t view = STRV("a\0b");
	strv_t rest = strv_skip(view, 1);
	EXPECT_PTR(rest.data, view.data + 1);
	EXPECT_EQ(rest.len, 2);
	EXPECT_EQ(strv_skip(view, 3).len, 0);
	EXPECT_NULL(strv_skip(view, 4).data);

	END;
}

TEST(strv_starts_with)
{
	START;

	strv_t view = STRV("a\0b");
	EXPECT_EQ(strv_starts_with(view, STRV("a\0")), 1);
	EXPECT_EQ(strv_starts_with(view, STRV("a\0bc")), 0);

	END;
}

TEST(strv_find)
{
	START;

	const char bytes[] = {'a', '\0', 'b', 'c'};
	strv_t view	   = STRVN(bytes, 3);
	EXPECT_PTR(strv_find(view, STRV("\0b")), bytes + 1);
	EXPECT_PTR(strv_find(view, STRV("")), bytes);
	EXPECT_NULL(strv_find(view, STRV("c")));
	EXPECT_NULL(strv_find(view, STRV("a\0bc")));
	EXPECT_NULL(strv_find(STRV_NULL, STRV("")));
	EXPECT_NULL(strv_find(view, STRV_NULL));

	END;
}

TEST(strv_span)
{
	START;

	EXPECT_EQ(strv_span(STRV("abba!"), STRV("ba")), 4);
	EXPECT_EQ(strv_span(STRV("abc"), STRV_NULL), 0);
	EXPECT_EQ(strv_span(STRV_NULL, STRV("a")), 0);

	END;
}

TEST(strv_cspan)
{
	START;

	EXPECT_EQ(strv_cspan(STRV("abc\0"), STRV("\0")), 3);
	EXPECT_EQ(strv_cspan(STRV("abc"), STRV("x")), 3);
	EXPECT_EQ(strv_cspan(STRV("abc"), STRV("a")), 0);

	END;
}

TEST(strv_to_int)
{
	START;

	int res;

	EXPECT_EQ(strv_to_int(STRV_NULL, NULL), 1);
	EXPECT_EQ(strv_to_int(STRV(""), NULL), 1);
	EXPECT_EQ(strv_to_int(STRV(" "), NULL), 1);
	EXPECT_EQ(strv_to_int(STRV("0 "), NULL), 1);
	EXPECT_EQ(strv_to_int(STRV("0"), &res), 0);
	EXPECT_EQ(res, 0);
	EXPECT_EQ(strv_to_int(STRV("-1"), &res), 0);
	EXPECT_EQ(res, -1);
	EXPECT_EQ(strv_to_int(STRV("01"), &res), 0);
	EXPECT_EQ(res, 1);
	EXPECT_EQ(strv_to_int(STRV("19"), &res), 0);
	EXPECT_EQ(res, 19);
	EXPECT_EQ(strv_to_int(STRV("-"), &res), 1);
	EXPECT_EQ(strv_to_int(STRV("+1"), &res), 1);
	EXPECT_EQ(strv_to_int(STRV("12x"), &res), 1);
	EXPECT_EQ(res, 19);
	EXPECT_EQ(strv_to_int(STRV("-000"), &res), 0);
	EXPECT_EQ(res, 0);
	EXPECT_EQ(strv_to_int(STRVN("123x", 3), NULL), 0);
	END;
}

TEST(strv_to_int_limits)
{
	START;

	char buf[sizeof(int) * CHAR_BIT + 2];
	int res	   = 0;
	size_t len = dputf(DST_BUF(buf), "%d", INT_MAX);
	EXPECT_EQ(strv_to_int(STRVN(buf, len), &res), 0);
	EXPECT_EQ(res, INT_MAX);

	len = dputf(DST_BUF(buf), "%d", INT_MIN);
	EXPECT_EQ(strv_to_int(STRVN(buf, len), &res), 0);
	EXPECT_EQ(res, INT_MIN);

	res = 17;
	len = dputf(DST_BUF(buf), "%u", INT_MAX + 1u);
	EXPECT_EQ(strv_to_int(STRVN(buf, len), &res), 1);
	EXPECT_EQ(res, 17);
	EXPECT_EQ(strv_to_int(STRVN(buf, len), NULL), 1);

	len = dputf(DST_BUF(buf), "-%u", -(INT_MIN + 1) + 2u);
	EXPECT_EQ(strv_to_int(STRVN(buf, len), &res), 1);
	EXPECT_EQ(res, 17);

	len = dputf(DST_BUF(buf), "%d0", INT_MAX);
	EXPECT_EQ(strv_to_int(STRVN(buf, len), &res), 1);
	EXPECT_EQ(res, 17);
	END;
}

TEST(strv_lsplit)
{
	START;

	EXPECT_EQ(strv_lsplit(STRV_NULL, 0, NULL, NULL), 1);

	strv_t l, r;

	EXPECT_EQ(strv_lsplit(STRV(""), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "", l.len);
	EXPECT_NULL(r.data);

	EXPECT_EQ(strv_lsplit(STRV(" "), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "", l.len);
	EXPECT_STRN(r.data, "", r.len);

	EXPECT_EQ(strv_lsplit(STRV("a"), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "a", l.len);
	EXPECT_NULL(r.data);

	EXPECT_EQ(strv_lsplit(STRV("a b"), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "a", l.len);
	EXPECT_STRN(r.data, "b", r.len);

	EXPECT_EQ(strv_lsplit(STRV("a b c"), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "a", l.len);
	EXPECT_STRN(r.data, "b c", r.len);

	END;
}

TEST(strv_rsplit)
{
	START;

	EXPECT_EQ(strv_rsplit(STRV_NULL, 0, NULL, NULL), 1);

	strv_t l, r;

	EXPECT_EQ(strv_rsplit(STRV(""), ' ', &l, &r), 0);
	EXPECT_NULL(l.data);
	EXPECT_STRN(r.data, "", r.len);

	EXPECT_EQ(strv_rsplit(STRV(" "), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "", l.len);
	EXPECT_STRN(r.data, "", r.len);

	EXPECT_EQ(strv_rsplit(STRV("a"), ' ', &l, &r), 0);
	EXPECT_NULL(l.data);
	EXPECT_STRN(r.data, "a", r.len);

	EXPECT_EQ(strv_rsplit(STRV("a b"), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "a", l.len);
	EXPECT_STRN(r.data, "b", r.len);

	EXPECT_EQ(strv_rsplit(STRV("a b c"), ' ', &l, &r), 0);
	EXPECT_STRN(l.data, "a b", l.len);
	EXPECT_STRN(r.data, "c", r.len);

	END;
}

TEST(strv_print)
{
	START;

	strv_t str = STRVN("abc\r\n\t\0", 7);

	char buf[12] = {0};
	EXPECT_EQ(strv_print(STRV_NULL, DST_BUF(buf)), 0);
	EXPECT_EQ(strv_print(str, DST_BUF(buf)), 11);

	EXPECT_STR(buf, "abc\\r\\n\\t\\0");

	END;
}

STEST(strv)
{
	SSTART;
	RUN(strv_cstr);
	RUN(strv_eq);
	RUN(strv_cmp);
	RUN(strv_cmpn);
	RUN(strv_skip);
	RUN(strv_starts_with);
	RUN(strv_find);
	RUN(strv_span);
	RUN(strv_cspan);
	RUN(strv_to_int);
	RUN(strv_to_int_limits);
	RUN(strv_lsplit);
	RUN(strv_rsplit);
	RUN(strv_print);
	SEND;
}
