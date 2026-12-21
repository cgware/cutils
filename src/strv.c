#include "strv.h"

#include "mem.h"

#include <limits.h>

strv_t strv_cstr(const char *cstr)
{
	if (cstr == NULL) {
		return STRV_NULL;
	}

	strv_t strv = {
		.data = cstr,
		.len  = 0,
	};

	while (*cstr++) {
		strv.len++;
	}

	return strv;
}

int strv_eq(strv_t l, strv_t r)
{
	if (!l.data != !r.data || l.len != r.len) {
		return 0;
	}

	if (l.data == NULL && l.len == 0) {
		return 1;
	}

	return mem_cmp(l.data, r.data, l.len) == 0;
}

#define MIN(a, b) ((a) < (b) ? (a) : (b))

int strv_cmp(strv_t l, strv_t r)
{
	if (l.data == NULL && r.data == NULL) {
		return 0;
	} else if (l.data == NULL) {
		return -1;
	} else if (r.data == NULL) {
		return 1;
	}

	int ret = mem_cmp(l.data, r.data, MIN(l.len, r.len));

	if (ret != 0 || l.len == r.len) {
		return ret;
	}

	return l.len < r.len ? -1 : 1;
}

int strv_cmpn(strv_t l, strv_t r, size_t len)
{
	if (l.data == NULL && r.data == NULL) {
		return 0;
	} else if (l.data == NULL) {
		return -1;
	} else if (r.data == NULL) {
		return 1;
	}

	int ret = mem_cmp(l.data, r.data, MIN(MIN(l.len, r.len), len));

	if (ret != 0 || (l.len >= len && r.len >= len)) {
		return ret;
	}

	return l.len < r.len ? -1 : 1;
}

strv_t strv_skip(strv_t str, size_t count)
{
	if (!str.data || count > str.len) {
		return STRV_NULL;
	}

	return STRVN(str.data + count, str.len - count);
}

int strv_starts_with(strv_t str, strv_t prefix)
{
	return str.data && prefix.data && prefix.len <= str.len && mem_cmp(str.data, prefix.data, prefix.len) == 0;
}

const char *strv_find(strv_t str, strv_t needle)
{
	if (!str.data || !needle.data || needle.len > str.len) {
		return NULL;
	}

	if (!needle.len) {
		return str.data;
	}

	for (size_t i = 0; i <= str.len - needle.len; i++) {
		if (str.data[i] == needle.data[0] && mem_cmp(str.data + i, needle.data, needle.len) == 0) {
			return str.data + i;
		}
	}

	return NULL;
}

static size_t span(strv_t str, strv_t chars, int accept)
{
	size_t len = chars.data ? chars.len : 0;
	size_t i   = 0;
	while (str.data && i < str.len) {
		size_t j = 0;
		while (j < len && chars.data[j] != str.data[i]) {
			j++;
		}
		if ((j < len) != accept) {
			break;
		}
		i++;
	}

	return i;
}

size_t strv_span(strv_t str, strv_t accept)
{
	return span(str, accept, 1);
}

size_t strv_cspan(strv_t str, strv_t reject)
{
	return span(str, reject, 0);
}

int strv_to_int(strv_t str, int *res)
{
	if (str.data == NULL || str.len == 0) {
		return 1;
	}

	int negative = str.data[0] == '-';
	size_t i     = negative ? 1 : 0;
	if (i == str.len) {
		return 1;
	}

	/* Accumulate negatively so INT_MIN never needs a positive counterpart. */
	int limit = negative ? INT_MIN : -INT_MAX;
	int acc	  = 0;
	for (; i < str.len; i++) {
		if (str.data[i] < '0' || '9' < str.data[i]) {
			return 1;
		}

		int digit = str.data[i] - '0';
		if (acc < (limit + digit) / 10) {
			return 1;
		}

		acc = acc * 10 - digit;
	}

	if (res != NULL) {
		*res = negative ? acc : -acc;
	}

	return 0;
}

int strv_lsplit(strv_t str, char c, strv_t *l, strv_t *r)
{
	if (str.data == NULL) {
		return 1;
	}

	size_t split = 0;

	while (split < str.len && str.data[split] != c) {
		split++;
	}

	if (l) {
		*l = STRVN(str.data, split);
	}

	if (r) {
		*r = split < str.len ? STRVN(&str.data[split + 1], str.len - split - 1) : STRV_NULL;
	}

	return 0;
}

int strv_rsplit(strv_t str, char c, strv_t *l, strv_t *r)
{
	if (str.data == NULL) {
		return 1;
	}

	size_t split = str.len;

	while (split > 0 && str.data[split - 1] != c) {
		split--;
	}

	if (l) {
		*l = split > 0 ? STRVN(str.data, split - 1) : STRV_NULL;
	}

	if (r) {
		*r = STRVN(&str.data[split], str.len - split);
	}

	return 0;
}

size_t strv_print(strv_t str, dst_t dst)
{
	if (str.data == NULL) {
		return 0;
	}

	size_t off = dst.off;

	for (size_t i = 0; i < str.len; i++) {
		const char c = str.data[i];
		switch (c) {
		case '\t': dst.off += dputs(dst, STRV("\\t")); break;
		case '\n': dst.off += dputs(dst, STRV("\\n")); break;
		case '\r': dst.off += dputs(dst, STRV("\\r")); break;
		case '\0': dst.off += dputs(dst, STRV("\\0")); break;
		default: dst.off += dputf(dst, "%c", c); break;
		}
	}

	return dst.off - off;
}
