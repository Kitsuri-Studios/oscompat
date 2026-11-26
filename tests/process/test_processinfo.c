#include "test_util.h"

#include <stdint.h>
#include <unistd.h>

#include <oscompat/process.h>
#include <oscompat/time.h>

static int osFindSelf(struct OsProcessInfo* buf, size_t count, struct OsProcessInfo* out) {
	size_t index;
	int self = os_process_id();

	for (index = 0; index < count; index++) {
		if (buf[index].pid == self) {
			*out = buf[index];
			return 1;
		}
	}
	return 0;
}

static void osTestList(void) {
	struct OsProcessInfo buf[512];
	struct OsProcessInfo self;
	size_t count = 0;
	size_t index;

	TEST_INT_EQ(0, os_process_list(buf, 512, &count));
	TEST_ASSERT(count > 0);
	TEST_ASSERT(count <= 512);
	for (index = 0; index < count; index++) {
		TEST_ASSERT(buf[index].pid > 0);
		TEST_ASSERT(buf[index].name[0] != '\0');
	}
	TEST_ASSERT(osFindSelf(buf, count, &self) == 1);
	TEST_ASSERT(self.startTimeMs > 0);
	TEST_ASSERT(self.workSetBytes > 0);
	TEST_ASSERT(self.exe[0] != '\0');
}

static void osTestListRespectsCap(void) {
	struct OsProcessInfo buf[3];
	size_t count = 0;

	TEST_INT_EQ(0, os_process_list(buf, 3, &count));
	TEST_ASSERT(count <= 3);
}

static void osTestListRejectsBadArguments(void) {
	size_t count = 0;

	TEST_INT_EQ(-1, os_process_list(NULL, 1, &count));
	TEST_ASSERT(os_process_list(NULL, 0, NULL) == -1);
	TEST_INT_EQ(0, os_process_list(NULL, 0, &count));
	TEST_INT_EQ(0, (int)count);
}

static void osTestAlive(void) {
	int self = os_process_id();

	TEST_INT_EQ(1, os_process_alive(self, 0));
	TEST_INT_EQ(0, os_process_alive(0, 0));
	TEST_INT_EQ(0, os_process_alive(-1, 0));
}

static void osTestAliveStartTime(void) {
	struct OsProcessInfo buf[512];
	struct OsProcessInfo self;
	size_t count = 0;

	TEST_INT_EQ(0, os_process_list(buf, 512, &count));
	TEST_ASSERT(osFindSelf(buf, count, &self) == 1);
	TEST_INT_EQ(1, os_process_alive(self.pid, self.startTimeMs));
	TEST_INT_EQ(0, os_process_alive(self.pid, self.startTimeMs + 1));
}

static void osTestTerminateChild(void) {
	int fds[2];
	pid_t child;

	TEST_INT_EQ(0, pipe(fds));
	child = fork();
	if (child == 0) {
		char byte;

		close(fds[1]);
		while (read(fds[0], &byte, 1) > 0) {
		}
		_exit(0);
	}
	TEST_ASSERT(child > 0);
	os_sleep_ms(100);
	TEST_INT_EQ(1, os_process_alive((int)child, 0));
	TEST_INT_EQ(0, os_process_terminate((int)child, 1));
	TEST_INT_EQ(0, os_process_alive((int)child, 0));
	TEST_INT_EQ(0, os_process_terminate((int)child, 0));
	close(fds[0]);
	close(fds[1]);
}

static void osTestTerminateRejectsBadPid(void) {
	TEST_INT_EQ(-1, os_process_terminate(0, 1));
	TEST_INT_EQ(-1, os_process_terminate(-5, 0));
}

static void osTestCritical(void) {
	TEST_INT_EQ(0, os_process_is_critical(os_process_id()));
}

int main(void) {
	osTestList();
	osTestListRespectsCap();
	osTestListRejectsBadArguments();
	osTestAlive();
	osTestAliveStartTime();
	osTestTerminateChild();
	osTestTerminateRejectsBadPid();
	osTestCritical();
	return os_test_summary("process");
}
