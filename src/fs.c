#include "fs.h"

#include "cfs.h"
#include "checked_size.h"
#include "log.h"
#include "mem.h"

typedef cerr_t (*fs_open_fn)(fs_t *fs, strv_t path, const char *mode, void **file);
typedef cerr_t (*fs_close_fn)(fs_t *fs, void *file);

typedef cerr_t (*fs_writeb_fn)(fs_t *fs, void *file, buf_t buf);
typedef cerr_t (*fs_writes_fn)(fs_t *fs, void *file, strv_t str);
typedef cerr_t (*fs_read_fn)(fs_t *fs, void *file, void *data, size_t size);

typedef cerr_t (*fs_du_fn)(fs_t *fs, void *file, size_t *size);

typedef int (*fs_isdir_fn)(fs_t *fs, strv_t path);
typedef int (*fs_isfile_fn)(fs_t *fs, strv_t path);

typedef cerr_t (*fs_mkdir_fn)(fs_t *fs, strv_t path);
typedef cerr_t (*fs_mkfile_fn)(fs_t *fs, strv_t path);

typedef cerr_t (*fs_rmdir_fn)(fs_t *fs, strv_t path);
typedef cerr_t (*fs_rmfile_fn)(fs_t *fs, strv_t path);

typedef cerr_t (*fs_resolve_fn)(fs_t *fs, strv_t base, strv_t path, path_t *out);
typedef cerr_t (*fs_getcwd_fn)(fs_t *fs, str_t *path);

typedef int (*fs_lsdir_cb)(strv_t path, strv_t dir, strbuf_t *dirs);
typedef int (*fs_lsdir_fn)(fs_t *fs, strv_t path, strbuf_t *dirs);
typedef int (*fs_lsfile_cb)(strv_t path, strv_t file, strbuf_t files);
typedef int (*fs_lsfile_fn)(fs_t *fs, strv_t path, strbuf_t *files);

typedef struct fs_ops_s {
	fs_open_fn open;
	fs_close_fn close;
	fs_writeb_fn writeb;
	fs_writes_fn writes;
	fs_read_fn read;
	fs_du_fn du;
	fs_isdir_fn isdir;
	fs_isfile_fn isfile;
	fs_mkdir_fn mkdir;
	fs_mkfile_fn mkfile;
	fs_rmdir_fn rmdir;
	fs_rmfile_fn rmfile;
	fs_resolve_fn resolve;
	fs_getcwd_fn getcwd;
	fs_lsdir_fn lsdir;
	fs_lsfile_fn lsfile;
} fs_ops_t;

typedef enum fs_node_type_e {
	FS_NODE_TYPE_UNKNOWN,
	FS_NODE_TYPE_FILE,
	FS_NODE_TYPE_DIR,
} fs_node_type_t;

typedef enum fs_node_flag_e {
	FS_NODE_FLAG_OPEN,
	FS_NODE_FLAG_WRITE,
} fs_node_flag_t;

typedef struct fs_node_s {
	fs_node_type_t type;
	buf_t data;
	loc_t path;
	int flags;
} fs_node_t;

static cerr_t ofs_open(fs_t *fs, strv_t path, const char *mode, void **file)
{
	(void)fs;
	return cfs_open(path.data, mode, file);
}

static strv_t path_trim(strv_t path)
{
	if (path.len <= 0) {
		return path;
	}

	if (path.data[path.len - 1] == '/' || path.data[path.len - 1] == '\\') {
		path.len--;
	}

	return path;
}

static fs_node_t *find_node(fs_t *fs, strv_t path, uint *id)
{
	uint i = 0;
	fs_node_t *node;
	arr_foreach(&fs->nodes, i, node)
	{
		if (node->type == FS_NODE_TYPE_UNKNOWN) {
			continue;
		}

		if (strv_eq(buf_get_str(&fs->paths, node->path), path)) {
			if (id) {
				*id = i;
			}
			return node;
		}
	}

	return NULL;
}

