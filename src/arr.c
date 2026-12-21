#include "arr.h"

#include "checked_size.h"
#include "log.h"
#include "mem.h"

#include <limits.h>

arr_t *arr_init(arr_t *arr, uint cap, size_t size, alloc_t alloc)
{
	size_t bytes;
	if (arr == NULL || size_mul_checked(cap, size, &bytes)) {
		return NULL;
	}

	void *data = alloc_alloc(&alloc, bytes);
	if (data == NULL) {
		log_error("cutils.arr", "failed to allocate memory");
		return NULL;
	}

	arr->data  = data;
	arr->cap   = cap;
	arr->cnt   = 0;
	arr->size  = size;
	arr->alloc = alloc;

	return arr;
}

void arr_free(arr_t *arr)
{
	if (arr == NULL) {
		return;
	}

	alloc_free(&arr->alloc, arr->data, arr->cap * arr->size);
	arr->data = NULL;
	arr->cap  = 0;
	arr->cnt  = 0;
	arr->size = 0;
}

void arr_reset(arr_t *arr, uint cnt)
{
	if (arr == NULL) {
		return;
	}

	if (cnt > arr->cnt) {
		cnt = arr->cnt;
	}

	arr->cnt = cnt;
}

int arr_resize(arr_t *arr, uint cap)
{
	if (arr == NULL) {
		return 1;
	}

	if (cap <= arr->cap) {
		return 0;
	}

	size_t bytes;
	if (size_mul_checked(cap, arr->size, &bytes)) {
		return 1;
	}

	size_t old_size = arr->cap * arr->size;
	void *data	= arr->data;
	if (alloc_realloc(&arr->alloc, &data, &old_size, bytes)) {
		log_error("cutils.arr", "failed to resize array");
		return 1;
	}

	arr->data = data;
	arr->cap  = cap;

	return 0;
}

static int arr_reserve_additional(arr_t *arr, uint count)
{
	if (arr->cnt > arr->cap || count > UINT_MAX - arr->cnt) {
		return 1;
	}

	uint required = arr->cnt + count;
	if (required <= arr->cap) {
		return 0;
	}

	uint cap = arr->cap ? arr->cap : 1;
	while (cap < required) {
		if (cap > UINT_MAX / 2) {
			return 1;
		}
		cap *= 2;
	}

	return arr_resize(arr, cap);
}

void *arr_add(arr_t *arr, uint *id)
{
	if (arr == NULL) {
		return NULL;
	}

	if (arr_reserve_additional(arr, 1)) {
		log_error("cutils.arr", "failed to add element");
		return NULL;
	}

	if (id) {
		*id = arr->cnt;
	}

	return (byte *)arr->data + (arr->cnt++) * arr->size;
}

void *arr_get(const arr_t *arr, uint id)
{
	if (arr == NULL) {
		return NULL;
	}

	if (id >= arr->cnt) {
		log_error("cutils.arr", "invalid id: %d", id);
		return NULL;
	}

	return (byte *)arr->data + id * arr->size;
}

void *arr_set(arr_t *arr, uint id, const void *value)
{
	if (arr == NULL || value == NULL) {
		return NULL;
	}

	void *dst = arr_get(arr, id);
	if (dst == NULL) {
		return NULL;
	}

	mem_copy(dst, arr->size, value, arr->size);

	return dst;
}

int arr_addv(arr_t *arr, const void *value, uint *id)
{
	if (arr == NULL || value == NULL) {
		return 1;
	}

	void *data = arr_add(arr, id);
	if (data == NULL) {
		return 1;
	}

	mem_copy(data, arr->size, value, arr->size);

	return 0;
}

int arr_addu(arr_t *arr, const void *value, uint *id)
{
	if (arr == NULL || value == NULL) {
		return 1;
	}

	if (arr_find(arr, value, id) == 0) {
		return 0;
	}

	return arr_addv(arr, value, id);
}

