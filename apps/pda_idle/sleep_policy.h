#ifndef PDA_SLEEP_POLICY_H
#define PDA_SLEEP_POLICY_H
#include <time.h>

enum sleep_reason { NO_SLEEP, POWER_KEY, LID, INACTIVE };
/* A retry and a lost interrupt can describe the same operation.
 * Never add the counters together. Missing legacy counters read as -1. */
static inline int
cf_sleep_hold(int failures, int retries, int lost)
{
    return failures >= 2 || retries >= 2 || lost >= 2;
}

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

/* Require a recent discharge sample from this session. Older kernels
 * have no resume ADC and retain the 15 minute watchdog. */
static inline int
sleep_interval(int verified, int adc)
{
    if (!verified) return 10;
    if (adc < 199 || adc > 223) return 900;
    return adc >= 205 ? 3600 : 1800;
}

#define STANDARD_LID "/var/run/w20-standard-lid"
static inline int timed_shutdown(int version) { return version == 21 || version == 22 || version == 23 || version == 33; }
static inline int
combined_lid(enum sleep_reason why, int version, int profile, int cf, int standard)
{
    return version != 33 && why == LID && (version == 20 || timed_shutdown(version)) && profile == 2 && cf == 1 && !standard;
}

/* W21. The PXA + VRAM trial accepts multiples of 900 above 900 s.
 * Count actual RTC sleep, including the first qualification cycle. */
static inline int sleep_step(int normal, int combined, unsigned limit, unsigned total)
{
    if (!limit) return normal;
    if (total>=limit) return 0;
    unsigned rest=limit-total;
    if (rest<10) return 10;
    int next=rest<(unsigned)normal ? (int)rest : normal;
    return combined && next>900 ? next/900*900 : next;
}

/* Only the RTC alone qualifies. Never eat a simultaneous user wake. */
static inline int
maintenance_wake(unsigned wake, int elapsed, int seconds, int verified)
{
    return wake == 0x80000000U && elapsed >= seconds && verified == 1;
}
#endif