static cerr_t vfs_open(fs_t *fs, strv_t path, const char *mode, void **file)
{
	if (path.data == NULL || mode == NULL || file == NULL) {
		return CERR_VAL;
	}

	switch (mode[0]) {
	case 'r':
	case 'w':
	case 'a': break;
	default: return CERR_VAL;
	}

	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	int created	= 0;
	uint nodes_cnt	= fs->nodes.cnt;
	if (node == NULL) {
		strv_t dir, name;
		pathv_rsplit(path, &dir, &name);
		dir = path_trim(dir);

		if ((mode[0] == 'w' || mode[0] == 'a') && name.len > 0 && (dir.len == 0 || fs_isdir(fs, dir))) {
			node = arr_add(&fs->nodes, &id);
			if (node == NULL) {
				return CERR_MEM;
			}
			if (buf_add_str(&fs->paths, path, &node->path)) {
				arr_reset(&fs->nodes, nodes_cnt);
				return CERR_MEM;
			}
			node->type = FS_NODE_TYPE_FILE;
			node->data = (buf_t){0};
			created	   = 1;
		} else {
			return CERR_NOT_FOUND;
		}
	}

	if (node->type != FS_NODE_TYPE_FILE) {
		return node->type == FS_NODE_TYPE_DIR ? CERR_TYPE : CERR_VAL;
	}

	if ((mode[0] == 'w' || mode[0] == 'a') && node->data.data == NULL && buf_init(&node->data, 256, fs->alloc) == NULL) {
		if (created) {
			buf_replace(&fs->paths, node->path.off, NULL, node->path.len, 0);
			arr_reset(&fs->nodes, nodes_cnt);
		}
		return CERR_MEM;
	}

	switch (mode[0]) {
	case 'r': node->flags &= ~(1 << FS_NODE_FLAG_WRITE); break;
	case 'w': buf_reset(&node->data, 0); // fall-through
	case 'a': node->flags |= 1 << FS_NODE_FLAG_WRITE; break;
	}

	node->flags |= 1 << FS_NODE_FLAG_OPEN;

	*file = (void *)((size_t)id + 1);
	return CERR_OK;
}

static cerr_t ofs_close(fs_t *fs, void *file)
{
	(void)fs;
	return cfs_close(file);
}

