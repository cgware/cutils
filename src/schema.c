#include "schema_write.h"

#include "log.h"
#include "mem.h"

#include <limits.h>

typedef struct field_map_s {
	byte drop;
	uint id;
} field_map_t;

schema_t *schema_init(schema_t *schema, uint fields_cap, uint layouts_cap, uint strs_cap, alloc_t alloc)
{
	if (schema == NULL) {
		return NULL;
	}

	*schema = (schema_t){0};

	const size_t val_size	 = sizeof(u64) + sizeof(size_t);
	const size_t max_vals	 = SIZE_MAX / val_size;
	const size_t max_members = max_vals < UINT_MAX ? max_vals : UINT_MAX;
	if (layouts_cap > max_members / 8) {
		return NULL;
	}

	uint members_cap = layouts_cap * 8;
	size_t vals_size = members_cap * val_size;

	if (arr_init(&schema->fields, fields_cap, sizeof(schema_field_t), alloc) == NULL ||
	    arr_init(&schema->layouts, layouts_cap, sizeof(schema_layout_t), alloc) == NULL ||
	    arr_init(&schema->members, members_cap, sizeof(schema_member_t), alloc) == NULL ||
	    buf_init(&schema->vals, vals_size, alloc) == NULL ||
	    arr_init(&schema->field_maps, layouts_cap, sizeof(field_map_t), alloc) == NULL ||
	    strvbuf_init(&schema->strs, strs_cap, 16, alloc) == NULL) {
		schema_free(schema);
		return NULL;
	}

	return schema;
}

void schema_free(schema_t *schema)
{
	if (schema == NULL) {
		return;
	}

	arr_free(&schema->fields);
	arr_free(&schema->layouts);
	arr_free(&schema->members);
	buf_free(&schema->vals);
	arr_free(&schema->field_maps);
	strvbuf_free(&schema->strs);
}

static int schema_field_size_valid(const schema_field_desc_t *field)
{
	switch (field->type) {
	case SCHEMA_TYPE_ENUM:
	case SCHEMA_TYPE_FLAG:
		return (field->type == SCHEMA_TYPE_FLAG || field->size <= sizeof(field->vals[0].val)) &&
		       field->vals_size / sizeof(schema_val_t) <= UINT_MAX;
	case SCHEMA_TYPE_STR: return 1;
	default: return field->size <= (SIZE_MAX - 2) / 2;
	}
}

static int schema_add_field_values(schema_t *schema, schema_field_t *field, const schema_field_desc_t *desc)
{
	for (uint i = 0; i < desc->vals_size / sizeof(schema_val_t); i++) {
		u8 *val = buf_alloc(&schema->vals, field->size + sizeof(size_t), NULL);
		if (val == NULL) {
			return 1;
		}

		size_t str;
		if (strvbuf_add(&schema->strs, desc->vals[i].str, &str)) {
			return 1;
		}

		if (desc->vals[i].str.len > field->len) {
			field->len = desc->vals[i].str.len;
		}

		mem_copy(val, field->size, &desc->vals[i].val, field->size);
		mem_copy(val + field->size, sizeof(str), &str, sizeof(str));
		field->vals_cnt++;
	}

	return 0;
}

int schema_add_fields(schema_t *schema, schema_field_desc_t *fields, size_t size)
{
	if (schema == NULL || size / sizeof(*fields) > UINT_MAX - schema->fields.cnt) {
		return 1;
	}

	int ret = 0;

	for (uint i = 0; i < size / sizeof(schema_field_desc_t); i++) {
		if (!schema_field_size_valid(&fields[i]) || schema->vals.used > UINT_MAX) {
			ret = 1;
			continue;
		}

		uint fields_cnt;
		schema_field_t *f = arr_add(&schema->fields, &fields_cnt);
		if (f == NULL) {
			ret = 1;
			continue;
		}

		size_t strs_cnt;
		if (strvbuf_add(&schema->strs, fields[i].name, &strs_cnt)) {
			arr_reset(&schema->fields, fields_cnt);
			ret = 1;
			continue;
		}

		switch (fields[i].type) {
		case SCHEMA_TYPE_STR:
			f->size = sizeof(size_t);
			f->len	= fields[i].name.len;
			break;
		case SCHEMA_TYPE_ENUM:
			f->size = fields[i].size;
			f->len	= fields[i].name.len;
			break;
		case SCHEMA_TYPE_FLAG:
			f->size = sizeof(u8);
			f->len	= fields[i].name.len;
			break;
		default:
			f->size = fields[i].size;
			f->len	= 2 + fields[i].size * 2;
			if (fields[i].name.len > f->len) {
				f->len = fields[i].name.len;
			}
			break;
		}

		f->vals	    = (uint)schema->vals.used;
		f->vals_cnt = 0;
		f->type	    = fields[i].type;
		f->name	    = strs_cnt;

		if ((f->type == SCHEMA_TYPE_ENUM || f->type == SCHEMA_TYPE_FLAG) && schema_add_field_values(schema, f, &fields[i])) {
			buf_reset(&schema->vals, f->vals);
			strvbuf_reset(&schema->strs, f->name);
			arr_reset(&schema->fields, fields_cnt);
			ret = 1;
		}
	}

	return ret;
}

