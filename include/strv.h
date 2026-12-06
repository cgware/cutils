#ifndef STRV_H
#define STRV_H

#include "dst.h"

strv_t strv_cstr(const char *cstr);

int strv_eq(strv_t l, strv_t r);
int strv_cmp(strv_t l, strv_t r);
int strv_cmpn(strv_t l, strv_t r, size_t len);

strv_t strv_skip(strv_t str, size_t count);

int strv_starts_with(strv_t str, strv_t prefix);

const char *strv_find(strv_t str, strv_t needle);

size_t strv_span(strv_t str, strv_t accept);
size_t strv_cspan(strv_t str, strv_t reject);

int strv_to_int(strv_t str, int *res);

int strv_lsplit(strv_t str, char c, strv_t *l, strv_t *r);
int strv_rsplit(strv_t str, char c, strv_t *l, strv_t *r);

size_t strv_print(strv_t str, dst_t dst);

#endif
