#include "strvbuf.h"

#include "checked_size.h"
#include "log.h"
#include "mem.h"

strvbuf_t *strvbuf_init(strvbuf_t *buf, uint cap, size_t len, alloc_t alloc)
{
	size_t bytes;
	if (buf == NULL || len > SIZE_MAX - sizeof(size_t) || size_mul_checked(cap, sizeof(size_t) + len, &bytes)) {
		return NULL;
	}

	if (buf_init(buf, bytes, alloc) == NULL) {
		log_error("cutils.strvbuf", "failed to initialize buffer");
		return NULL;
	}

	return buf;
}

void strvbuf_free(strvbuf_t *buf)
{
	buf_free(buf);
}

void strvbuf_reset(strvbuf_t *buf, size_t used)
{
	buf_reset(buf, used);
}

int strvbuf_add(strvbuf_t *buf, strv_t strv, size_t *off)
{
	if (buf == NULL) {
		return 1;
	}

	size_t used = buf->used;

	if (buf_add(buf, sizeof(size_t), &strv.len, off)) {
		log_error("cutils.strvbuf", "failed to add size");
		return 1;
	}

	if (buf_add_str(buf, strv, NULL)) {
		buf_reset(buf, used);
		log_error("cutils.strvbuf", "failed to add string: %zu", strv.len);
		return 1;
	}

	return 0;
}

strv_t strvbuf_get(const strvbuf_t *buf, size_t off)
{
	if (buf == NULL) {
		return STRV_NULL;
	}

	const void *data = buf_read(buf, sizeof(size_t), &off);
	if (data == NULL) {
		log_error("cutils.strvbuf", "failed to get string");
		return STRV_NULL;
	}

	size_t len;
	mem_copy(&len, sizeof(len), data, sizeof(len));
	if (len > buf->used - off) {
		return STRV_NULL;
	}

	return STRVN((const char *)buf->data + off, len);
}

int strvbuf_set(strvbuf_t *buf, size_t off, strv_t strv)
{
	if (buf == NULL) {
		return 1;
	}

	strv_t current = strvbuf_get(buf, off);
	if (!current.data) {
		return 1;
	}

	if (buf_replace(buf, off + sizeof(size_t), strv.data, current.len, strv.len) == NULL) {
		log_error("cutils.strvbuf", "failed to set string: '%.*s'", strv.len, strv.data);
		return 1;
	}

	buf_set(buf, off, sizeof(strv.len), &strv.len);

	return 0;
}

int strvbuf_app(strvbuf_t *buf, size_t off, strv_t strv)
{
	if (buf == NULL) {
		return 1;
	}

	strv_t current = strvbuf_get(buf, off);
	if (!current.data) {
		return 1;
	}

	if (buf_replace(buf, off + sizeof(size_t) + current.len, strv.data, 0, strv.len) == NULL) {
		log_error("cutils.strvbuf", "failed to append string: '%.*s'", strv.len, strv.data);
		return 1;
	}

	size_t len = current.len + strv.len;
	buf_set(buf, off, sizeof(len), &len);

	return 0;
}