const schema_field_t *schema_get_field(const schema_t *schema, uint field)
{
	if (schema == NULL) {
		return NULL;
	}

	const schema_field_t *f = arr_get(&schema->fields, field);
	if (f == NULL) {
		log_error("cutils.schema", "failed to get definition: %d", field);
		return NULL;
	}

	return f;
}

static int schema_add_members(schema_t *schema, schema_layout_t *l, const schema_member_desc_t *members, size_t count)
{
	const schema_layout_t *tl = schema_get_layout(schema, 0);

	for (size_t i = 0; i < count; i++) {
		const schema_field_t *f = schema_get_field(schema, members[i].field);
		if (f == NULL) {
			log_error("cutils.schema", "invalid field: %d", members[i].field);
			return 1;
		}

		size_t size = f->type == SCHEMA_TYPE_STR && members[i].size == 0 ? sizeof(size_t) : members[i].size;
		if (size > SIZE_MAX - l->size) {
			return 1;
		}

		schema_member_t *member = arr_add(&schema->members, NULL);
		if (member == NULL) {
			log_error("cutils.schema", "failed to add field");
			return 1;
		}

		field_map_t *fm = arr_add(&schema->field_maps, NULL);
		if (fm == NULL) {
			log_error("cutils.schema", "failed to add field map");
			return 1;
		}

		*member = (schema_member_t){.field = members[i].field, .off = l->size, .size = size};
		l->members_cnt++;
		l->size += size;

		int found = 0;
		uint id;
		for (uint j = 0; j < tl->members_cnt; j++) {
			const schema_member_t *tm = arr_get(&schema->members, tl->members + j);
			if (member->field == tm->field) {
				found = 1;
				id    = j;
				break;
			}
		}

		if (found) {
			fm->drop = 0;
			fm->id	 = id;
		} else {
			fm->drop = 1;
		}
	}

	return 0;
}

int schema_add_layout(schema_t *schema, schema_member_desc_t *members, size_t size, uint *layout)
{
	if (schema == NULL || size / sizeof(*members) > UINT_MAX - schema->members.cnt) {
		return 1;
	}

	uint layouts_cnt;
	schema_layout_t *l = arr_add(&schema->layouts, &layouts_cnt);
	if (l == NULL) {
		log_error("cutils.schema", "failed to add layout");
		return 1;
	}

	uint maps_cnt = schema->field_maps.cnt;

	*l = (schema_layout_t){.members = schema->members.cnt};

	if (schema_add_members(schema, l, members, size / sizeof(*members))) {
		arr_reset(&schema->members, l->members);
		arr_reset(&schema->field_maps, maps_cnt);
		arr_reset(&schema->layouts, layouts_cnt);
		return 1;
	}

	if (layout) {
		*layout = layouts_cnt;
	}

	return 0;
}

const schema_layout_t *schema_get_layout(const schema_t *schema, uint layout)
{
	if (schema == NULL) {
		return NULL;
	}

	const schema_layout_t *l = arr_get(&schema->layouts, layout);
	if (l == NULL) {
		log_error("cutils.schema", "failed to get layout: %d", layout);
		return NULL;
	}

	return l;
}

static int schema_member_index(const schema_t *schema, uint layout, uint member, uint *index)
{
	const schema_layout_t *l = schema_get_layout(schema, layout);
	if (l == NULL) {
		return 1;
	}

	if (member >= l->members_cnt) {
		log_error("cutils.schema", "invalid member: %u", member);
		return 1;
	}

	*index = l->members + member;
	return 0;
}

const schema_member_t *schema_get_member(const schema_t *schema, uint layout, uint member)
{
	uint index;
	if (schema_member_index(schema, layout, member, &index)) {
		return NULL;
	}

	return arr_get(&schema->members, index);
}

strv_t schema_get_str(const schema_t *schema, size_t str)
{
	if (schema == NULL) {
		return STRV_NULL;
	}

	return strvbuf_get(&schema->strs, str);
}

