#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif

#include <oscompat/common.h>

#if OSCOMPAT_WINDOWS

#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <errno.h>

#include <oscompat/process.h>
#include <oscompat/string.h>

#define OS_PROCESS_NAME_MAX 64
#define OS_TERMINATE_WAIT_MS 2000u

static uint64_t osWinFileTime(HANDLE process) {
	FILETIME creation;
	FILETIME exit;
	FILETIME kernel;
	FILETIME user;
	ULARGE_INTEGER value;

	if (GetProcessTimes(process, &creation, &exit, &kernel, &user) == 0) {
		return 0;
	}
	value.LowPart = creation.dwLowDateTime;
	value.HighPart = creation.dwHighDateTime;
	return value.QuadPart / 10000u;
}

static int osWinReadMemory(HANDLE process, uint64_t* workSet, uint64_t* privateBytes) {
	PROCESS_MEMORY_COUNTERS_EX counters;

	memset(&counters, 0, sizeof counters);
	if (GetProcessMemoryInfo(process, (PROCESS_MEMORY_COUNTERS*)&counters, sizeof counters) == 0) {
		return -1;
	}
	*workSet = (uint64_t)counters.WorkingSetSize;
	*privateBytes = (uint64_t)counters.PrivateUsage;
	return 0;
}

static void osWinFillEntry(struct OsProcessInfo* entry, const PROCESSENTRY32* raw) {
	HANDLE process;
	DWORD session = 0;
	uint64_t workSet = 0;
	uint64_t privateBytes = 0;

	entry->pid = (int)raw->th32ProcessID;
	entry->ppid = (int)raw->th32ParentProcessID;
	entry->session = 0;
	entry->startTimeMs = 0;
	entry->workSetBytes = 0;
	entry->privateBytes = 0;
	os_strlcpy(entry->name, raw->szExeFile, OS_PROCESS_NAME_MAX);
	entry->exe[0] = '\0';
	process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, raw->th32ProcessID);
	if (process == NULL) {
		return;
	}
	{
		DWORD pathLength = OSCOMPAT_PATH_MAX;

		if (QueryFullProcessImageNameA(process, 0, entry->exe, &pathLength) == 0) {
			entry->exe[0] = '\0';
		}
	}
	ProcessIdToSessionId(raw->th32ProcessID, &session);
	entry->session = (unsigned)session;
	entry->startTimeMs = osWinFileTime(process);
	osWinReadMemory(process, &workSet, &privateBytes);
	entry->workSetBytes = workSet;
	entry->privateBytes = privateBytes;
	CloseHandle(process);
}

int os_process_list(struct OsProcessInfo* buf, size_t cap, size_t* count) {
	HANDLE snapshot;
	PROCESSENTRY32 raw;
	size_t stored = 0;

	if (count == NULL || (buf == NULL && cap > 0)) {
		errno = EINVAL;
		return -1;
	}
	*count = 0;
	snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) {
		os_set_system_error();
		return -1;
	}
	memset(&raw, 0, sizeof raw);
	raw.dwSize = sizeof raw;
	if (Process32First(snapshot, &raw) == 0) {
		CloseHandle(snapshot);
		os_set_system_error();
		return -1;
	}
	do {
		if (stored >= cap) {
			break;
		}
		osWinFillEntry(&buf[stored], &raw);
		stored++;
	} while (Process32Next(snapshot, &raw) != 0);
	CloseHandle(snapshot);
	*count = stored;
	return 0;
}

static HANDLE osWinOpenForKill(int pid) {
	return OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, (DWORD)pid);
}

static int osWinSendClose(int pid) {
	HWND window;

	window = GetConsoleWindow();
	(void)window;
	if (pid == (int)GetCurrentProcessId()) {
		return 0;
	}
	return GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, (DWORD)pid);
}

