#include "fs.h"

#include "log.h"
#include "mem.h"
#include "test.h"
#include "test_alloc.h"

#include <limits.h>

#ifdef C_LINUX
	#include <dirent.h>
	#include <unistd.h>
#endif

#define TEST_FILE "t_fs_file.txt"
#define TEST_DIR  "t_fs_tmp"

TEST(fs_init_free)
{
	START;

	fs_t fs = {0};

	EXPECT_NULL(fs_init(NULL, 0, 0, ALLOC_STD));
	mem_oom(1);
	EXPECT_NULL(fs_init(&fs, 1, 1, ALLOC_STD));
	mem_oom(0);
	EXPECT_PTR(fs_init(&fs, 1, 1, ALLOC_STD), &fs);

	fs_free(NULL);
	fs_free(&fs);

	END;
}

TEST(fs_init_allocation_failure)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(1024)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	fs_t fs = {0};

	REQUIRE_OK(fs_init(&fs, 1, 1, pool.alloc) == NULL);
	size_t calls = pool.calls;
	EXPECT(calls > 0);
	fs_free(&fs);
	EXPECT(test_alloc_clean(&pool));

	for (size_t i = 1; i <= calls; i++) {
		pool.fail_at = pool.calls + i;
		int quiet    = log_set_quiet(0, 1);
		EXPECT_NULL(fs_init(&fs, 1, 1, pool.alloc));
		log_set_quiet(0, quiet);
		EXPECT_NULL(fs.paths.data);
		EXPECT_NULL(fs.nodes.data);
		EXPECT(test_alloc_clean(&pool));

		fs_free(&fs);
		EXPECT(test_alloc_clean(&pool));
		pool.fail_at = 0;
		EXPECT_PTR(fs_init(&fs, 1, 1, pool.alloc), &fs);
		fs_free(&fs);
		EXPECT(test_alloc_clean(&pool));
	}

	END;
}

TEST(fs_init_large_capacity)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(1024)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	fs_t fs = {0};

	const uint cap = UINT_MAX / 16 + 1;
	EXPECT_PTR(fs_init(&fs, cap, 0, pool.alloc), &fs);
	EXPECT_EQ(pool.calls, 0u);
	fs_free(&fs);

	int quiet = log_set_quiet(0, 1);
	EXPECT_NULL(fs_init(&fs, cap, 1, pool.alloc));
	log_set_quiet(0, quiet);
	EXPECT_EQ(pool.calls, SIZE_MAX == UINT_MAX ? 0u : 1u);
	EXPECT(test_alloc_clean(&pool));

	END;
}

TEST(fs_open)
{
	START;

	EXPECT_EQ(fs_open(NULL, STRV_NULL, NULL, NULL), CERR_VAL);

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	log_set_quiet(0, 1);
	fs_init(&vfs, 0, 1, ALLOC_STD);
	log_set_quiet(0, 0);

	void *file;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), NULL, &file), CERR_VAL);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), NULL, &file), CERR_VAL);
	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), "w", NULL), CERR_VAL);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "w", NULL), CERR_VAL);
	log_set_quiet(0, 0);
	mem_oom(1);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "w", &file), CERR_MEM);
	mem_oom(0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_append)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 2, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir")));

	void *file;
	REQUIRE_OK(fs_open(&vfs, STRV("dir/file"), "a", &file));
	REQUIRE_OK(fs_writes(&vfs, file, STRV("first")));
	REQUIRE_OK(fs_close(&vfs, file));

	REQUIRE_OK(fs_open(&vfs, STRV("dir/file"), "a", &file));
	REQUIRE_OK(fs_writes(&vfs, file, STRV(" second")));
	REQUIRE_OK(fs_close(&vfs, file));

	char data[16];
	str_t str = STRB(data, 0);
	REQUIRE_OK(fs_reads(&vfs, STRV("dir/file"), &str));
	EXPECT(strv_eq(STRVS(str), STRV("first second")));
	fs_free(&vfs);

	END;
}

TEST(fs_open_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&vfs, STRV(TEST_FILE));

	size_t paths_used = vfs.paths.used;

	vfs.paths.used = 0;

	void *file;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "r", &file), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.paths.used = paths_used;

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_open_path_oom)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *file;
	mem_oom(1);
	EXPECT_EQ(fs_open(&vfs, STRV("abcdefghijklmnopq"), "w", &file), CERR_MEM);
	mem_oom(0);

	EXPECT_EQ(vfs.nodes.cnt, 0);
	EXPECT_EQ(vfs.paths.used, 0);

	fs_free(&vfs);

	END;
}

TEST(fs_open_data_oom)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *file;
	mem_oom(1);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "w", &file), CERR_MEM);
	mem_oom(0);

	EXPECT_EQ(vfs.nodes.cnt, 0);
	EXPECT_EQ(vfs.paths.used, 0);

	fs_free(&vfs);

	END;
}

TEST(fs_open_dir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	void *file;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_open(&fs, STRV(TEST_DIR), "r", &file), CERR_TYPE);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_DIR), "r", &file), CERR_TYPE);
	log_set_quiet(0, 0);

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_empty_path)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *file;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_open(&fs, STRV(""), "r", &file), CERR_NOT_FOUND);
	EXPECT_EQ(fs_open(&vfs, STRV(""), "r", &file), CERR_NOT_FOUND);
	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), "f", &file), CERR_VAL);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "f", &file), CERR_VAL);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_r_not_found)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *file;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), "r", &file), CERR_NOT_FOUND);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "r", &file), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_w_does_not_exist)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), "w", &f), CERR_OK);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "w", &vf), CERR_OK);

	EXPECT_NOT_NULL(f);
	EXPECT_NOT_NULL(vf);

	EXPECT_EQ(fs_close(&fs, f), 0);
	EXPECT_EQ(fs_close(&vfs, vf), 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_wb_does_not_exist)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), "wb", &f), CERR_OK);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "wb", &vf), CERR_OK);

	EXPECT_NOT_NULL(f);
	EXPECT_NOT_NULL(vf);

	EXPECT_EQ(fs_close(&fs, f), 0);
	EXPECT_EQ(fs_close(&vfs, vf), 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_w_does_not_exist_folder)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *file;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_open(&fs, STRV(TEST_DIR "/" TEST_FILE), "w", &file), CERR_NOT_FOUND);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_DIR "/" TEST_FILE), "w", &file), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_open_r_exist)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	EXPECT_EQ(fs_open(&fs, STRV(TEST_FILE), "r", &f), CERR_OK);
	EXPECT_EQ(fs_open(&vfs, STRV(TEST_FILE), "r", &vf), CERR_OK);

	EXPECT_NOT_NULL(f);
	EXPECT_NOT_NULL(vf);

	EXPECT_EQ(fs_close(&fs, f), 0);
	EXPECT_EQ(fs_close(&vfs, vf), 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_close)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	EXPECT_EQ(fs_close(NULL, NULL), CERR_VAL);
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_close(&fs, NULL), CERR_VAL);
	EXPECT_EQ(fs_close(&vfs, NULL), CERR_VAL);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_close_valid)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	EXPECT_EQ(fs_close(&fs, f), 0);
	EXPECT_EQ(fs_close(&vfs, vf), 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_close_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *vf;
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_close(&vfs, vf), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_free(&vfs);

	END;
}

