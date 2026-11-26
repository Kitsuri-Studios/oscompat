#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <oscompat/common.h>
#include <oscompat/file.h>
#include <oscompat/memory.h>

#if OSCOMPAT_WINDOWS

#include <windows.h>
#include <psapi.h>

int os_memory_info(struct OsMemoryInfo* out) {
	MEMORYSTATUSEX status;
	PERFORMANCE_INFORMATION performance;

	if (out == NULL) {
		errno = EINVAL;
		return -1;
	}
	memset(&status, 0, sizeof status);
	status.dwLength = sizeof status;
	if (GlobalMemoryStatusEx(&status) == 0) {
		os_set_system_error();
		return -1;
	}
	memset(&performance, 0, sizeof performance);
	if (GetPerformanceInfo(&performance, sizeof performance) == 0) {
		os_set_system_error();
		return -1;
	}
	out->totalPhysicalBytes = status.ullTotalPhys;
	out->availablePhysicalBytes = status.ullAvailPhys;
	out->commitLimitBytes = (uint64_t)performance.CommitLimit * performance.PageSize;
	out->commitUsedBytes = (uint64_t)performance.CommitTotal * performance.PageSize;
	out->swapTotalBytes = status.ullTotalPageFile > status.ullTotalPhys ? status.ullTotalPageFile - status.ullTotalPhys : 0;
	out->swapFreeBytes = status.ullAvailPageFile > status.ullAvailPhys ? status.ullAvailPageFile - status.ullAvailPhys : 0;
	return 0;
}

#else

#include <unistd.h>

#define OS_MEMINFO_FIELDS 4

static const char* FIELDS[OS_MEMINFO_FIELDS] = {
	"MemTotal:",
	"MemAvailable:",
	"SwapTotal:",
	"SwapFree:",
};

static int osReadField(const char* line, uint64_t* out) {
	char* end = NULL;
	unsigned long long value = strtoull(line, &end, 10);

	if (end == line) {
		return -1;
	}
	*out = (uint64_t)value * 1024u;
	return 0;
}

static void osParseLine(char* line, uint64_t* values, int* seen) {
	unsigned index;

	for (index = 0; index < OS_MEMINFO_FIELDS; index++) {
		size_t length = strlen(FIELDS[index]);
		uint64_t value = 0;

		if (strncmp(line, FIELDS[index], length) != 0) {
			continue;
		}
		if (osReadField(line + length, &value) == 0) {
			values[index] = value;
			seen[index] = 1;
		}
	}
}

int os_memory_info(struct OsMemoryInfo* out) {
	char* data = NULL;
	char* cursor;
	size_t size = 0;
	uint64_t values[OS_MEMINFO_FIELDS];
	int seen[OS_MEMINFO_FIELDS];
	int index;

	if (out == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (os_read_file("/proc/meminfo", &data, &size) != 0) {
		return -1;
	}
	memset(values, 0, sizeof values);
	memset(seen, 0, sizeof seen);
	cursor = data;
	while (*cursor != '\0') {
		char* newline = strchr(cursor, '\n');

		if (newline != NULL) {
			*newline = '\0';
		}
		osParseLine(cursor, values, seen);
		if (newline == NULL) {
			break;
		}
		cursor = newline + 1;
	}
	free(data);
	if (!seen[0] || !seen[1]) {
		errno = EIO;
		return -1;
	}
	for (index = 0; index < OS_MEMINFO_FIELDS; index++) {
		if (!seen[index]) {
			values[index] = 0;
		}
	}
	out->totalPhysicalBytes = values[0];
	out->availablePhysicalBytes = values[1];
	out->commitLimitBytes = 0;
	out->commitUsedBytes = 0;
	out->swapTotalBytes = values[2];
	out->swapFreeBytes = values[3];
	return 0;
}

#endif
