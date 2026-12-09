#include "log.h"
#include "mem.h"
#include "test.h"

STEST(alloc);
STEST(args);
STEST(arr);
STEST(buf);
STEST(cbuf);
STEST(cmath);
STEST(dict);
STEST(fs);
STEST(list);
STEST(loc);
STEST(log);
STEST(mem);
STEST(path);
STEST(proc);
STEST(schema);
STEST(sock);
STEST(str);
STEST(strbuf);
STEST(strv);
STEST(strvbuf);
STEST(tbl);
STEST(test_alloc);
STEST(tree);
STEST(type);

TEST(cutils)
{
	SSTART;
	RUN(alloc);
	RUN(args);
	RUN(arr);
	RUN(buf);
	RUN(cbuf);
	RUN(cmath);
	RUN(dict);
	RUN(fs);
	RUN(list);
	RUN(loc);
	RUN(log);
	RUN(mem);
	RUN(path);
	RUN(proc);
	RUN(schema);
	RUN(sock);
	RUN(str);
	RUN(strbuf);
	RUN(strv);
	RUN(strvbuf);
	RUN(tbl);
	RUN(test_alloc);
	RUN(tree);
	RUN(type);
	SEND;
}

int main(int argc, char **argv)
{
	c_print_init();

	log_add_output(DST_STD(), LOG_WARN, 1, 1);

	t_runner_t runner;
	t_runner_config_t config = {.dst = DST_STD(), .wdst = WDST_STD()};
	int status		 = t_runner_init(&runner, config, argc, argv);
	if (status != 0) {
		return status < 0;
	}

	t_run(&runner, test_cutils, 1);

	int ret = t_finish(&runner);

	mem_print_stats(&runner.mem_stats, DST_STD());

	if (mem_check_stats(&runner.mem_stats)) {
		ret = 1;
	}

	t_runner_free(&runner);
	return ret;
}
