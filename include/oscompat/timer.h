#ifndef OSCOMPAT_TIMER_H
#define OSCOMPAT_TIMER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct OsTimer;

struct OsTimer* os_timer_create(uint64_t intervalMs);
int os_timer_wait(struct OsTimer* timer, int timeoutMs);
void os_timer_destroy(struct OsTimer* timer);

#ifdef __cplusplus
}
#endif

#endif