TEST(fs_writes)
{
	START;

	EXPECT_EQ(fs_writes(NULL, NULL, STRV_NULL), CERR_VAL);

	END;
}

TEST(fs_writes_invalid)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_writes(&fs, NULL, STRV_NULL), CERR_VAL);
	EXPECT_EQ(fs_writes(&vfs, NULL, STRV_NULL), CERR_VAL);
	log_set_quiet(0, 0);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_writes_not_found)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_writes(&vfs, (void *)-1, STRV("a")), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_free(&vfs);

	END;
}

TEST(fs_writes_desc)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "r", &f);
	fs_open(&vfs, STRV(TEST_FILE), "r", &vf);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_writes(&fs, f, STRV("a")), CERR_DESC);
	EXPECT_EQ(fs_writes(&vfs, vf, STRV("a")), CERR_DESC);
	log_set_quiet(0, 0);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_writes_oom)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *vf;
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	mem_oom(1);
	EXPECT_EQ(fs_writes(&vfs, vf, STRVN("a", 257)), CERR_MEM);
	mem_oom(0);

	fs_close(&vfs, vf);

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_writes_valid)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	EXPECT_EQ(fs_writes(&fs, f, STRV("a")), 0);
	EXPECT_EQ(fs_writes(&vfs, vf, STRV("a")), 0);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_writeb)
{
	START;

	EXPECT_EQ(fs_writeb(NULL, NULL, (buf_t){0}), CERR_VAL);

	END;
}

TEST(fs_writeb_invalid)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_writeb(&fs, NULL, (buf_t){0}), CERR_VAL);
	EXPECT_EQ(fs_writeb(&vfs, NULL, (buf_t){0}), CERR_VAL);
	log_set_quiet(0, 0);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_writeb_empty)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 1, 1, ALLOC_STD) == NULL);
	void *file;
	REQUIRE_OK(fs_open(&vfs, STRV(TEST_FILE), "w", &file));
	EXPECT_EQ(fs_writeb(&vfs, file, (buf_t){0}), CERR_OK);

	int quiet = log_set_quiet(0, 1);
	EXPECT_EQ(fs_writeb(&vfs, file, (buf_t){.used = 1}), CERR_VAL);
	log_set_quiet(0, quiet);

	REQUIRE_OK(fs_close(&vfs, file));
	quiet = log_set_quiet(0, 1);
	EXPECT_EQ(fs_writeb(&vfs, file, (buf_t){0}), CERR_DESC);
	log_set_quiet(0, quiet);
	fs_free(&vfs);

	END;
}

TEST(fs_writeb_oom)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *vf;
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	byte data[257] = {0};
	buf_t buf      = {.data = data, .used = sizeof(data)};

	mem_oom(1);
	EXPECT_EQ(fs_writeb(&vfs, vf, buf), CERR_MEM);
	mem_oom(0);

	fs_close(&vfs, vf);

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_writeb_valid)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	byte data[] = {0x00, 0x7f, 0xff};
	buf_t buf   = {.data = data, .used = sizeof(data)};

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	EXPECT_EQ(fs_writeb(&fs, f, buf), 0);
	EXPECT_EQ(fs_writeb(&vfs, vf, buf), 0);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	buf_t read = {0};
	buf_init(&read, 8, ALLOC_STD);

	EXPECT_EQ(fs_readb(&fs, STRV(TEST_FILE), &read), 0);
	EXPECT_EQ(read.used, sizeof(data));
	EXPECT_EQ(mem_cmp(read.data, data, sizeof(data)), 0);

	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &read), 0);
	EXPECT_EQ(read.used, sizeof(data));
	EXPECT_EQ(mem_cmp(read.data, data, sizeof(data)), 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	buf_free(&read);
	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_readb)
{
	START;

	EXPECT_EQ(fs_readb(NULL, STRV_NULL, NULL), CERR_VAL);

	END;
}
TEST(fs_readb_not_found)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	buf_t buf = {0};
	buf_init(&buf, 8, ALLOC_STD);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_readb(&fs, STRV(TEST_FILE), &buf), CERR_NOT_FOUND);
	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	buf_free(&buf);
	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_readb_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&vfs, STRV(TEST_FILE));

	buf_t buf = {0};
	buf_init(&buf, 8, ALLOC_STD);

	size_t paths_used = vfs.paths.used;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.paths.used = paths_used;

	buf_free(&buf);
	fs_free(&vfs);

	END;
}

static int truncate_on_resize(alloc_t *alloc, void **ptr, size_t *old_size, size_t new_size)
{
	fs_t *vfs = alloc->priv;
	void *file;
	if (fs_open(vfs, STRV(TEST_FILE), "w", &file) || fs_close(vfs, file)) {
		return 1;
	}

	return alloc_realloc_std(alloc, ptr, old_size, new_size);
}

TEST(fs_readb_truncated)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 1, 1, ALLOC_STD) == NULL);
	void *file;
	REQUIRE_OK(fs_open(&vfs, STRV(TEST_FILE), "w", &file));
	REQUIRE_OK(fs_writes(&vfs, file, STRV("ab")));
	REQUIRE_OK(fs_close(&vfs, file));

	alloc_t alloc = ALLOC_STD;
	alloc.priv    = &vfs;
	alloc.realloc = truncate_on_resize;
	buf_t buf     = {0};
	REQUIRE_OK(buf_init(&buf, 1, alloc) == NULL);
	buf.used = 1;

	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), CERR_DESC);
	EXPECT_EQ(buf.used, 0u);
	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), CERR_OK);
	EXPECT_EQ(buf.used, 0u);

	buf_free(&buf);
	fs_free(&vfs);

	END;
}

TEST(fs_readb_oom)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	fs_writes(&fs, f, STRV("a"));
	fs_writes(&vfs, vf, STRV("a"));

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	buf_t buf = {0};
	log_set_quiet(0, 1);
	buf_init(&buf, 0, ALLOC_STD);
	log_set_quiet(0, 0);

	mem_oom(1);
	EXPECT_EQ(fs_readb(&fs, STRV(TEST_FILE), &buf), CERR_MEM);
	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), CERR_MEM);
	mem_oom(0);

	fs_rmfile(&fs, STRV(TEST_FILE));

	buf_free(&buf);
	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_readb_empty)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	buf_t buf = {0};
	buf_init(&buf, 8, ALLOC_STD);

	EXPECT_EQ(fs_readb(&fs, STRV(TEST_FILE), &buf), 0);
	EXPECT_EQ(buf.used, 0);

	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), 0);
	EXPECT_EQ(buf.used, 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	buf_free(&buf);
	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_readb_bin)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	fs_writes(&fs, f, STRV("ab"));
	fs_writes(&vfs, vf, STRV("ab"));

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	buf_t buf = {0};
	buf_init(&buf, 8, ALLOC_STD);

	EXPECT_EQ(fs_readb(&fs, STRV(TEST_FILE), &buf), 0);
	char val   = 0;
	size_t off = 0;
	mem_copy(&val, sizeof(val), buf_read(&buf, sizeof(val), &off), sizeof(val));
	EXPECT_EQ(val, 'a');

	val = 0;
	off = 0;

	EXPECT_EQ(fs_readb(&vfs, STRV(TEST_FILE), &buf), 0);
	mem_copy(&val, sizeof(val), buf_read(&buf, sizeof(val), &off), sizeof(val));
	EXPECT_EQ(val, 'a');

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	buf_free(&buf);
	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_reads)
{
	START;

	EXPECT_EQ(fs_reads(NULL, STRV_NULL, NULL), CERR_VAL);

	END;
}