static cerr_t vfs_close(fs_t *fs, void *file)
{
	if (file == NULL) {
		return CERR_VAL;
	}

	uint id = (uint)((size_t)file - 1);

	fs_node_t *node = arr_get(&fs->nodes, id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	node->flags &= ~(1 << FS_NODE_FLAG_OPEN);
	node->flags &= ~(1 << FS_NODE_FLAG_WRITE);

	return CERR_OK;
}

static cerr_t ofs_writeb(fs_t *fs, void *file, buf_t buf)
{
	(void)fs;
	return cfs_write(file, buf.data, buf.used);
}

static cerr_t ofs_writes(fs_t *fs, void *file, strv_t str)
{
	(void)fs;
	return cfs_write(file, str.data, str.len);
}

static cerr_t vfs_write(fs_t *fs, void *file, const void *data, size_t size)
{
	if (file == NULL || (data == NULL && size > 0)) {
		return CERR_VAL;
	}

	uint id = (uint)((size_t)file - 1);

	fs_node_t *node = arr_get(&fs->nodes, id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	if (!(node->flags & (1 << FS_NODE_FLAG_OPEN)) || !(node->flags & (1 << FS_NODE_FLAG_WRITE))) {
		return CERR_DESC;
	}

	if (buf_add(&node->data, size, data, NULL)) {
		return CERR_MEM;
	}

	return CERR_OK;
}

static cerr_t vfs_writeb(fs_t *fs, void *file, buf_t buf)
{
	return vfs_write(fs, file, buf.data, buf.used);
}

static cerr_t vfs_writes(fs_t *fs, void *file, strv_t str)
{
	return vfs_write(fs, file, str.data, str.len);
}

static cerr_t ofs_read(fs_t *fs, void *file, void *data, size_t size)
{
	(void)fs;
	return cfs_read(file, data, size);
}

static cerr_t vfs_read(fs_t *fs, void *file, void *data, size_t size)
{
	uint id		      = (uint)((size_t)file - 1);
	const fs_node_t *node = arr_get(&fs->nodes, id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	if (size > node->data.used || !(node->flags & (1 << FS_NODE_FLAG_OPEN))) {
		return CERR_DESC;
	}

	return mem_copy(data, size, node->data.data, size) == NULL ? CERR_VAL : CERR_OK;
}

static cerr_t ofs_du(fs_t *fs, void *file, size_t *size)
{
	(void)fs;
	return cfs_du(file, size);
}

static cerr_t vfs_du(fs_t *fs, void *file, size_t *size)
{
	if (size == NULL) {
		return CERR_VAL;
	}

	uint id = (uint)((size_t)file - 1);

	fs_node_t *node = arr_get(&fs->nodes, id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	*size = node->data.used;
	return CERR_OK;
}

static int ofs_isdir(fs_t *fs, strv_t path)
{
	(void)fs;
	return cfs_isdir(path.data);
}

static int vfs_isdir(fs_t *fs, strv_t path)
{
	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	if (node == NULL) {
		return 0;
	}

	if (node->type != FS_NODE_TYPE_DIR) {
		return 0;
	}

	return 1;
}

static int ofs_isfile(fs_t *fs, strv_t path)
{
	(void)fs;
	return cfs_isfile(path.data);
}

static int vfs_isfile(fs_t *fs, strv_t path)
{
	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	if (node == NULL) {
		return 0;
	}

	if (node->type != FS_NODE_TYPE_FILE) {
		return 0;
	}

	return 1;
}

static cerr_t ofs_mkdir(fs_t *fs, strv_t path)
{
	(void)fs;
	return cfs_mkdir(path.data);
}

static cerr_t vfs_mkdir(fs_t *fs, strv_t path)
{
	if (path.len == 0) {
		return CERR_NOT_FOUND;
	}

	if (find_node(fs, path, NULL)) {
		return CERR_EXIST;
	}

	strv_t parent;
	pathv_rsplit(path, &parent, NULL);
	parent = path_trim(parent);
	if (parent.len > 0 && !vfs_isdir(fs, parent)) {
		return CERR_NOT_FOUND;
	}

	uint nodes_cnt = fs->nodes.cnt;

	fs_node_t *node = arr_add(&fs->nodes, NULL);
	if (node == NULL) {
		return CERR_MEM;
	}

	if (buf_add_str(&fs->paths, path, &node->path)) {
		arr_reset(&fs->nodes, nodes_cnt);
		return CERR_MEM;
	}

	node->type = FS_NODE_TYPE_DIR;

	return CERR_OK;
}

static cerr_t ofs_mkfile(fs_t *fs, strv_t path)
{
	(void)fs;
	return cfs_mkfile(path.data);
}

static cerr_t vfs_mkfile(fs_t *fs, strv_t path)
{
	if (path.len == 0) {
		return CERR_NOT_FOUND;
	}

	fs_node_t *node = find_node(fs, path, NULL);
	if (node) {
		return node->type == FS_NODE_TYPE_FILE ? CERR_EXIST : CERR_TYPE;
	}

	strv_t parent;
	pathv_rsplit(path, &parent, NULL);
	parent = path_trim(parent);
	if (parent.len > 0 && !vfs_isdir(fs, parent)) {
		return CERR_NOT_FOUND;
	}

	uint nodes_cnt = fs->nodes.cnt;

	node = arr_add(&fs->nodes, NULL);
	if (node == NULL) {
		return CERR_MEM;
	}

	if (buf_add_str(&fs->paths, path, &node->path)) {
		arr_reset(&fs->nodes, nodes_cnt);
		return CERR_MEM;
	}

	node->type = FS_NODE_TYPE_FILE;
	node->data = (buf_t){0};

	return CERR_OK;
}

static cerr_t ofs_rmdir(fs_t *fs, strv_t path)
{
	(void)fs;
	return cfs_rmdir(path.data);
}

static int rmnode(fs_t *fs, uint id, fs_node_t *node)
{
	buf_replace(&fs->paths, node->path.off, NULL, node->path.len, 0);

	id++;
	fs_node_t *n;
	arr_foreach(&fs->nodes, id, n)
	{
		n->path.off -= node->path.len;
	}

	node->type = FS_NODE_TYPE_UNKNOWN;

	return 0;
}

static cerr_t vfs_rmdir(fs_t *fs, strv_t path)
{
	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	if (node->type != FS_NODE_TYPE_DIR) {
		return CERR_NOT_FOUND;
	}

	uint i = 0;
	fs_node_t *n;
	arr_foreach(&fs->nodes, i, n)
	{
		if (n->type == FS_NODE_TYPE_UNKNOWN) {
			continue;
		}

		strv_t parent;
		pathv_rsplit(buf_get_str(&fs->paths, n->path), &parent, NULL);
		parent = path_trim(parent);

		if (strv_eq(parent, path)) {
			return CERR_NOT_EMPTY;
		}
	}

	rmnode(fs, id, node);

	return CERR_OK;
}

static cerr_t ofs_rmfile(fs_t *fs, strv_t path)
{
	(void)fs;
	return cfs_rmfile(path.data);
}

static cerr_t vfs_rmfile(fs_t *fs, strv_t path)
{
	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	if (node->type != FS_NODE_TYPE_FILE) {
		return CERR_NOT_FOUND;
	}

	if (node->data.data) {
		buf_free(&node->data);
	}

	rmnode(fs, id, node);

	return CERR_OK;
}

static const strv_t vfs_root = STRVT("/");

static cerr_t ofs_resolve(fs_t *fs, strv_t base, strv_t path, path_t *out)
{
	(void)fs;
	return cfs_resolve(base, path, out->data, sizeof(out->data));
}

static cerr_t vfs_resolve(fs_t *fs, strv_t base, strv_t path, path_t *out)
{
	(void)fs;
	if (!base.data && !base.len) {
		base = vfs_root;
	}
	return cfs_path_resolve(base, path, out->data, sizeof(out->data));
}

static cerr_t ofs_getcwd(fs_t *fs, str_t *path)
{
	(void)fs;
	cerr_t err = cfs_getcwd(path->data, path->size);
	if (err == CERR_OK) {
		path->len = strv_cstr(path->data).len;
	}

	return err;
}

static cerr_t vfs_getcwd(fs_t *fs, str_t *path)
{
	(void)fs;
	if (path->size == 0) {
		return CERR_VAL;
	}

	if (path->size < vfs_root.len + 1) {
		return CERR_MEM;
	}

	path->len = 0;
	str_cat(path, vfs_root);

	return CERR_OK;
}

static int ofs_lsdir(fs_t *fs, strv_t path, strbuf_t *dirs)
{
	(void)fs;

	void *it;
	char name[256] = {0};

	cerr_t i;
	cfs_lsdir_foreach(i, path.data, &it, name, sizeof(name))
	{
		if (strbuf_add(dirs, strv_cstr(name), NULL)) {
			cfs_lsdir_end(&it);
			return CERR_MEM;
		}
	}

	return i == CERR_END ? 0 : i;
}

static int vfs_lsdir(fs_t *fs, strv_t path, strbuf_t *dirs)
{
	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	if (node->type != FS_NODE_TYPE_DIR) {
		return CERR_TYPE;
	}

	arr_foreach(&fs->nodes, id, node)
	{
		if (node->type != FS_NODE_TYPE_DIR) {
			continue;
		}

		strv_t parent, name;
		pathv_rsplit(buf_get_str(&fs->paths, node->path), &parent, &name);
		parent = path_trim(parent);

		if (!strv_eq(parent, path)) {
			continue;
		}

		if (strbuf_add(dirs, name, NULL)) {
			return CERR_MEM;
		}
	}

	return CERR_OK;
}

static int ofs_lsfile(fs_t *fs, strv_t path, strbuf_t *files)
{
	(void)fs;

	void *it;
	char name[256] = {0};

	cerr_t i;
	cfs_lsfile_foreach(i, path.data, &it, name, sizeof(name))
	{
		if (strbuf_add(files, strv_cstr(name), NULL)) {
			cfs_lsfile_end(&it);
			return CERR_MEM;
		}
	}

	return i == CERR_END ? 0 : i;
}

static int vfs_lsfile(fs_t *fs, strv_t path, strbuf_t *files)
{
	uint id;
	fs_node_t *node = find_node(fs, path, &id);
	if (node == NULL) {
		return CERR_NOT_FOUND;
	}

	if (node->type != FS_NODE_TYPE_DIR) {
		return CERR_TYPE;
	}

	arr_foreach(&fs->nodes, id, node)
	{
		if (node->type != FS_NODE_TYPE_FILE) {
			continue;
		}

		strv_t parent, name;
		pathv_rsplit(buf_get_str(&fs->paths, node->path), &parent, &name);
		parent = path_trim(parent);

		if (!strv_eq(parent, path)) {
			continue;
		}

		if (strbuf_add(files, name, NULL)) {
			return CERR_MEM;
		}
	}

	return 0;
}

static const fs_ops_t s_fs_ops[] = {
	[0] =
		{
			.open	 = ofs_open,
			.close	 = ofs_close,
			.writeb	 = ofs_writeb,
			.writes	 = ofs_writes,
			.read	 = ofs_read,
			.du	 = ofs_du,
			.isdir	 = ofs_isdir,
			.isfile	 = ofs_isfile,
			.mkdir	 = ofs_mkdir,
			.mkfile	 = ofs_mkfile,
			.rmdir	 = ofs_rmdir,
			.rmfile	 = ofs_rmfile,
			.resolve = ofs_resolve,
			.getcwd	 = ofs_getcwd,
			.lsdir	 = ofs_lsdir,
			.lsfile	 = ofs_lsfile,
		},
	[1] =
		{
			.open	 = vfs_open,
			.close	 = vfs_close,
			.writeb	 = vfs_writeb,
			.writes	 = vfs_writes,
			.read	 = vfs_read,
			.du	 = vfs_du,
			.isdir	 = vfs_isdir,
			.isfile	 = vfs_isfile,
			.mkdir	 = vfs_mkdir,
			.mkfile	 = vfs_mkfile,
			.rmdir	 = vfs_rmdir,
			.rmfile	 = vfs_rmfile,
			.resolve = vfs_resolve,
			.getcwd	 = vfs_getcwd,
			.lsdir	 = vfs_lsdir,
			.lsfile	 = vfs_lsfile,
		},
};

fs_t *fs_init(fs_t *fs, uint nodes_cap, int virt, alloc_t alloc)
{
	if (fs == NULL) {
		return NULL;
	}

	*fs = (fs_t){.alloc = alloc, .virt = virt};
	if (!virt) {
		return fs;
	}

	size_t paths_size;
	if (size_mul_checked(nodes_cap, 16, &paths_size) || buf_init(&fs->paths, paths_size, alloc) == NULL ||
	    arr_init(&fs->nodes, nodes_cap, sizeof(fs_node_t), alloc) == NULL) {
		fs_free(fs);
		return NULL;
	}

	return fs;
}

void fs_free(fs_t *fs)
{
	if (fs == NULL || !fs->virt) {
		return;
	}

	fs_node_t *node;
	uint i = 0;
	arr_foreach(&fs->nodes, i, node)
	{
		if (node->type == FS_NODE_TYPE_FILE && node->data.data) {
			buf_free(&node->data);
		}
	}

	arr_free(&fs->nodes);
	buf_free(&fs->paths);
}

int fs_open(fs_t *fs, strv_t path, const char *mode, void **file)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].open(fs, STRVS(buf), mode, file);
	if (err) {
		log_error("cutils.file", "failed to open file for %s: %s: \"%s\"", mode, cerr_str(err), buf.data);
	}

	return err;
}

int fs_close(fs_t *fs, void *file)
{
	if (fs == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].close(fs, file);
	if (err) {
		log_error("cutils.file", "failed to close file: %s", cerr_str(err));
		return err;
	}

	return CERR_OK;
}

int fs_writeb(fs_t *fs, void *file, buf_t buf)
{
	if (fs == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].writeb(fs, file, buf);
	if (err) {
		log_error("cutils.file", "failed to write file: %s", cerr_str(err));
		return err;
	}

	return CERR_OK;
}

int fs_writes(fs_t *fs, void *file, strv_t str)
{
	if (fs == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].writes(fs, file, str);
	if (err) {
		log_error("cutils.file", "failed to write file: %s", cerr_str(err));
		return err;
	}

	return CERR_OK;
}

static int fs_read_file(fs_t *fs, strv_t path, fs_read_fn read, void *out)
{
	void *file;
	int err = fs_open(fs, path, "rb", &file);
	if (err) {
		return err;
	}

	size_t size;
	err = fs_du(fs, file, &size);
	if (!err) {
		err = read(fs, file, out, size);
	}

	int close_err = fs_close(fs, file);
	return err ? err : close_err;
}

static cerr_t fs_read_data(fs_t *fs, void *file, void *data, size_t size)
{
	return size ? s_fs_ops[fs->virt].read(fs, file, data, size) : CERR_OK;
}

static cerr_t fs_read_buffer(fs_t *fs, void *file, void *out, size_t size)
{
	buf_t *buf = out;
	if (buf_resize(buf, size)) {
		return CERR_MEM;
	}

	buf->used  = 0;
	cerr_t err = fs_read_data(fs, file, buf->data, size);
	if (err) {
		return err;
	}

	buf->used = size;
	return CERR_OK;
}

int fs_readb(fs_t *fs, strv_t path, buf_t *buf)
{
	return fs_read_file(fs, path, fs_read_buffer, buf);
}

static cerr_t fs_read_string(fs_t *fs, void *file, void *out, size_t size)
{
	str_t *str = out;
	if (size == SIZE_MAX || str_resize(str, size + 1)) {
		return CERR_MEM;
	}

	str->len   = 0;
	cerr_t err = fs_read_data(fs, file, str->data, size);
	if (err) {
		str->data[0] = '\0';
		return err;
	}

	for (size_t i = 0; i < size; i++) {
		if (str->data[i] != '\r') {
			str->data[str->len++] = str->data[i];
		}
	}
	str->data[str->len] = '\0';
	return CERR_OK;
}

int fs_reads(fs_t *fs, strv_t path, str_t *str)
{
	return fs_read_file(fs, path, fs_read_string, str);
}

int fs_du(fs_t *fs, void *file, size_t *size)
{
	if (fs == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].du(fs, file, size);
	if (err) {
		log_error("cutils.file", "failed to get file size: %s", cerr_str(err));
	}

	return err;
}

int fs_isdir(fs_t *fs, strv_t path)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return 0;
	}

	return s_fs_ops[fs->virt].isdir(fs, path_trim(STRVS(buf)));
}

