#ifndef PDA_SLEEP_POLICY_H
#define PDA_SLEEP_POLICY_H
#include <time.h>

enum sleep_reason { NO_SLEEP, POWER_KEY, LID, INACTIVE };
struct sleep_policy {
    time_t retry;
    int lid_done;
};

static inline enum sleep_reason
sleep_due(struct sleep_policy *p, time_t now, int key, int closed,
    long closed_for, long idle, long lid_delay, long idle_delay)
{
    if (!closed) p->lid_done = 0;
    if (key) return POWER_KEY;
    if (now < p->retry) return NO_SLEEP;
    if (closed)
        return !p->lid_done && lid_delay >= 3 && closed_for >= lid_delay ?
            LID : NO_SLEEP;
    return idle_delay >= 60 && idle >= idle_delay ? INACTIVE : NO_SLEEP;
}

/* Only the RTC alone qualifies. Never eat a simultaneous user wake. */
static inline int
maintenance_wake(unsigned wake, int elapsed, int seconds, int verified)
{
    return wake == 0x80000000U && elapsed >= seconds && verified == 1;
}
#endif