TEST(fs_reads_not_found)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	char buf[1] = {0};
	str_t str   = STRB(buf, 0);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_reads(&fs, STRV(TEST_FILE), &str), CERR_NOT_FOUND);
	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_reads_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&vfs, STRV(TEST_FILE));

	char buf[1] = {0};
	str_t str   = STRB(buf, 0);

	size_t paths_used = vfs.paths.used;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.paths.used = paths_used;

	fs_free(&vfs);

	END;
}

TEST(fs_reads_virtual)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 1, 1, ALLOC_STD) == NULL);
	void *file;
	REQUIRE_OK(fs_open(&vfs, STRV(TEST_FILE), "w", &file));
	REQUIRE_OK(fs_writes(&vfs, file, STRV("a\r\nb\r")));
	REQUIRE_OK(fs_close(&vfs, file));

	char data[6] = "old";
	str_t str    = STRB(data, 3);
	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), CERR_OK);
	EXPECT_EQ(str.len, 3u);
	EXPECT_STRN(str.data, "a\nb", str.len);
	EXPECT_EQ(str.data[str.len], '\0');

	REQUIRE_OK(fs_open(&vfs, STRV(TEST_FILE), "w", &file));
	REQUIRE_OK(fs_close(&vfs, file));
	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), CERR_OK);
	EXPECT_EQ(str.len, 0u);
	EXPECT_EQ(str.data[0], '\0');
	fs_free(&vfs);

	END;
}

static u64 fs_test_clock(void)
{
	return 0;
}

static void hide_file_on_resize(log_event_t *event, void *user)
{
	if (event->level == LOG_TRACE && strv_eq(strv_cstr(event->func), STRV("mem_realloc"))) {
		fs_t *vfs = user;
		arr_reset(&vfs->nodes, 0);
	}
}

TEST(fs_reads_missing_during_resize)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 1, 1, ALLOC_STD) == NULL);
	void *file;
	REQUIRE_OK(fs_open(&vfs, STRV(TEST_FILE), "w", &file));
	REQUIRE_OK(fs_writes(&vfs, file, STRV("new\r\n")));
	REQUIRE_OK(fs_close(&vfs, file));

	str_t str = STR("old");
	REQUIRE_OK(str.data == NULL);

	uint nodes_cnt	   = vfs.nodes.cnt;
	int callback	   = log_add_callback(hide_file_on_resize, &vfs, LOG_TRACE);
	log_clock_fn clock = log_set_clock(fs_test_clock);
	int quiet	   = log_set_quiet(0, 1);
	int err		   = fs_reads(&vfs, STRV(TEST_FILE), &str);
	log_set_quiet(0, quiet);
	log_set_clock(clock);
	EXPECT_EQ(log_remove_callback(callback), 0);
	vfs.nodes.cnt = nodes_cnt;

	EXPECT_EQ(err, CERR_NOT_FOUND);
	EXPECT_EQ(str.len, 0u);
	EXPECT_EQ(str.data[0], '\0');
	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), CERR_OK);
	EXPECT_EQ(str.len, 4u);
	EXPECT_STRN(str.data, "new\n", str.len);

	str_free(&str);
	fs_free(&vfs);

	END;
}

TEST(fs_reads_oom)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	fs_writes(&fs, f, STRV("a"));
	fs_writes(&vfs, vf, STRV("a"));

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	char buf[1] = {0};
	str_t str   = STRB(buf, 0);

	mem_oom(1);
	EXPECT_EQ(fs_reads(&fs, STRV(TEST_FILE), &str), CERR_MEM);
	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), CERR_MEM);
	mem_oom(0);

	fs_rmfile(&fs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

#ifdef C_LINUX
static int open_fd_count()
{
	DIR *dir = opendir("/proc/self/fd");
	if (dir == NULL) {
		return -1;
	}
	int count = 0;
	while (readdir(dir) != NULL) {
		count++;
	}
	closedir(dir);
	return count;
}

TEST(fs_read_nonseekable)
{
	START;

	int fds[2];
	EXPECT_EQ(pipe(fds), 0);

	char path[64];
	int length = snprintf(path, sizeof(path), "/proc/self/fd/%d", fds[0]);

	fs_t fs = {0};
	fs_init(&fs, 0, 0, ALLOC_STD);

	buf_t buf = {0};
	str_t str = {0};

	int open_before = open_fd_count();
	EXPECT_EQ(open_before >= 0, 1);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_readb(&fs, STRVN(path, (size_t)length), &buf), CERR_DESC);
	EXPECT_EQ(fs_reads(&fs, STRVN(path, (size_t)length), &str), CERR_DESC);
	log_set_quiet(0, 0);

	EXPECT_EQ(open_fd_count(), open_before);

	fs_free(&fs);
	close(fds[0]);
	close(fds[1]);

	END;
}
#endif

TEST(fs_reads_empty)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	char buf[1] = {0};
	str_t str   = STRB(buf, 0);

	EXPECT_EQ(fs_reads(&fs, STRV(TEST_FILE), &str), 0);
	EXPECT_STRN(str.data, "", str.len);

	str.len = 0;

	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), 0);
	EXPECT_STRN(str.data, "", str.len);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_reads_str)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	fs_writes(&fs, f, STRV("ab"));
	fs_writes(&vfs, vf, STRV("ab"));

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	char buf[4] = {0};
	str_t str   = STRB(buf, 0);

	EXPECT_EQ(fs_reads(&fs, STRV(TEST_FILE), &str), 0);
	EXPECT_STRN(str.data, "ab", str.len);

	str.len = 0;

	EXPECT_EQ(fs_reads(&vfs, STRV(TEST_FILE), &str), 0);
	EXPECT_STRN(str.data, "ab", str.len);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_du)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *f, *vf;
	fs_open(&fs, STRV(TEST_FILE), "w", &f);
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	fs_writes(&fs, f, STRV("a"));
	fs_writes(&vfs, vf, STRV("a"));

	EXPECT_EQ(fs_du(NULL, NULL, NULL), CERR_VAL);

	size_t size;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_du(&fs, NULL, NULL), CERR_VAL);
	EXPECT_EQ(fs_du(&vfs, NULL, NULL), CERR_VAL);
	log_set_quiet(0, 0);

	EXPECT_EQ(fs_du(&fs, f, &size), CERR_OK);
	EXPECT_EQ(size, 1);
	EXPECT_EQ(fs_du(&vfs, vf, &size), CERR_OK);
	EXPECT_EQ(size, 1);

	fs_close(&fs, f);
	fs_close(&vfs, vf);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_du_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *vf;
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	size_t size;
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_du(&vfs, vf, &size), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_close(&vfs, vf);

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_isdir)
{
	START;

	EXPECT_EQ(fs_isdir(NULL, STRV_NULL), 0);

	END;
}

