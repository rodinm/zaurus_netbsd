#include <assert.h>
#include "../experimental/w100/daily.h"
#include "../apps/pda_idle/sleep_policy.h"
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
    assert(timed_shutdown(33) && !combined_lid(LID,33,2,1,0));
    assert(daily_deep(3,2,1,0,0,0));
    assert(!daily_deep(1,2,1,0,0,0) && !daily_deep(4,2,1,0,0,0));
    assert(!daily_deep(3,0,1,0,0,0) && !daily_deep(3,2,2,0,0,0));
    assert(!daily_deep(3,2,1,1,0,0) && !daily_deep(3,2,1,0,1,0));
    assert(!daily_deep(3,2,1,0,0,1));
    assert(daily_interval(3600,0)==10 && daily_interval(900,1)==600);
    assert(daily_interval(60,1)==60 && sleep_step(600,0,0,28800)==600);
    assert(sleep_step(600,0,1800,1210)==590 && sleep_step(600,0,1800,1800)==0);
    assert(combined_lid(LID,20,2,1,0));
    assert(combined_lid(LID,21,2,1,0));
    assert(combined_lid(LID,22,2,1,0));
    assert(combined_lid(LID,23,2,1,0));
    assert(!combined_lid(LID,22,2,1,1));
    assert(!timed_shutdown(20) && timed_shutdown(21) && timed_shutdown(22));
    assert(sleep_step(3600,1,0,0)==3600);
    assert(sleep_step(3600,1,1800,10)==900);
    assert(sleep_step(3600,0,1800,10)==1790);
    assert(sleep_step(900,1,1800,910)==890);
    assert(sleep_step(900,1,1800,1799)==10);
    assert(sleep_step(900,1,1800,1800)==0);
    for (unsigned limit=900; limit<=7200; limit*=2) {
        unsigned total=0;
        while (total<limit) {
            int step=sleep_step(total?3600:10,1,limit,total);
            assert(step>=10 && step<=3600 && (step<=900 || step%900==0));
            total+=step;
        }
        assert(total==limit);
    }
    assert(!combined_lid(LID,19,2,1,0));
    assert(!combined_lid(LID,20,2,1,1));
    assert(!combined_lid(LID,20,1,1,0));
    assert(!combined_lid(LID,20,2,2,0));
    assert(!combined_lid(INACTIVE,20,2,1,0));
    assert(!combined_lid(POWER_KEY,20,2,1,0));
    struct battery_poll poll = { 0 };
	assert(poll_battery(&poll, 0, read_power));
	assert(!poll_battery(&poll, 59, read_power) && count == 1);
	ac = 1;
	assert(!poll_battery(&poll, 60, read_power) && !poll.on_battery);
	ac = -1;
	assert(!poll_battery(&poll, 120, read_power) && !poll.on_battery);
	ac = critical = 0;
	assert(!poll_battery(&poll, 181, read_power) && poll.on_battery);
	watch_unplug(&poll, 181, 0, 2, 1);
	watch_unplug(&poll, 181, 1, 2, 0);
	watch_unplug(&poll, 181, 1, 0, 1);
	assert(poll.next == 241);
	ac = 1;
	assert(!poll_battery(&poll, 241, read_power));
	watch_unplug(&poll, 241, ac, 2, 1);
	watch_unplug(&poll, 243, ac, 2, 1);
	assert(poll.next == 246);
	ac = 0;
	assert(!poll_battery(&poll, 246, read_power) && poll.on_battery);
	assert(poll.next == 306);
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
	assert(sleep_interval(0, 215) == 10);
	assert(sleep_interval(1, -999) == 900);
	assert(sleep_interval(1, 198) == 900);
	assert(sleep_interval(1, 199) == 1800);
	assert(sleep_interval(1, 204) == 1800);
	assert(sleep_interval(1, 205) == 3600);
	assert(sleep_interval(1, 255) == 900);
	struct sleep_policy sleep = {0};
	assert(!cf_sleep_hold(-1,-1,-1));
	assert(!cf_sleep_hold(1,1,1));
	assert(cf_sleep_hold(2,0,0));
	assert(cf_sleep_hold(0,2,0));
	assert(cf_sleep_hold(0,0,2));
	assert(sleep_due(&sleep, 1, 0, 1, 2, 400, 3, 300) == NO_SLEEP);
	assert(sleep_due(&sleep, 2, 0, 1, 3, 400, 3, 300) == LID);
	sleep.lid_done = 1;
	assert(sleep_due(&sleep, 4, 0, 1, 5, 400, 3, 300) == NO_SLEEP);
	assert(sleep_due(&sleep, 5, 0, 0, 0, 299, 3, 300) == NO_SLEEP);
	assert(sleep_due(&sleep, 6, 0, 0, 0, 300, 3, 300) == INACTIVE);
	assert(sleep_due(&sleep, 7, 0, 1, 12, 400, 0, 300) == NO_SLEEP);
	assert(sleep_due(&sleep, 8, 0, 0, 12, 400, 3, 0) == NO_SLEEP);
	sleep.retry = 100;
	assert(sleep_due(&sleep, 9, 0, 0, 0, 400, 3, 300) == NO_SLEEP);
	assert(sleep_due(&sleep, 9, 1, 0, 0, 0, 0, 0) == POWER_KEY);
	assert(maintenance_wake(0x80000000U, 900, 900, 1));
	assert(!maintenance_wake(0x80000001U, 900, 900, 1));
	assert(!maintenance_wake(0x80000000U, 9, 10, 1));
	assert(!maintenance_wake(0x80000000U, 10, 10, 0));
	assert(!maintenance_wake(1, 12, 60, 1));
	return 0;
}
