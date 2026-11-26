#ifndef OSCOMPAT_MEMORY_H
#define OSCOMPAT_MEMORY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct OsMemoryInfo {
	uint64_t totalPhysicalBytes;
	uint64_t availablePhysicalBytes;
	uint64_t commitLimitBytes;
	uint64_t commitUsedBytes;
	uint64_t swapTotalBytes;
	uint64_t swapFreeBytes;
};

int os_memory_info(struct OsMemoryInfo* out);

#ifdef __cplusplus
}
#endif

#endif