TEST(fs_isdir_dir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	EXPECT_EQ(fs_isdir(&fs, STRV(TEST_DIR)), 1);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_DIR)), 1);

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_isdir_file)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	EXPECT_EQ(fs_isdir(&fs, STRV(TEST_FILE)), 0);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_FILE)), 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_isdir_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&vfs, STRV(TEST_DIR));

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_DIR)), 0);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&vfs);

	END;
}

TEST(fs_isfile)
{
	START;

	EXPECT_EQ(fs_isfile(NULL, STRV_NULL), 0);

	END;
}

TEST(fs_isfile_file)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	EXPECT_EQ(fs_isfile(&fs, STRV(TEST_FILE)), 1);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_FILE)), 1);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_isfile_dir)
{
	START;

	EXPECT_EQ(fs_isfile(NULL, STRV_NULL), 0);

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	EXPECT_EQ(fs_isfile(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_DIR)), 0);

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_isfile_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&vfs, STRV(TEST_FILE));

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_FILE)), 0);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_mkdir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	log_set_quiet(0, 1);
	fs_init(&vfs, 0, 1, ALLOC_STD);
	log_set_quiet(0, 0);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	EXPECT_EQ(fs_mkdir(NULL, STRV_NULL), CERR_VAL);

	mem_oom(1);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR)), CERR_MEM);
	mem_oom(0);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkdir(&fs, STRV_NULL), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&vfs, STRV_NULL), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&fs, STRV("")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&vfs, STRV("")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&fs, STRV(TEST_DIR "/" TEST_DIR)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR "/" TEST_DIR)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&fs, STRV(TEST_FILE "/" TEST_DIR)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_FILE "/" TEST_DIR)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	EXPECT_EQ(fs_mkdir(&fs, STRV(TEST_DIR)), CERR_OK);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR)), CERR_OK);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkdir_oom)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	size_t paths_size = vfs.paths.size;
	vfs.paths.size	  = 0;

	mem_oom(1);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR)), CERR_MEM);
	mem_oom(0);

	vfs.paths.size = paths_size;

	fs_mkdir(&vfs, STRV(TEST_DIR));

	EXPECT_EQ(vfs.nodes.cnt, 1);

	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&vfs);

	END;
}

TEST(fs_mkdir_exist)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkdir(&fs, STRV(TEST_DIR)), CERR_EXIST);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR)), CERR_EXIST);
	log_set_quiet(0, 0);

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkdir_file)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_DIR));
	fs_mkfile(&vfs, STRV(TEST_DIR));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkdir(&fs, STRV(TEST_DIR)), CERR_EXIST);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR)), CERR_EXIST);
	log_set_quiet(0, 0);

	fs_rmfile(&fs, STRV(TEST_DIR));
	fs_rmfile(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkfile)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	log_set_quiet(0, 1);
	fs_init(&vfs, 0, 1, ALLOC_STD);
	log_set_quiet(0, 0);

	EXPECT_EQ(fs_mkfile(NULL, STRV_NULL), CERR_VAL);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkfile(&fs, STRV_NULL), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkfile(&vfs, STRV_NULL), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	mem_oom(1);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), CERR_MEM);
	mem_oom(0);

	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_FILE)), CERR_OK);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), CERR_OK);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkfile(&fs, STRV("")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkfile(&vfs, STRV("")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_DIR "/" TEST_FILE)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_DIR "/" TEST_FILE)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_FILE "/" TEST_FILE)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE "/" TEST_FILE)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkfile_oom)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	size_t paths_size = vfs.paths.size;
	vfs.paths.size	  = 0;

	mem_oom(1);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), CERR_MEM);
	mem_oom(0);

	vfs.paths.size = paths_size;

	fs_mkfile(&vfs, STRV(TEST_FILE));

	EXPECT_EQ(vfs.nodes.cnt, 1);

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_mkfile_exist)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_FILE)), CERR_EXIST);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), CERR_EXIST);
	log_set_quiet(0, 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkfile_dir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_FILE));
	fs_mkdir(&vfs, STRV(TEST_FILE));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_FILE)), CERR_TYPE);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), CERR_TYPE);
	log_set_quiet(0, 0);

	fs_rmdir(&fs, STRV(TEST_FILE));
	fs_rmdir(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkpath)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 4, 1, ALLOC_STD);

	EXPECT_EQ(fs_mkpath(NULL, STRV_NULL, STRV_NULL), CERR_VAL);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkpath(&fs, STRV(TEST_DIR), STRV("a/b/c")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkpath(&vfs, STRV(TEST_DIR), STRV("a/b/c")), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	EXPECT_EQ(fs_mkpath(&fs, STRV(TEST_DIR), STRV("a/b/c")), CERR_OK);
	EXPECT_EQ(fs_mkpath(&vfs, STRV(TEST_DIR), STRV("a/b/c")), CERR_OK);

	EXPECT_EQ(vfs.nodes.cnt, 4);

	fs_rmpath(&fs, STRV(TEST_DIR), STRV("a/b/c"));
	fs_rmpath(&vfs, STRV(TEST_DIR), STRV("a/b/c"));

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_mkpath_existing_parent)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 2, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("parent")));

	EXPECT_EQ(fs_mkpath(&vfs, STRV_NULL, STRV("parent//child/")), CERR_OK);
	EXPECT(fs_isdir(&vfs, STRV("parent/child")));
	EXPECT_EQ(fs_mkpath(&vfs, STRV_NULL, STRV("parent/child")), CERR_OK);
	EXPECT_EQ(vfs.nodes.cnt, 2u);
	fs_free(&vfs);

	END;
}

TEST(fs_mkpath_invalid_path)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 1, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("base")));

	char path[C_MAX_PATH];
	mem_set(path, 'x', sizeof(path));
	EXPECT_EQ(fs_mkpath(NULL, STRV_NULL, STRV("sub")), CERR_VAL);
	EXPECT_EQ(fs_mkpath(&vfs, STRVN(path, sizeof(path)), STRV("sub")), CERR_VAL);
	EXPECT_EQ(fs_mkpath(&vfs, STRV("base"), STRVN(path, sizeof(path))), CERR_VAL);
	EXPECT_EQ(fs_mkpath(&vfs, STRV("base"), STRVN(path, sizeof(path) - 1)), CERR_VAL);
	EXPECT_EQ(fs_mkpath(&vfs, STRV("base"), STRV_NULL), CERR_OK);
	EXPECT_EQ(vfs.nodes.cnt, 1u);
	fs_free(&vfs);

	END;
}

TEST(fs_mkpath_file_conflict)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 2, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("base")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("base/file")));

	int quiet = log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkpath(&vfs, STRV("missing"), STRV("child")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_mkpath(&vfs, STRV("base"), STRV("file/child")), CERR_EXIST);
	log_set_quiet(0, quiet);
	EXPECT(fs_isfile(&vfs, STRV("base/file")));
	EXPECT(!fs_isdir(&vfs, STRV("base/file/child")));
	fs_free(&vfs);

	END;
}

