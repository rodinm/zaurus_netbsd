/* Time is in monotonic seconds. The RTC can be changed by Settings. */
#ifndef PDA_IDLE_POLICY_H
#define PDA_IDLE_POLICY_H
#include <time.h>

struct battery_poll {
	time_t next;
	int on_battery;
};

static inline int
poll_battery(struct battery_poll *p, time_t now, int (*read_power)(int *))
{
	int empty = 0;

	if (now < p->next)
		return 0;
	p->next = now + 60;
	p->on_battery = read_power(&empty) == 0;
	return p->on_battery && empty;
}

/* On external power detect unplug before the shortest Eco dim timer.
 * Keep the normal sampling rate on battery and with the screen off. */
static inline void
watch_unplug(struct battery_poll *p, time_t now, int ac, int eco, int lit)
{
	if (ac == 1 && (eco == 1 || eco == 2) && lit && p->next > now + 5)
		p->next = now + 5;
}

/* Keep "never" and any shorter user timeout. */
static inline long
eco_limit(long seconds, long limit, int eco)
{
	return eco && seconds > limit ? limit : seconds;
}

static inline long
screen_timeout(long seconds, int eco, int backlight)
{
    long limit = eco == 2 ? (backlight ? 30 : 10) : (backlight ? 60 : 15);
    return eco_limit(seconds, limit, eco == 1 || eco == 2);
}

static inline long
next_check(long idle, long dim, long dark, long warning, long battery)
{
	long wait = battery;
	if (dim > 0 && dim - idle < wait)
		wait = dim - idle;
	if (dark > 0 && dark - idle < wait)
		wait = dark - idle;
	if (warning > 0 && warning - idle < wait)
		wait = warning - idle;
	return wait > 0 ? wait : 1;
}
#endif