int os_process_terminate(int pid, int graceful) {
	HANDLE process;
	DWORD waitResult;

	if (pid <= 0) {
		errno = EINVAL;
		return -1;
	}
	process = osWinOpenForKill(pid);
	if (process == NULL) {
		if (GetLastError() == ERROR_INVALID_PARAMETER) {
			return 0;
		}
		os_set_system_error();
		return -1;
	}
	if (graceful) {
		osWinSendClose(pid);
		waitResult = WaitForSingleObject(process, OS_TERMINATE_WAIT_MS);
		if (waitResult == WAIT_OBJECT_0) {
			CloseHandle(process);
			return 0;
		}
	}
	if (TerminateProcess(process, 137) == 0) {
		os_set_system_error();
		CloseHandle(process);
		return -1;
	}
	waitResult = WaitForSingleObject(process, OS_TERMINATE_WAIT_MS);
	CloseHandle(process);
	if (waitResult != WAIT_OBJECT_0) {
		errno = ETIMEDOUT;
		return -1;
	}
	return 0;
}

int os_process_alive(int pid, uint64_t startTimeMs) {
	HANDLE process;
	DWORD code;
	uint64_t created;

	if (pid <= 0) {
		return 0;
	}
	process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
	if (process == NULL) {
		return 0;
	}
	if (GetExitCodeProcess(process, &code) == 0 || code != STILL_ACTIVE) {
		CloseHandle(process);
		return 0;
	}
	created = osWinFileTime(process);
	CloseHandle(process);
	if (startTimeMs != 0 && created != startTimeMs) {
		return 0;
	}
	return 1;
}

int os_process_is_critical(int pid) {
	HANDLE process;
	BOOL critical = FALSE;

	if (pid <= 0) {
		errno = EINVAL;
		return -1;
	}
	process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
	if (process == NULL) {
		os_set_system_error();
		return -1;
	}
	IsProcessCritical(process, &critical);
	CloseHandle(process);
	return critical != FALSE ? 1 : 0;
}

#else

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <oscompat/string.h>
#include <oscompat/time.h>

#include <oscompat/process.h>

#define OS_PROCESS_NAME_MAX 64
#define OS_PROCESS_TICKS 100
#define OS_TERMINATE_WAIT_MS 2000u
#define OS_TERMINATE_STEP_MS 10u

static const char* osToken(const char* cursor, int index) {
	int current = 0;

	while (*cursor == ' ') {
		cursor++;
	}
	while (current < index) {
		while (*cursor != '\0' && *cursor != ' ') {
			cursor++;
		}
		while (*cursor == ' ') {
			cursor++;
		}
		current++;
	}
	return cursor;
}

static int osReadStat(int pid, int* ppid, unsigned* session, uint64_t* startTimeMs, char* name, size_t nameCap, char* state) {
	char path[64];
	char buf[1024];
	char* nameOpen;
	char* nameClose;
	const char* cursor;
	ssize_t length;
	int fd;
	long ticks = sysconf(_SC_CLK_TCK);

	if (ticks <= 0) {
		ticks = 100;
	}
	snprintf(path, sizeof path, "/proc/%d/stat", pid);
	fd = open(path, O_RDONLY);
	if (fd < 0) {
		return -1;
	}
	length = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (length <= 0) {
		errno = EIO;
		return -1;
	}
	buf[length] = '\0';
	nameOpen = strchr(buf, '(');
	nameClose = strrchr(buf, ')');
	if (nameOpen == NULL || nameClose == NULL || nameClose < nameOpen) {
		errno = EIO;
		return -1;
	}
	*nameClose = '\0';
	os_strlcpy(name, nameOpen + 1, nameCap);
	cursor = nameClose + 1;
	*state = *osToken(cursor, 0);
	*ppid = (int)strtol(osToken(cursor, 1), NULL, 10);
	*session = (unsigned)strtol(osToken(cursor, 3), NULL, 10);
	*startTimeMs = (uint64_t)strtoull(osToken(cursor, 19), NULL, 10) * 1000u / (uint64_t)ticks;
	return 0;
}

static void osReadExe(int pid, char* exe) {
	char path[64];
	ssize_t length;

	snprintf(path, sizeof path, "/proc/%d/exe", pid);
	length = readlink(path, exe, OSCOMPAT_PATH_MAX - 1);
	exe[length > 0 ? length : 0] = '\0';
}