TEST(fs_mkpath_alloc_failure)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(4096)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 2, 1, pool.alloc) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("base")));

	pool.fail_at = pool.calls + 1;
	int quiet    = log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkpath(&vfs, STRV("base"), STRV("sub/child")), CERR_MEM);
	log_set_quiet(0, quiet);
	EXPECT(fs_isdir(&vfs, STRV("base/sub")));
	EXPECT(!fs_isdir(&vfs, STRV("base/sub/child")));

	pool.fail_at = 0;
	EXPECT_EQ(fs_mkpath(&vfs, STRV("base"), STRV("sub/child")), CERR_OK);
	EXPECT(fs_isdir(&vfs, STRV("base/sub/child")));
	EXPECT_EQ(vfs.nodes.cnt, 3u);
	fs_free(&vfs);
	EXPECT(test_alloc_clean(&pool));

	END;
}

TEST(fs_rmdir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	EXPECT_EQ(fs_rmdir(NULL, STRV_NULL), CERR_VAL);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));
	EXPECT_EQ(fs_rmdir(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_rmdir(&vfs, STRV(TEST_DIR)), 0);

	EXPECT_EQ(fs_isdir(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_DIR)), 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmdir_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&vfs, STRV(TEST_FILE));

	size_t paths_used = vfs.paths.used;

	vfs.paths.used = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmdir(&vfs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.paths.used = paths_used;

	fs_rmdir(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_rmdir_file)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_DIR));
	fs_mkfile(&vfs, STRV(TEST_DIR));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmdir(&fs, STRV(TEST_DIR)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_rmdir(&vfs, STRV(TEST_DIR)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_rmfile(&fs, STRV(TEST_DIR));
	fs_rmfile(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmdir_not_found)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmdir(&fs, STRV(TEST_DIR)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_rmdir(&vfs, STRV(TEST_DIR)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmdir_not_empty)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	fs_mkdir(&fs, STRV(TEST_DIR "/a"));
	fs_mkdir(&vfs, STRV(TEST_DIR "/a"));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmdir(&fs, STRV(TEST_DIR)), CERR_NOT_EMPTY);
	EXPECT_EQ(fs_rmdir(&vfs, STRV(TEST_DIR)), CERR_NOT_EMPTY);
	log_set_quiet(0, 0);

	fs_rmdir(&fs, STRV(TEST_DIR "/a"));
	fs_rmdir(&vfs, STRV(TEST_DIR "/a"));

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmfile)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	EXPECT_EQ(fs_rmfile(NULL, STRV_NULL), CERR_VAL);

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	EXPECT_EQ(fs_rmfile(&fs, STRV(TEST_FILE)), 0);
	EXPECT_EQ(fs_rmfile(&vfs, STRV(TEST_FILE)), 0);

	EXPECT_EQ(fs_isfile(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_DIR)), 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmfile_arr)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&vfs, STRV(TEST_FILE));

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmfile(&vfs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

TEST(fs_rmfile_dir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&fs, STRV(TEST_FILE));
	fs_mkdir(&vfs, STRV(TEST_FILE));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmfile(&fs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_rmfile(&vfs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_rmdir(&fs, STRV(TEST_FILE));
	fs_rmdir(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmfile_not_found)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmfile(&fs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_rmfile(&vfs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_rmpath)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 6, 1, ALLOC_STD) == NULL);

	EXPECT_EQ(fs_rmpath(NULL, STRV_NULL, STRV_NULL), CERR_VAL);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmpath(&vfs, STRV(TEST_DIR), STRV("a/b/c")), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	REQUIRE_OK(fs_mkdir(&vfs, STRV(TEST_DIR)));
	REQUIRE_OK(fs_mkpath(&vfs, STRV(TEST_DIR), STRV("a/b/c")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV(TEST_DIR "/a/b/c/" TEST_FILE)));
	REQUIRE_OK(fs_mkfile(&vfs, STRV(TEST_DIR "/a/file")));

	EXPECT_EQ(fs_rmpath(&vfs, STRV(TEST_DIR), STRV("a/b/c/")), CERR_OK);
	EXPECT(fs_isdir(&vfs, STRV(TEST_DIR)));
	EXPECT(!fs_isdir(&vfs, STRV(TEST_DIR "/a")));
	EXPECT(!fs_isdir(&vfs, STRV(TEST_DIR "/a/b")));
	EXPECT(!fs_isdir(&vfs, STRV(TEST_DIR "/a/b/c")));
	EXPECT(!fs_isfile(&vfs, STRV(TEST_DIR "/a/b/c/" TEST_FILE)));
	EXPECT(!fs_isfile(&vfs, STRV(TEST_DIR "/a/file")));
	fs_free(&vfs);

	END;
}

TEST(fs_rmpath_invalid_path)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 2, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("base")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("base/keep")));

	char path[C_MAX_PATH];
	mem_set(path, 'x', sizeof(path));
	EXPECT_EQ(fs_rmpath(&vfs, STRVN(path, sizeof(path)), STRV("keep")), CERR_VAL);
	EXPECT_EQ(fs_rmpath(&vfs, STRV("base"), STRVN(path, sizeof(path))), CERR_VAL);
	EXPECT_EQ(fs_rmpath(&vfs, STRV("base"), STRVN(path, sizeof(path) - 1)), CERR_VAL);
	EXPECT_EQ(fs_rmpath(&vfs, STRV("base"), STRV_NULL), CERR_OK);
	EXPECT(fs_isdir(&vfs, STRV("base")));
	EXPECT(fs_isfile(&vfs, STRV("base/keep")));
	fs_free(&vfs);

	END;
}

TEST(fs_rmpath_list_error)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 2, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/file")));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmpath(&vfs, STRV_NULL, STRV("dir/missing")), CERR_NOT_FOUND);
	EXPECT_EQ(fs_rmpath(&vfs, STRV_NULL, STRV("dir/file")), CERR_TYPE);
	log_set_quiet(0, 0);
	EXPECT(fs_isdir(&vfs, STRV("dir")));
	EXPECT(fs_isfile(&vfs, STRV("dir/file")));
	fs_free(&vfs);

	END;
}

TEST(fs_rmpath_alloc_failure)
{
	START;

	test_alloc_slot_t slots[TEST_ALLOC_SLOTS(4096)];
	test_alloc_t pool;
	test_alloc_init(&pool, slots, sizeof(slots) / sizeof(*slots));
	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 6, 1, pool.alloc) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/a")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/b")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/c")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/d")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/e")));

	size_t live = pool.live_count;
	for (size_t i = 1; i <= 3; i++) {
		pool.fail_at = pool.calls + i;
		log_set_quiet(0, 1);
		EXPECT_EQ(fs_rmpath(&vfs, STRV_NULL, STRV("dir")), CERR_MEM);
		log_set_quiet(0, 0);
		EXPECT_EQ(pool.live_count, live);
		EXPECT(fs_isfile(&vfs, STRV("dir/a")));
		EXPECT(fs_isfile(&vfs, STRV("dir/e")));
	}

	pool.fail_at = 0;
	EXPECT_EQ(fs_rmpath(&vfs, STRV_NULL, STRV("dir")), CERR_OK);
	EXPECT(!fs_isdir(&vfs, STRV("dir")));
	fs_free(&vfs);
	EXPECT(test_alloc_clean(&pool));

	END;
}

TEST(fs_rmpath_file_error)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 3, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir//a")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/b")));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmpath(&vfs, STRV_NULL, STRV("dir")), CERR_NOT_FOUND);
	log_set_quiet(0, 0);
	EXPECT(fs_isfile(&vfs, STRV("dir//a")));
	EXPECT(fs_isfile(&vfs, STRV("dir/b")));
	fs_free(&vfs);

	END;
}

