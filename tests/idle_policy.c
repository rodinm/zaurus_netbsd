#include <assert.h>
#include "../apps/pda_idle/policy.h"

static int count, ac, critical = 1;
static int
read_power(int *empty)
{
	count++;
	*empty = critical;
	return ac;
}

int
main(void)
{
	struct battery_poll poll = { 0 };
	assert(poll_battery(&poll, 0, read_power));
	assert(!poll_battery(&poll, 59, read_power) && count == 1);
	ac = 1;
	assert(!poll_battery(&poll, 60, read_power) && !poll.on_battery);
	ac = -1;
	assert(!poll_battery(&poll, 120, read_power) && !poll.on_battery);
	ac = critical = 0;
	assert(!poll_battery(&poll, 181, read_power) && poll.on_battery);
	assert(eco_limit(0, 15, 1) == 0);
	assert(eco_limit(30, 15, 0) == 30);
	assert(eco_limit(30, 15, 1) == 15);
	assert(eco_limit(10, 15, 1) == 10);
	assert(screen_timeout(30, 0, 0) == 30);
	assert(screen_timeout(120, 1, 1) == 60);
	assert(screen_timeout(30, 2, 0) == 10);
	assert(screen_timeout(120, 2, 1) == 30);
	assert(screen_timeout(5, 2, 0) == 5);
	assert(screen_timeout(0, 2, 1) == 0);
	assert(screen_timeout(120, 3, 1) == 120);
	assert(next_check(0, 0, 0, -30, 60) == 60);
	assert(next_check(0, 300, 120, 270, 15) == 15);
	assert(next_check(55, 300, 60, 270, 30) == 5);
	assert(next_check(0, 0, 0, 10, 30) == 10);
	return 0;
}