int fs_isfile(fs_t *fs, strv_t path)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return 0;
	}

	return s_fs_ops[fs->virt].isfile(fs, STRVS(buf));
}

int fs_mkdir(fs_t *fs, strv_t path)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].mkdir(fs, path_trim(STRVS(buf)));
	if (err) {
		log_error("cutils.file", "failed to create directory: %s: \"%s\"", cerr_str(err), buf.data);
	}

	return err;
}

int fs_mkfile(fs_t *fs, strv_t path)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].mkfile(fs, STRVS(buf));
	if (err) {
		log_error("cutils.file", "failed to create file: %s: \"%s\"", cerr_str(err), buf.data);
	}

	return err;
}

int fs_mkpath(fs_t *fs, strv_t base, strv_t path)
{
	path_t buf = {0};
	path_t dir = {0};
	if (fs == NULL || path_init(&buf, base) == NULL || path_init(&dir, path) == NULL) {
		return CERR_VAL;
	}

	if (base.data && !fs_isdir(fs, base)) {
		log_error("cutils.file", "failed to create path: %s: \"%s\"", cerr_str(CERR_NOT_FOUND), buf.data);
		return CERR_NOT_FOUND;
	}

	path = STRVS(dir);
	while (path.len > 0) {
		strv_t part;
		pathv_lsplit(path, &part, &path);
		if (part.len == 0) {
			continue;
		}

		if (path_push(&buf, part) == NULL) {
			return CERR_VAL;
		}

		if (fs_isdir(fs, STRVS(buf))) {
			continue;
		}

		int err = fs_mkdir(fs, STRVS(buf));
		if (err) {
			return err;
		}
	}

	return CERR_OK;
}