int schema_resolve_write(const schema_t *schema, uint layout, uint member, schema_write_t *write)
{
	uint index;
	if (schema_member_index(schema, layout, member, &index)) {
		return 1;
	}

	const field_map_t *map = arr_get(&schema->field_maps, index);
	if (map == NULL) {
		return 1;
	}

	if (map->drop) {
		*write = (schema_write_t){0};
		return 0;
	}

	const schema_member_t *source = arr_get(&schema->members, index);
	const schema_member_t *target = schema_get_member(schema, 0, map->id);
	if (source == NULL || target == NULL || source->size > target->size) {
		return 1;
	}

	*write = (schema_write_t){.target = target, .source_size = source->size};
	return 0;
}

void schema_store_val(const schema_write_t *write, void *data, const void *val)
{
	byte *to_val = (byte *)data + write->target->off;
	mem_set(to_val, 0, write->target->size);
	mem_copy(to_val, write->target->size, val, write->source_size);
}

int schema_set_val(const schema_t *schema, uint layout, uint member, void *data, void *val)
{
	schema_write_t write;
	if (schema_resolve_write(schema, layout, member, &write)) {
		return 1;
	}

	if (write.target == NULL) {
		return 0;
	}

	if (data == NULL) {
		return 1;
	}

	schema_store_val(&write, data, val);
	return 0;
}

const void *schema_get_val(const schema_t *schema, uint member, const void *data)
{
	const schema_member_t *m = schema_get_member(schema, 0, member);
	if (m == NULL || data == NULL) {
		return NULL;
	}

	const byte *bytes = data;
	return &bytes[m->off];
}

static strv_t schema_val_str(const schema_t *schema, const u8 *data)
{
	size_t off;
	mem_copy(&off, sizeof(off), data, sizeof(off));
	return schema_get_str(schema, off);
}

static int bit_is_set(const byte *data, u8 bit)
{
	return data[bit >> 3] & (1u << (bit & 7));
}

size_t schema_print_val(const schema_t *schema, uint layout, uint member, const void *val, dst_t dst)
{
	if (schema == NULL) {
		return 0;
	}

	const schema_layout_t *l = schema_get_layout(schema, layout);
	if (l == NULL) {
		log_error("cutils.schema", "invalid layout: %d", layout);
		return 0;
	}

	const schema_member_t *m = schema_get_member(schema, layout, member);
	if (m == NULL) {
		log_error("cutils.schema", "invalid field: %d", member);
		return 0;
	}

	const schema_field_t *f = schema_get_field(schema, m->field);
	if (f == NULL) {
		log_error("cutils.schema", "invalid field: %d", m->field);
		return 0;
	}

	if (val == NULL) {
		return 0;
	}

	size_t off = dst.off;

#define SUB(a, b) ((a) > (b) ? (a) - (b) : 0)

	strv_t str = STRV_NULL;

	switch (f->type) {
	case SCHEMA_TYPE_ENUM: {
		for (uint i = 0; i < f->vals_cnt; i++) {
			const u8 *v = buf_get(&schema->vals, f->vals + (f->size + sizeof(size_t)) * i);
			if (mem_cmp(val, v, f->size) != 0) {
				continue;
			}

			str = schema_val_str(schema, v + f->size);
			break;
		}

		break;
	}
	case SCHEMA_TYPE_FLAG: {
		for (uint i = 0; i < f->vals_cnt; i++) {
			const u8 *v = buf_get(&schema->vals, f->vals + (f->size + sizeof(size_t)) * i);
			if (!bit_is_set(val, *v)) {
				continue;
			}

			str = schema_val_str(schema, v + f->size);
			dst.off += dputf(dst, "%.*s", str.len, str.data);
		}

		str = STRV("");

		break;
	}
	default: break;
	}

	if (str.data) {
		dst.off += strv_print(str, dst);
	} else {
		const byte *bytes = val;
		dst.off += dputf(dst, "0x");
		for (uint i = 0; i < m->size; i++) {
			dst.off += dputf(dst, "%02X", bytes[m->size - i - 1]);
		}
	}

	return dst.off - off;
}

size_t schema_print_data(const schema_t *schema, uint layout, const void *data, dst_t dst)
{
	if (schema == NULL) {
		return 0;
	}

	const schema_layout_t *l = schema_get_layout(schema, layout);
	if (l == NULL) {
		return 0;
	}

	size_t off = dst.off;

	const u8 *bytes = data;

	for (uint i = 0; i < l->members_cnt; i++) {
		const schema_member_t *m = arr_get(&schema->members, l->members + i);
		const schema_field_t *f	 = schema_get_field(schema, m->field);
		strv_t name		 = schema_get_str(schema, f->name);
		dst.off += dputf(dst, "%.*s: ", name.len, name.data);
		dst.off += schema_print_val(schema, layout, i, &bytes[m->off], dst);
		dst.off += dputf(dst, "\n");
	}

	return dst.off - off;
}