TEST(fs_rmpath_not_empty)
{
	START;

	fs_t vfs = {0};
	REQUIRE_OK(fs_init(&vfs, 5, 1, ALLOC_STD) == NULL);
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir")));
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir/sub")));
	REQUIRE_OK(fs_mkdir(&vfs, STRV("dir/sub/other")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/sub/file")));
	REQUIRE_OK(fs_mkfile(&vfs, STRV("dir/keep")));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmpath(&vfs, STRV_NULL, STRV("dir/sub")), CERR_NOT_EMPTY);
	log_set_quiet(0, 0);
	EXPECT(!fs_isfile(&vfs, STRV("dir/sub/file")));
	EXPECT(fs_isdir(&vfs, STRV("dir/sub/other")));
	EXPECT(fs_isfile(&vfs, STRV("dir/keep")));
	fs_free(&vfs);

	END;
}

TEST(fs_dir_mk_is_rm)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	EXPECT_EQ(fs_isdir(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_DIR)), 0);

	EXPECT_EQ(fs_mkdir(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_mkdir(&vfs, STRV(TEST_DIR)), 0);

	EXPECT_EQ(fs_isdir(&fs, STRV(TEST_DIR)), 1);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_DIR)), 1);

	EXPECT_EQ(fs_rmdir(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_rmdir(&vfs, STRV(TEST_DIR)), 0);

	EXPECT_EQ(fs_isdir(&fs, STRV(TEST_DIR)), 0);
	EXPECT_EQ(fs_isdir(&vfs, STRV(TEST_DIR)), 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_file_mk_is_rm)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	EXPECT_EQ(fs_isfile(&fs, STRV(TEST_FILE)), 0);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_FILE)), 0);

	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_FILE)), 0);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), 0);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_mkfile(&fs, STRV(TEST_FILE)), CERR_EXIST);
	EXPECT_EQ(fs_mkfile(&vfs, STRV(TEST_FILE)), CERR_EXIST);
	log_set_quiet(0, 0);

	EXPECT_EQ(fs_isfile(&fs, STRV(TEST_FILE)), 1);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_FILE)), 1);

	EXPECT_EQ(fs_rmfile(&fs, STRV(TEST_FILE)), 0);
	EXPECT_EQ(fs_rmfile(&vfs, STRV(TEST_FILE)), 0);

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_rmfile(&fs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	EXPECT_EQ(fs_rmfile(&vfs, STRV(TEST_FILE)), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	EXPECT_EQ(fs_isfile(&fs, STRV(TEST_FILE)), 0);
	EXPECT_EQ(fs_isfile(&vfs, STRV(TEST_FILE)), 0);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_resolve)
{
	START;

	fs_t fs = {0}, vfs = {0};
	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	path_t out = {0};
	char buf[C_MAX_PATH];
	str_t cwd = STRB(buf, 0);
	EXPECT_EQ(fs_resolve(NULL, STRV_NULL, STRV("."), &out), CERR_VAL);
	EXPECT_EQ(fs_resolve(&fs, STRV_NULL, STRV("."), NULL), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&fs, &cwd), CERR_OK);
	EXPECT_EQ(fs_resolve(&fs, STRV_NULL, STRV("."), &out), CERR_OK);
	EXPECT_EQ(strv_eq(STRVS(out), STRVS(cwd)), 1);

	EXPECT_EQ(fs_resolve(&vfs, STRV_NULL, STRV("../../"), &out), CERR_OK);
	EXPECT_EQ(strv_eq(STRVS(out), STRV(SEP)), 1);
	EXPECT_EQ(fs_resolve(&vfs, STRV_NULL, STRV("app/./vendor"), &out), CERR_OK);
	EXPECT_EQ(strv_eq(STRVS(out), STRV(SEP "app" SEP "vendor")), 1);
	EXPECT_EQ(fs_resolve(&vfs, STRVS(out), STRV("../lib"), &out), CERR_OK);
	EXPECT_EQ(strv_eq(STRVS(out), STRV(SEP "app" SEP "lib")), 1);
	EXPECT_EQ(fs_resolve(&vfs, STRV("relative"), STRV("."), &out), CERR_VAL);
	EXPECT_EQ(strv_eq(STRVS(out), STRV(SEP "app" SEP "lib")), 1);

	fs_free(&vfs);
	fs_free(&fs);
	END;
}

