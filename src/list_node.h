#ifndef LIST_NODE_H
#define LIST_NODE_H

#include "list.h"

#include <stddef.h>

#ifdef _MSC_VER
	#define LIST_NODE_ALIGNMENT 8
	#define LIST_NODE_ALIGNAS   __declspec(align(LIST_NODE_ALIGNMENT))
#else
	#define LIST_NODE_ALIGNMENT _Alignof(max_align_t)
	#define LIST_NODE_ALIGNAS   _Alignas(LIST_NODE_ALIGNMENT)
#endif

typedef struct list_node_header_s {
	LIST_NODE_ALIGNAS list_node_t next;
	list_node_t child;
} list_node_header_t;

#endif
