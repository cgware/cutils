#ifndef PROC_H
#define PROC_H

#include "arr.h"
#include "cproc.h"
#include "str.h"

typedef struct proc_dlsym_s {
	strv_t name;
	void *sym;
} proc_dlsym_t;

typedef struct proc_dllib_s {
	str_t name;
	arr_t dlsyms;
	int main;
} proc_dllib_t;

typedef cerr_t (*proc_run_capture_fn)(void *ctx, const char *const argv[], cproc_output_fn read_output, void *user, int *exit_code);

typedef struct proc_s {
	str_t buf;
	str_t env;
	str_t hostname;
	arr_t dllibs;
	alloc_t alloc;
	int virt;
	proc_run_capture_fn run_capture;
	void *run_ctx;
} proc_t;

proc_t *proc_init(proc_t *proc, size_t buf_size, int virt, alloc_t alloc);
void proc_free(proc_t *proc);

int proc_cmd(proc_t *proc, strv_t cmd);
cerr_t proc_run_capture(proc_t *proc, const char *const argv[], cproc_output_fn read_output, void *user, int *exit_code);
int proc_gethostname(proc_t *proc, char *name, size_t len);

strv_t proc_getenv(proc_t *proc, strv_t name);
int proc_setenv(proc_t *proc, strv_t name, strv_t val, int overwrite);
int proc_unsetenv(proc_t *proc, strv_t name);

int proc_setdlsym(proc_t *proc, strv_t lib, strv_t name, void *sym);
int proc_setdlmain(proc_t *proc, strv_t name, void *sym);
int proc_dlopen(proc_t *proc, strv_t name, void **lib);
int proc_dlmain(proc_t *proc, void **lib);
int proc_dlsym(proc_t *proc, void *lib, strv_t name, void **sym);
int proc_dlclose(proc_t *proc, void *lib);

#endif