TEST(fs_getcwd)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	char buf[256];
	str_t path = STRB(buf, sizeof(buf));

	str_t path_null = STR_NULL;
	str_t path_val	= {.data = buf, .size = 0};
	str_t path_oom	= {.data = buf, .size = 1};

	EXPECT_EQ(fs_getcwd(NULL, NULL), CERR_VAL);
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_getcwd(&fs, NULL), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&vfs, NULL), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&fs, &path_null), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&vfs, &path_null), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&fs, &path_val), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&vfs, &path_val), CERR_VAL);
	EXPECT_EQ(fs_getcwd(&fs, &path_oom), CERR_MEM);
	EXPECT_EQ(fs_getcwd(&vfs, &path_oom), CERR_MEM);
	log_set_quiet(0, 0);

	EXPECT_EQ(fs_getcwd(&fs, &path), CERR_OK);
	EXPECT_EQ(fs_getcwd(&vfs, &path), CERR_OK);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_lsdir)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	strbuf_t dirs  = {0};
	strbuf_t vdirs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 4, 1, ALLOC_STD);

	log_set_quiet(0, 1);
	strbuf_init(&dirs, 0, 0, ALLOC_STD);
	strbuf_init(&vdirs, 0, 0, ALLOC_STD);
	log_set_quiet(0, 0);

	strv_t path = STRV(TEST_DIR);
	strv_t not  = STRV("not/");

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));
	fs_mkdir(&fs, STRV(TEST_DIR "_"));
	fs_mkdir(&vfs, STRV(TEST_DIR "_"));

	fs_mkfile(&fs, STRV(TEST_DIR "/a.txt"));
	fs_mkfile(&vfs, STRV(TEST_DIR "/a.txt"));
	fs_mkdir(&fs, STRV(TEST_DIR "/a"));
	fs_mkdir(&vfs, STRV(TEST_DIR "/a"));
	fs_mkdir(&fs, STRV(TEST_DIR "/b"));
	fs_mkdir(&vfs, STRV(TEST_DIR "/b"));
	fs_mkdir(&fs, STRV(TEST_DIR "/c"));
	fs_mkdir(&vfs, STRV(TEST_DIR "/c"));
	fs_mkdir(&fs, STRV(TEST_DIR "_/a"));
	fs_mkdir(&vfs, STRV(TEST_DIR "_/a"));

	EXPECT_EQ(fs_lsdir(&fs, STRV_NULL, NULL), CERR_VAL);
	EXPECT_EQ(fs_lsdir(&vfs, STRV_NULL, NULL), CERR_VAL);
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_lsdir(&fs, not, &dirs), CERR_NOT_FOUND);
	EXPECT_EQ(fs_lsdir(&vfs, not, &vdirs), CERR_NOT_FOUND);
	log_set_quiet(0, 0);
	mem_oom(1);
	EXPECT_EQ(fs_lsdir(&fs, path, &dirs), CERR_MEM);
	EXPECT_EQ(fs_lsdir(&vfs, path, &vdirs), CERR_MEM);
	mem_oom(0);
	EXPECT_EQ(fs_lsdir(&fs, path, &dirs), 0);
	EXPECT_EQ(fs_lsdir(&vfs, path, &vdirs), 0);

	EXPECT_EQ(dirs.off.cnt, 3);
	EXPECT_EQ(vdirs.off.cnt, 3);

	strv_t dir;
	strv_t vdir;

	dir  = strbuf_get(&dirs, 0);
	vdir = strbuf_get(&vdirs, 0);
	EXPECT_STRN(dir.data, "a", dir.len);
	EXPECT_STRN(vdir.data, "a", vdir.len);
	dir  = strbuf_get(&dirs, 1);
	vdir = strbuf_get(&vdirs, 1);
	EXPECT_STRN(dir.data, "b", dir.len);
	EXPECT_STRN(vdir.data, "b", vdir.len);
	dir  = strbuf_get(&dirs, 2);
	vdir = strbuf_get(&vdirs, 2);
	EXPECT_STRN(dir.data, "c", dir.len);
	EXPECT_STRN(vdir.data, "c", vdir.len);

	strbuf_free(&dirs);
	strbuf_free(&vdirs);

	strbuf_init(&dirs, 1, 1, ALLOC_STD);
	strbuf_init(&vdirs, 1, 1, ALLOC_STD);

	mem_oom(1);
	EXPECT_EQ(fs_lsdir(&fs, path, &dirs), CERR_MEM);
	EXPECT_EQ(fs_lsdir(&vfs, path, &vdirs), CERR_MEM);
	mem_oom(0);

	fs_rmdir(&fs, STRV(TEST_DIR "_/a"));
	fs_rmdir(&vfs, STRV(TEST_DIR "_/a"));
	fs_rmdir(&fs, STRV(TEST_DIR "/c"));
	fs_rmdir(&vfs, STRV(TEST_DIR "/c"));
	fs_rmdir(&fs, STRV(TEST_DIR "/b"));
	fs_rmdir(&vfs, STRV(TEST_DIR "/b"));
	fs_rmdir(&fs, STRV(TEST_DIR "/a"));
	fs_rmdir(&vfs, STRV(TEST_DIR "/a"));
	fs_rmfile(&fs, STRV(TEST_DIR "/a.txt"));
	fs_rmfile(&vfs, STRV(TEST_DIR "/a.txt"));

	fs_rmdir(&fs, STRV(TEST_DIR "_"));
	fs_rmdir(&vfs, STRV(TEST_DIR "_"));
	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	strbuf_free(&dirs);
	strbuf_free(&vdirs);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_lsdir_arr)
{
	START;

	fs_t vfs = {0};

	strbuf_t dirs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&vfs, STRV(TEST_DIR));

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_lsdir(&vfs, STRV(TEST_DIR), &dirs), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&vfs);

	END;
}

TEST(fs_lsdir_file)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	strbuf_t dirs = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_lsdir(&fs, STRV(TEST_FILE), &dirs), CERR_TYPE);
	EXPECT_EQ(fs_lsdir(&vfs, STRV(TEST_FILE), &dirs), CERR_TYPE);
	log_set_quiet(0, 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_lsfile)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	strbuf_t files	= {0};
	strbuf_t vfiles = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 4, 1, ALLOC_STD);

	log_set_quiet(0, 1);
	strbuf_init(&files, 0, 0, ALLOC_STD);
	strbuf_init(&vfiles, 0, 0, ALLOC_STD);
	log_set_quiet(0, 0);

	strv_t path = STRV(TEST_DIR);
	strv_t not  = STRV("not/");

	fs_mkdir(&fs, STRV(TEST_DIR));
	fs_mkdir(&vfs, STRV(TEST_DIR));

	fs_mkdir(&fs, STRV(TEST_DIR "/a"));
	fs_mkdir(&vfs, STRV(TEST_DIR "/a"));
	fs_mkdir(&fs, STRV(TEST_DIR "/b"));
	fs_mkdir(&vfs, STRV(TEST_DIR "/b"));
	fs_mkfile(&fs, STRV(TEST_DIR "/a.txt"));
	fs_mkfile(&vfs, STRV(TEST_DIR "/a.txt"));
	fs_mkfile(&fs, STRV(TEST_DIR "/b.txt"));
	fs_mkfile(&vfs, STRV(TEST_DIR "/b.txt"));
	fs_mkfile(&fs, STRV(TEST_DIR "/c.txt"));
	fs_mkfile(&vfs, STRV(TEST_DIR "/c.txt"));
	fs_mkfile(&fs, STRV(TEST_DIR "/b/a.txt"));
	fs_mkfile(&vfs, STRV(TEST_DIR "/b/a.txt"));

	EXPECT_EQ(fs_lsfile(&fs, STRV_NULL, NULL), CERR_VAL);
	EXPECT_EQ(fs_lsfile(&vfs, STRV_NULL, NULL), CERR_VAL);
	log_set_quiet(0, 1);
	EXPECT_EQ(fs_lsfile(&fs, not, &files), CERR_NOT_FOUND);
	EXPECT_EQ(fs_lsfile(&vfs, not, &vfiles), CERR_NOT_FOUND);
	log_set_quiet(0, 0);
	mem_oom(1);
	EXPECT_EQ(fs_lsfile(&fs, path, &files), CERR_MEM);
	EXPECT_EQ(fs_lsfile(&vfs, path, &vfiles), CERR_MEM);
	mem_oom(0);
	EXPECT_EQ(fs_lsfile(&fs, path, &files), 0);
	EXPECT_EQ(fs_lsfile(&vfs, path, &vfiles), 0);

	strv_t dir;
	strv_t vdir;

	dir  = strbuf_get(&files, 0);
	vdir = strbuf_get(&vfiles, 0);
	EXPECT_STRN(dir.data, "a.txt", dir.len);
	EXPECT_STRN(vdir.data, "a.txt", vdir.len);
	dir  = strbuf_get(&files, 1);
	vdir = strbuf_get(&vfiles, 1);
	EXPECT_STRN(dir.data, "b.txt", dir.len);
	EXPECT_STRN(vdir.data, "b.txt", vdir.len);
	dir  = strbuf_get(&files, 2);
	vdir = strbuf_get(&vfiles, 2);
	EXPECT_STRN(dir.data, "c.txt", dir.len);
	EXPECT_STRN(vdir.data, "c.txt", vdir.len);

	strbuf_free(&files);
	strbuf_free(&vfiles);

	strbuf_init(&files, 1, 5, ALLOC_STD);
	strbuf_init(&vfiles, 1, 5, ALLOC_STD);

	mem_oom(1);
	EXPECT_EQ(fs_lsfile(&fs, path, &files), CERR_MEM);
	EXPECT_EQ(fs_lsfile(&vfs, path, &vfiles), CERR_MEM);
	mem_oom(0);

	fs_rmfile(&fs, STRV(TEST_DIR "/b/a.txt"));
	fs_rmfile(&vfs, STRV(TEST_DIR "/b/a.txt"));
	fs_rmfile(&fs, STRV(TEST_DIR "/c.txt"));
	fs_rmfile(&vfs, STRV(TEST_DIR "/c.txt"));
	fs_rmfile(&fs, STRV(TEST_DIR "/b.txt"));
	fs_rmfile(&vfs, STRV(TEST_DIR "/b.txt"));
	fs_rmfile(&fs, STRV(TEST_DIR "/a.txt"));
	fs_rmfile(&vfs, STRV(TEST_DIR "/a.txt"));
	fs_rmdir(&fs, STRV(TEST_DIR "/b"));
	fs_rmdir(&vfs, STRV(TEST_DIR "/b"));
	fs_rmdir(&fs, STRV(TEST_DIR "/a"));
	fs_rmdir(&vfs, STRV(TEST_DIR "/a"));

	fs_rmdir(&fs, STRV(TEST_DIR));
	fs_rmdir(&vfs, STRV(TEST_DIR));

	strbuf_free(&files);
	strbuf_free(&vfiles);

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(fs_lsfile_arr)
{
	START;

	fs_t vfs = {0};

	strbuf_t files = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkdir(&vfs, STRV(TEST_DIR));

	uint nodes_cnt = vfs.nodes.cnt;

	vfs.nodes.cnt = 0;

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_lsfile(&vfs, STRV(TEST_DIR), &files), CERR_NOT_FOUND);
	log_set_quiet(0, 0);

	vfs.nodes.cnt = nodes_cnt;

	fs_rmdir(&vfs, STRV(TEST_DIR));

	fs_free(&vfs);

	END;
}