int fs_rmdir(fs_t *fs, strv_t path)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].rmdir(fs, path_trim(STRVS(buf)));
	if (err) {
		log_error("cutils.file", "failed to remove directory: %s: \"%s\"", cerr_str(err), buf.data);
	}

	return err;
}

int fs_rmfile(fs_t *fs, strv_t path)
{
	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].rmfile(fs, STRVS(buf));
	if (err) {
		log_error("cutils.file", "failed to remove file: %s: \"%s\"", cerr_str(err), buf.data);
	}

	return err;
}

static int fs_remove_dir(fs_t *fs, path_t *dir, strbuf_t *files)
{
	int err = fs_lsfile(fs, STRVS(*dir), files);
	if (err) {
		return err;
	}

	size_t len = dir->len;
	uint i	   = 0;
	strv_t file;
	strbuf_foreach(files, i, file)
	{
		if (path_push(dir, file) == NULL) {
			return CERR_VAL;
		}

		err = fs_rmfile(fs, STRVS(*dir));
		if (err) {
			return err;
		}

		path_set_len(dir, len);
	}

	return fs_rmdir(fs, STRVS(*dir));
}

int fs_rmpath(fs_t *fs, strv_t base, strv_t path)
{
	path_t buf = {0};
	path_t dir = {0};
	if (fs == NULL || path_init(&buf, base) == NULL || path_init(&dir, path) == NULL) {
		return CERR_VAL;
	}

	if (base.data && !fs_isdir(fs, base)) {
		log_error("cutils.file", "failed to remove path: %s: \"%s\"", cerr_str(CERR_NOT_FOUND), buf.data);
		return CERR_NOT_FOUND;
	}

	if (dir.len == 0) {
		return CERR_OK;
	}

	size_t base_len = buf.len;
	if (path_push(&buf, STRVS(dir)) == NULL) {
		return CERR_VAL;
	}

	strbuf_t files = {0};
	if (strbuf_init(&files, 4, 8, fs->alloc) == NULL) {
		return CERR_MEM;
	}

	int err = CERR_OK;
	while (buf.len > base_len) {
		if (buf.data[buf.len - 1] == SEP[0]) {
			path_set_len(&buf, buf.len - 1);
			continue;
		}

		err = fs_remove_dir(fs, &buf, &files);
		if (err) {
			break;
		}

		strbuf_reset(&files, 0);
		path_pop(&buf);
	}

	strbuf_free(&files);
	return err;
}

