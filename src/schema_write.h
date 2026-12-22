#ifndef CUTILS_SCHEMA_WRITE_H
#define CUTILS_SCHEMA_WRITE_H

#include "schema.h"

typedef struct {
	const schema_member_t *target;
	size_t source_size;
} schema_write_t;

int schema_resolve_write(const schema_t *schema, uint layout, uint member, schema_write_t *write);
void schema_store_val(const schema_write_t *write, void *data, const void *val);

#endif
