#ifndef LIST_NODE_H
#define LIST_NODE_H

#include "list.h"

typedef struct list_node_header_s {
	_Alignas(max_align_t) list_node_t next;
	list_node_t child;
} list_node_header_t;

#endif