int arr_find(const arr_t *arr, const void *value, uint *id)
{
	if (arr == NULL || value == NULL) {
		return 1;
	}

	for (uint i = 0; i < arr->cnt; i++) {
		if (mem_cmp(arr_get(arr, i), value, arr->size) == 0) {
			if (id) {
				*id = i;
			}
			return 0;
		}
	}

	return 1;
}

int arr_find_cmp(const arr_t *arr, const void *value, arr_cmp_cb cb, const void *priv, uint *id)
{
	if (arr == NULL || value == NULL || cb == NULL) {
		return 1;
	}

	for (uint i = 0; i < arr->cnt; i++) {
		if (cb(arr_get(arr, i), value, priv)) {
			if (id) {
				*id = i;
			}
			return 0;
		}
	}

	return 1;
}

arr_t *arr_add_all(arr_t *arr, const arr_t *src)
{
	if (arr == NULL || src == NULL || arr->cnt > arr->cap || src->cnt > arr->cap - arr->cnt || arr->size != src->size) {
		return NULL;
	}

	mem_copy((byte *)arr->data + arr->cnt * arr->size, arr->cap * arr->size - arr->cnt * arr->size, src->data, src->cnt * src->size);

	arr->cnt += src->cnt;

	return arr;
}

static uint arr_count_new(const arr_t *arr, const arr_t *src)
{
	uint count   = 0;
	arr_t prefix = *src;
	for (prefix.cnt = 0; prefix.cnt < src->cnt; prefix.cnt++) {
		const void *value = arr_get(src, prefix.cnt);
		if (arr_find(arr, value, NULL) && arr_find(&prefix, value, NULL)) {
			count++;
		}
	}
	return count;
}

arr_t *arr_add_unique(arr_t *arr, const arr_t *src)
{
	if (arr == NULL || src == NULL || arr->size != src->size || arr->cnt > arr->cap) {
		return NULL;
	}

	if (src->cnt > 1 && src->cnt > arr->cap - arr->cnt && arr_reserve_additional(arr, arr_count_new(arr, src))) {
		return NULL;
	}

	for (uint i = 0; i < src->cnt; i++) {
		if (arr_addu(arr, arr_get(src, i), NULL)) {
			return NULL;
		}
	}

	return arr;
}

static arr_t *arr_merge_init(arr_t *arr, const arr_t *arr1, const arr_t *arr2)
{
	if (arr1 == NULL || arr2 == NULL || arr1->size != arr2->size || arr2->cnt > UINT_MAX - arr1->cnt) {
		return NULL;
	}

	return arr_init(arr, arr1->cnt + arr2->cnt, arr1->size, arr1->alloc);
}

arr_t *arr_merge_all(arr_t *arr, const arr_t *arr1, const arr_t *arr2)
{
	if (arr_merge_init(arr, arr1, arr2) == NULL) {
		return NULL;
	}

	arr_add_all(arr, arr1);
	arr_add_all(arr, arr2);

	return arr;
}

arr_t *arr_merge_unique(arr_t *arr, const arr_t *arr1, const arr_t *arr2)
{
	if (arr_merge_init(arr, arr1, arr2) == NULL) {
		return NULL;
	}

	arr_add_unique(arr, arr1);
	arr_add_unique(arr, arr2);

	return arr;
}

arr_t *arr_sort(arr_t *arr, arr_cmp_cb cb, const void *priv)
{
	if (arr == NULL || cb == NULL || arr->data == NULL) {
		return arr;
	}

	for (uint i = 0; i < arr->cnt; i++) {
		void *v1 = arr_get(arr, i);
		for (uint j = i + 1; j < arr->cnt; j++) {
			void *v2 = arr_get(arr, j);
			if (cb(v1, v2, priv) > 0) {
				mem_swap(v1, v2, arr->size);
			}
		}
	}

	return arr;
}

size_t arr_print(const arr_t *arr, arr_print_cb cb, dst_t dst, const void *priv)
{
	if (arr == NULL || cb == NULL || arr->data == NULL) {
		return 0;
	}

	size_t off = dst.off;
	for (uint i = 0; i < arr->cnt; i++) {
		dst.off += cb(arr_get(arr, i), dst, priv);
	}

	return dst.off - off;
}