int fs_resolve(fs_t *fs, strv_t base, strv_t path, path_t *out)
{
	if (!fs || !out) {
		return CERR_VAL;
	}

	path_t resolved = {0};
	cerr_t err	= s_fs_ops[fs->virt].resolve(fs, base, path, &resolved);
	if (err) {
		return err;
	}
	resolved.len = strv_cstr(resolved.data).len;
	*out	     = resolved;
	return CERR_OK;
}

int fs_getcwd(fs_t *fs, str_t *path)
{
	if (fs == NULL || path == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].getcwd(fs, path);
	if (err) {
		log_error("cutils.file", "failed to get cwd: %s", cerr_str(err));
	}

	return err;
}

int fs_lsdir(fs_t *fs, strv_t path, strbuf_t *dirs)
{
	path = path_trim(path);

	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL || dirs == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].lsdir(fs, STRVS(buf), dirs);
	if (err) {
		log_error("cutils.file", "failed to list directories: %s: \"%s\"", cerr_str(err), buf.data);
		return err;
	}

	strbuf_sort(dirs);

	return CERR_OK;
}

int fs_lsfile(fs_t *fs, strv_t path, strbuf_t *files)
{
	path = path_trim(path);

	path_t buf = {0};
	if (fs == NULL || path_init(&buf, path) == NULL || files == NULL) {
		return CERR_VAL;
	}

	cerr_t err = s_fs_ops[fs->virt].lsfile(fs, STRVS(buf), files);
	if (err) {
		log_error("cutils.file", "failed to list files: %s: \"%s\"", cerr_str(err), buf.data);
		return err;
	}

	strbuf_sort(files);

	return CERR_OK;
}

size_t dputs_fs(dst_t dst, strv_t str)
{
	size_t len = str.len;
	if (fs_writes((fs_t *)dst.priv, dst.dst, STRVS(str))) {
		len = 0;
	}
	return len;
}

size_t dputv_fs(dst_t dst, const char *fmt, va_list args)
{
	str_t str  = strv(fmt, args);
	size_t len = str.len;
	if (fs_writes((fs_t *)dst.priv, dst.dst, STRVS(str))) {
		len = 0;
	}
	str_free(&str);
	return len;
}
