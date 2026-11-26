#include "test_util.h"

#include <oscompat/time.h>
#include <oscompat/timer.h>

static void osTestTimerFires(void) {
	struct OsTimer* timer = os_timer_create(20);
	int status;

	TEST_ASSERT(timer != NULL);
	status = os_timer_wait(timer, 2000);
	TEST_INT_EQ(1, status);
	os_timer_destroy(timer);
}

static void osTestTimerRepeats(void) {
	struct OsTimer* timer = os_timer_create(10);
	int index;

	TEST_ASSERT(timer != NULL);
	for (index = 0; index < 3; index++) {
		TEST_INT_EQ(1, os_timer_wait(timer, 2000));
	}
	os_timer_destroy(timer);
}

static void osTestTimerHonoursTimeout(void) {
	struct OsTimer* timer = os_timer_create(500);
	uint64_t start = os_time_monotonic_ms();
	uint64_t elapsed;
	int status;

	TEST_ASSERT(timer != NULL);
	status = os_timer_wait(timer, 10);
	elapsed = os_time_monotonic_ms() - start;
	TEST_INT_EQ(0, status);
	TEST_ASSERT(elapsed < 400);
	os_timer_destroy(timer);
}

static void osTestTimerRejectsBadArguments(void) {
	TEST_ASSERT(os_timer_create(0) == NULL);
	TEST_INT_EQ(-1, os_timer_wait(NULL, 0));
	os_timer_destroy(NULL);
}

int main(void) {
	osTestTimerFires();
	osTestTimerRepeats();
	osTestTimerHonoursTimeout();
	osTestTimerRejectsBadArguments();
	return os_test_summary("timer");
}
