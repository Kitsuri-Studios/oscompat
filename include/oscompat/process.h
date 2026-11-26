#ifndef OSCOMPAT_PROCESS_H
#define OSCOMPAT_PROCESS_H

#include <stddef.h>
#include <stdint.h>

#include <oscompat/common.h>

#ifdef __cplusplus
extern "C" {
#endif

struct OsProcessInfo {
	int pid;
	int ppid;
	unsigned session;
	char name[64];
	char exe[OSCOMPAT_PATH_MAX];
	uint64_t startTimeMs;
	uint64_t workSetBytes;
	uint64_t privateBytes;
};

/* Run argv and capture its standard output into out, blocking until the child exits. */
int os_run_capture(const char* const* argv, char* out, size_t outSize, int* exitCode);

/* Run argv discarding its standard output and standard error, blocking until the child exits. */
int os_run(const char* const* argv, int* exitCode);

/* Return the identifier of the calling process. */
int os_process_id(void);

int os_process_list(struct OsProcessInfo* buf, size_t cap, size_t* count);
int os_process_terminate(int pid, int graceful);
int os_process_alive(int pid, uint64_t startTimeMs);
int os_process_is_critical(int pid);

#ifdef __cplusplus
}
#endif

#endif
