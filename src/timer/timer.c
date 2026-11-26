#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <oscompat/common.h>
#include <oscompat/timer.h>

#if OSCOMPAT_WINDOWS

#include <windows.h>

struct OsTimer {
	HANDLE handle;
};

struct OsTimer* os_timer_create(uint64_t intervalMs) {
	struct OsTimer* timer;
	LARGE_INTEGER due;

	if (intervalMs == 0) {
		errno = EINVAL;
		return NULL;
	}
	timer = calloc(1, sizeof *timer);
	if (timer == NULL) {
		errno = ENOMEM;
		return NULL;
	}
	timer->handle = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
	if (timer->handle == NULL) {
		free(timer);
		os_set_system_error();
		return NULL;
	}
	due.QuadPart = 0;
	if (SetWaitableTimer(timer->handle, &due, (LONG)intervalMs, NULL, NULL, FALSE) == 0) {
		CloseHandle(timer->handle);
		free(timer);
		os_set_system_error();
		return NULL;
	}
	return timer;
}

int os_timer_wait(struct OsTimer* timer, int timeoutMs) {
	DWORD waitResult;
	DWORD waitMs;

	if (timer == NULL) {
		errno = EINVAL;
		return -1;
	}
	waitMs = timeoutMs < 0 ? INFINITE : (DWORD)timeoutMs;
	waitResult = WaitForSingleObject(timer->handle, waitMs);
	if (waitResult == WAIT_OBJECT_0) {
		return 1;
	}
	if (waitResult == WAIT_TIMEOUT) {
		return 0;
	}
	os_set_system_error();
	return -1;
}

void os_timer_destroy(struct OsTimer* timer) {
	if (timer == NULL) {
		return;
	}
	if (timer->handle != NULL) {
		CancelWaitableTimer(timer->handle);
		CloseHandle(timer->handle);
	}
	free(timer);
}

#else

#include <poll.h>
#include <sys/timerfd.h>
#include <unistd.h>

struct OsTimer {
	int fd;
};

struct OsTimer* os_timer_create(uint64_t intervalMs) {
	struct OsTimer* timer;
	struct itimerspec spec;

	if (intervalMs == 0) {
		errno = EINVAL;
		return NULL;
	}
	timer = calloc(1, sizeof *timer);
	if (timer == NULL) {
		errno = ENOMEM;
		return NULL;
	}
	timer->fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
	if (timer->fd < 0) {
		free(timer);
		return NULL;
	}
	memset(&spec, 0, sizeof spec);
	spec.it_interval.tv_sec = (time_t)(intervalMs / 1000u);
	spec.it_interval.tv_nsec = (long)((intervalMs % 1000u) * 1000000u);
	spec.it_value = spec.it_interval;
	if (timerfd_settime(timer->fd, 0, &spec, NULL) != 0) {
		close(timer->fd);
		free(timer);
		return NULL;
	}
	return timer;
}

int os_timer_wait(struct OsTimer* timer, int timeoutMs) {
	struct pollfd watch;

	if (timer == NULL) {
		errno = EINVAL;
		return -1;
	}
	watch.fd = timer->fd;
	watch.events = POLLIN;
	watch.revents = 0;
	if (poll(&watch, 1, timeoutMs) < 0) {
		return errno == EINTR ? 0 : -1;
	}
	if ((watch.revents & POLLIN) == 0) {
		return 0;
	}
	{
		uint64_t expirations = 0;

		if (read(timer->fd, &expirations, sizeof expirations) < 0 && errno != EAGAIN) {
			return -1;
		}
	}
	return 1;
}

void os_timer_destroy(struct OsTimer* timer) {
	if (timer == NULL) {
		return;
	}
	if (timer->fd >= 0) {
		close(timer->fd);
	}
	free(timer);
}

#endif
