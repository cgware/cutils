#include "str.h"

#include "log.h"
#include "mem.h"

str_t strz(size_t size)
{
	char *data = mem_alloc(size);
	if (data != NULL && size > 0) {
		data[0] = '\0';
	}

	return (str_t){
		.data = data,
		.size = size,
		.len  = 0,
	};
}

str_t strn(const char *cstr, size_t len, size_t size)
{
	if (cstr == NULL) {
		return (str_t){0};
	}

	if (len >= size) {
		return (str_t){0};
	}

	char *data = mem_alloc(size);
	if (data != NULL) {
		mem_copy(data, size, cstr, len);
		data[len] = '\0';
	}

	return (str_t){
		.data = data,
		.size = size,
		.len  = len,
	};
}

str_t strv(const char *fmt, va_list args)
{
	str_t str = {0};
	int size  = c_sprintv(NULL, 0, 0, fmt, args);
	if (size < 0) {
		return (str_t){0};
	}

	str.size = (size_t)size + 1;
	str.data = mem_alloc(str.size);
	if (str.data == NULL) {
		return (str_t){0};
	}

	str.len = c_sprintv(str.data, str.size, 0, fmt, args);
	return str;
}

str_t strf(const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	str_t ret = strv(fmt, args);
	va_end(args);
	return ret;
}

void str_free(str_t *str)
{
	if (str == NULL) {
		return;
	}

	mem_free(str->data, str->size);

	str->data = NULL;
	str->size = 0;
	str->len  = 0;
}

void str_zero(str_t *str)
{
	if (str == NULL) {
		return;
	}

	mem_set(str->data, 0, str->size);
	str->len = 0;
}

int str_resize(str_t *str, size_t size)
{
	if (str == NULL) {
		return 1;
	}

	if (size <= str->size) {
		return 0;
	}

	char *data = !str->data && !str->size ? mem_alloc(size) : mem_realloc(str->data, size, str->size);
	if (data == NULL) {
		return 1;
	}

	data[str->len] = '\0';

	str->data = data;
	str->size = size;
	return 0;
}

static int str_reserve(str_t *str, size_t kept, size_t added)
{
	return added >= SIZE_MAX - kept || str_resize(str, kept + added + 1);
}

str_t *str_cat(str_t *str, strv_t src)
{
	if (str == NULL || str->data == NULL || src.data == NULL) {
		return NULL;
	}

	if (str_reserve(str, str->len, src.len)) {
		return NULL;
	}

	mem_copy(str->data + str->len, str->size - str->len, src.data, src.len);
	str->len += src.len;
	str->data[str->len] = '\0';

	return str;
}

cerr_t str_readline(str_t *str, FILE *file)
{
	if (!str || !file || (!str->data && str->size)) {
		return CERR_VAL;
	}

	str->len = 0;
	if (str->data) {
		str->data[0] = '\0';
	}

	int c;
	while ((c = fgetc(file)) != EOF) {
		if (str->len + 1 >= str->size) {
			if (str->size > SIZE_MAX / 2 || str_resize(str, str->size ? str->size * 2 : 128)) {
				return CERR_MEM;
			}
		}

		if (c == '\n' && str->len && str->data[str->len - 1] == '\r') {
			str->len--;
		}

		str->data[str->len++] = (char)c;
		str->data[str->len]   = '\0';
		if (c == '\n') {
			return CERR_OK;
		}
	}

	if (ferror(file)) {
		return CERR_DESC;
	}

	return str->len ? CERR_OK : CERR_END;
}

int str_to_upper(strv_t str, str_t *dst)
{
	if (dst == NULL || str.len >= dst->size) {
		return 1;
	}

	int d = 'a' - 'A';

	char *data = dst->data;
	for (size_t i = 0; i < str.len; i++) {
		data[i] = str.data[i] - (str.data[i] >= 'a' && str.data[i] <= 'z') * d;
	}
	data[str.len] = '\0';
	dst->len      = str.len;
	return 0;
}

static void str_replace_range(str_t *str, size_t start, size_t removed, strv_t replacement)
{
	mem_replace(str->data + start, str->size - start, str->len - start, replacement.data, removed, replacement.len);
	str->len	    = str->len - removed + replacement.len;
	str->data[str->len] = '\0';
}

int str_replace(str_t *str, strv_t from, strv_t to, int *found)
{
	if (str == NULL || from.data == NULL || from.len == 0 || str->len < from.len) {
		return 1;
	}

	if (found) {
		*found = 0;
	}

	for (size_t i = 0; str->len >= from.len && i <= str->len - from.len;) {
		if (to.data == NULL || strv_cmpn(STRVN(&str->data[i], str->len - i), from, from.len)) {
			i++;
			continue;
		}

		if (found) {
			*found = 1;
		}

		size_t kept = str->len - from.len;
		if (kept >= str->size || to.len >= str->size - kept) {
			return 1;
		}

		str_replace_range(str, i, from.len, to);
		i += to.len;
	}

	return 0;
}

int str_replaces(str_t *str, const strv_t *from, const strv_t *to, size_t cnt, int *found)
{
	if (from == NULL || to == NULL) {
		return 1;
	}

	for (size_t i = 0; i < cnt; i++) {
		if (str_replace(str, from[i], to[i], found)) {
			return 1;
		}
	}

	return 0;
}

int str_rreplaces(str_t *str, const strv_t *from, const strv_t *to, size_t cnt)
{
	int found = 0;

	do {
		if (str_replaces(str, from, to, cnt, &found)) {
			return 1;
		}
	} while (found);

	return 0;
}

int str_subreplace(str_t *dst, size_t start, size_t end, strv_t str)
{
	if (dst == NULL || dst->data == NULL || start > end || end > dst->len) {
		return 1;
	}

	size_t removed = end - start;
	size_t kept    = dst->len - removed;
	if (str_reserve(dst, kept, str.len)) {
		return 1;
	}

	str_replace_range(dst, start, removed, str);

	return 0;
}