TEST(fs_lsfile_file)
{
	START;

	fs_t fs	 = {0};
	fs_t vfs = {0};

	strbuf_t files = {0};

	fs_init(&fs, 0, 0, ALLOC_STD);
	fs_init(&vfs, 1, 1, ALLOC_STD);

	fs_mkfile(&fs, STRV(TEST_FILE));
	fs_mkfile(&vfs, STRV(TEST_FILE));

	log_set_quiet(0, 1);
	EXPECT_EQ(fs_lsfile(&fs, STRV(TEST_FILE), &files), CERR_TYPE);
	EXPECT_EQ(fs_lsfile(&vfs, STRV(TEST_FILE), &files), CERR_TYPE);
	log_set_quiet(0, 0);

	fs_rmfile(&fs, STRV(TEST_FILE));
	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&fs);
	fs_free(&vfs);

	END;
}

TEST(dput_fs)
{
	START;

	fs_t vfs = {0};

	fs_init(&vfs, 1, 1, ALLOC_STD);

	void *vf;
	void *n = (void *)2;
	fs_open(&vfs, STRV(TEST_FILE), "w", &vf);
	log_set_quiet(0, 1);
	EXPECT_EQ(dputf(DST_FS(&vfs, n), "%s", "a"), 0);
	EXPECT_EQ(dputs(DST_FS(&vfs, n), STRV("b")), 0);
	log_set_quiet(0, 0);
	EXPECT_EQ(dputf(DST_FS(&vfs, vf), "%s", "a"), 1);
	EXPECT_EQ(dputs(DST_FS(&vfs, vf), STRV("b")), 1);
	fs_close(&vfs, vf);

	char buf[4] = {0};
	str_t str   = STRB(buf, 0);

	fs_reads(&vfs, STRV(TEST_FILE), &str);

	EXPECT_STRN(str.data, "ab", str.len);

	fs_rmfile(&vfs, STRV(TEST_FILE));

	fs_free(&vfs);

	END;
}

STEST(fs)
{
	SSTART;

	RUN(fs_init_free);
	RUN(fs_init_allocation_failure);
	RUN(fs_init_large_capacity);
	RUN(fs_open);
	RUN(fs_open_append);
	RUN(fs_open_arr);
	RUN(fs_open_dir);
	RUN(fs_open_empty_path);
	RUN(fs_open_r_not_found);
	RUN(fs_open_w_does_not_exist);
	RUN(fs_open_wb_does_not_exist);
	RUN(fs_open_w_does_not_exist_folder);
	RUN(fs_open_r_exist);
	RUN(fs_open_path_oom);
	RUN(fs_open_data_oom);
	RUN(fs_close);
	RUN(fs_close_valid);
	RUN(fs_close_arr);
	RUN(fs_writes);
	RUN(fs_writes_invalid);
	RUN(fs_writes_not_found);
	RUN(fs_writes_desc);
	RUN(fs_writes_oom);
	RUN(fs_writes_valid);
	RUN(fs_writeb);
	RUN(fs_writeb_invalid);
	RUN(fs_writeb_empty);
	RUN(fs_writeb_oom);
	RUN(fs_writeb_valid);
	RUN(fs_readb);
	RUN(fs_readb_not_found);
	RUN(fs_readb_arr);
	RUN(fs_readb_truncated);
	RUN(fs_readb_oom);
	RUN(fs_readb_empty);
	RUN(fs_readb_bin);
	RUN(fs_reads);
	RUN(fs_reads_not_found);
	RUN(fs_reads_arr);
	RUN(fs_reads_virtual);
	RUN(fs_reads_missing_during_resize);
	RUN(fs_reads_oom);
#ifdef C_LINUX
	RUN(fs_read_nonseekable);
#endif
	RUN(fs_reads_empty);
	RUN(fs_reads_str);
	RUN(fs_du);
	RUN(fs_du_arr);
	RUN(fs_isdir);
	RUN(fs_isdir_dir);
	RUN(fs_isdir_file);
	RUN(fs_isdir_arr);
	RUN(fs_isfile);
	RUN(fs_isfile_file);
	RUN(fs_isfile_dir);
	RUN(fs_isfile_arr);
	RUN(fs_mkdir);
	RUN(fs_mkdir_oom);
	RUN(fs_mkdir_exist);
	RUN(fs_mkdir_file);
	RUN(fs_mkfile);
	RUN(fs_mkfile_oom);
	RUN(fs_mkfile_exist);
	RUN(fs_mkfile_dir);
	RUN(fs_mkpath);
	RUN(fs_mkpath_existing_parent);
	RUN(fs_mkpath_invalid_path);
	RUN(fs_mkpath_file_conflict);
	RUN(fs_mkpath_alloc_failure);
	RUN(fs_rmdir);
	RUN(fs_rmdir_arr);
	RUN(fs_rmdir_file);
	RUN(fs_rmdir_not_found);
	RUN(fs_rmdir_not_empty);
	RUN(fs_rmfile);
	RUN(fs_rmfile_arr);
	RUN(fs_rmfile_dir);
	RUN(fs_rmfile_not_found);
	RUN(fs_rmpath);
	RUN(fs_rmpath_invalid_path);
	RUN(fs_rmpath_list_error);
	RUN(fs_rmpath_alloc_failure);
	RUN(fs_rmpath_file_error);
	RUN(fs_rmpath_not_empty);
	RUN(fs_dir_mk_is_rm);
	RUN(fs_file_mk_is_rm);
	RUN(fs_resolve);
	RUN(fs_getcwd);
	RUN(fs_lsdir);
	RUN(fs_lsdir_arr);
	RUN(fs_lsdir_file);
	RUN(fs_lsfile);
	RUN(fs_lsfile_arr);
	RUN(fs_lsfile_file);
	RUN(dput_fs);

	SEND;
}
