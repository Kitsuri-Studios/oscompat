#include "test_util.h"

#include <errno.h>

#include <oscompat/memory.h>

static void osTestMemoryInfo(void) {
	struct OsMemoryInfo info;

	memset(&info, 0, sizeof info);
	TEST_INT_EQ(0, os_memory_info(&info));
	TEST_ASSERT(info.totalPhysicalBytes > 0);
	TEST_ASSERT(info.availablePhysicalBytes <= info.totalPhysicalBytes);
	TEST_ASSERT(info.swapFreeBytes <= info.swapTotalBytes);
	TEST_ASSERT(info.commitUsedBytes <= info.commitLimitBytes || info.commitLimitBytes == 0);
}

static void osTestMemoryRejectsNull(void) {
	TEST_INT_EQ(-1, os_memory_info(NULL));
	TEST_ASSERT(errno == EINVAL);
}

static void osTestMemoryFieldsAreFilled(void) {
	struct OsMemoryInfo first;
	struct OsMemoryInfo second;

	memset(&first, 0, sizeof first);
	memset(&second, 0, sizeof second);
	TEST_INT_EQ(0, os_memory_info(&first));
	TEST_INT_EQ(0, os_memory_info(&second));
	TEST_ASSERT(first.totalPhysicalBytes == second.totalPhysicalBytes);
	TEST_ASSERT(first.availablePhysicalBytes > 0);
}

int main(void) {
	osTestMemoryInfo();
	osTestMemoryRejectsNull();
	osTestMemoryFieldsAreFilled();
	return os_test_summary("memory");
}