static void osReadRss(int pid, uint64_t* workSet, uint64_t* privateBytes) {
	char path[64];
	char buf[4096];
	char* line;
	ssize_t length;
	int fd;

	snprintf(path, sizeof path, "/proc/%d/status", pid);
	fd = open(path, O_RDONLY);
	if (fd < 0) {
		return;
	}
	length = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (length <= 0) {
		return;
	}
	buf[length] = '\0';
	line = strstr(buf, "VmRSS:");
	if (line != NULL) {
		*workSet = strtoull(line + 6, NULL, 10) * 1024u;
	}
	line = strstr(buf, "RssAnon:");
	if (line != NULL) {
		*privateBytes = strtoull(line + 8, NULL, 10) * 1024u;
	}
}

static int osFillEntry(struct OsProcessInfo* entry, int pid) {
	char state = 'R';

	entry->pid = pid;
	entry->ppid = 0;
	entry->session = 0;
	entry->startTimeMs = 0;
	entry->workSetBytes = 0;
	entry->privateBytes = 0;
	entry->exe[0] = '\0';
	if (osReadStat(pid, &entry->ppid, &entry->session, &entry->startTimeMs, entry->name, OS_PROCESS_NAME_MAX, &state) != 0) {
		return -1;
	}
	osReadExe(pid, entry->exe);
	osReadRss(pid, &entry->workSetBytes, &entry->privateBytes);
	return 0;
}

int os_process_list(struct OsProcessInfo* buf, size_t cap, size_t* count) {
	DIR* directory;
	struct dirent* item;
	size_t stored = 0;

	if (count == NULL || (buf == NULL && cap > 0)) {
		errno = EINVAL;
		return -1;
	}
	*count = 0;
	directory = opendir("/proc");
	if (directory == NULL) {
		return -1;
	}
	while ((item = readdir(directory)) != NULL && stored < cap) {
		int pid;

		if (item->d_name[0] < '0' || item->d_name[0] > '9') {
			continue;
		}
		pid = atoi(item->d_name);
		if (pid <= 0) {
			continue;
		}
		if (osFillEntry(&buf[stored], pid) == 0) {
			stored++;
		}
	}
	closedir(directory);
	*count = stored;
	return 0;
}

int os_process_terminate(int pid, int graceful) {
	uint64_t deadline;

	if (pid <= 0 || pid == 1) {
		errno = EINVAL;
		return -1;
	}
	if (graceful) {
		if (kill(pid, SIGTERM) != 0 && errno != ESRCH) {
			return -1;
		}
		deadline = os_time_monotonic_ms() + OS_TERMINATE_WAIT_MS;
		while (os_time_monotonic_ms() < deadline) {
			if (os_process_alive(pid, 0) == 0) {
				return 0;
			}
			os_sleep_ms(OS_TERMINATE_STEP_MS);
		}
	}
	if (kill(pid, SIGKILL) != 0) {
		return errno == ESRCH ? 0 : -1;
	}
	deadline = os_time_monotonic_ms() + OS_TERMINATE_WAIT_MS;
	while (os_time_monotonic_ms() < deadline) {
		if (os_process_alive(pid, 0) == 0) {
			return 0;
		}
		os_sleep_ms(OS_TERMINATE_STEP_MS);
	}
	errno = ETIMEDOUT;
	return -1;
}

int os_process_alive(int pid, uint64_t startTimeMs) {
	struct OsProcessInfo probe;
	char state = 'R';
	uint64_t started = 0;

	if (pid <= 0) {
		return 0;
	}
	if (osReadStat(pid, &probe.ppid, &probe.session, &started, probe.name, OS_PROCESS_NAME_MAX, &state) != 0) {
		return 0;
	}
	if (state == 'Z' || state == 'X') {
		return 0;
	}
	if (startTimeMs != 0 && started != startTimeMs) {
		return 0;
	}
	return 1;
}

int os_process_is_critical(int pid) {
	(void)pid;
	return 0;
}

#endif
