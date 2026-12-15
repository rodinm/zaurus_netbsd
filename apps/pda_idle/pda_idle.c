/*
 * pda_idle — power saving for the Zaurus desktop. Automatic sleep requires
 * a Boxer STR kernel with the short power button interface.
 *
 *   after dim_after s without input       backlight brightness -> dim_brightness
 *   after backlight_off_after s            backlight off
 *   after poweroff_after s                 warning window with a countdown of
 *                                          warn_before s, then "shutdown -p now"
 * Any key or touch restores the brightness; during the countdown it cancels the
 * power-off. Power-off is skipped while a "keepalive" program runs (music).
 * An empty battery (zapm: critical, below ~5%) without A/C powers off too, after
 * the same countdown, which connecting the charger cancels (checked every minute).
 *
 * Idle time comes from the X server (XScreenSaver extension). While the user is
 * active the daemon checks the lid at least every two seconds. Poll input
 * twice a second while dimmed or dark and once a second with the lid closed.
 * Settings: /etc/pda_idle.conf (key = value, 0 disables a stage), read again
 * on SIGHUP (pda_settings changes them).
 *
 * The brightness the user chose is kept for the next start (pda_dev.h): it is
 * set again at start, and saved when the screen dims and when X or pda_idle
 * stops (that is how Fn+3/Fn+4, handled by the kernel, are noticed); not the
 * dimmed one.
 */
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <dev/apm/apmbios.h>
#include <dev/apm/apmio.h>
#include <dev/wscons/wsconsio.h>
#include <ctype.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/scrnsaver.h>
#include "../pda/pda_dev.h"	/* the kept brightness */

#include "policy.h"
#include "sleep_policy.h"
#include "../pda/display_power.h"
#include "../pda/position.h"
#include "../pda/session.h"

#define CONF_FILE	"/etc/pda_idle.conf"
#define DISPLAY_DEV	"/dev/ttyE0"

static struct {
	long dim_after, backlight_off_after, poweroff_after, warn_before;
	int dim_brightness, eco;
	long sleep_after, lid_sleep;
	char keepalive[256];
} conf = { 30, 120, 900, 30, 1, 0, 300, 3, "pda_player" };

enum state { ACTIVE, DIMMED, DARK };

static Display *dpy;
static int wsfd = -1;
static int saved_brightness = -1;
static enum state st = ACTIVE;
static int ac_state = -1, percent = -1, lid_closed;

static int
sensor(const char *name)
{
	int value;
	size_t len = sizeof(value);
	return sysctlbyname(name, &value, &len, NULL, 0) == 0 ? value : -999;
}

/* One minute samples plus display transitions. Keep at most two 128 KiB
 * segments on tmpfs. exchange_stop exports them once at clean shutdown. */
static void
record_power(time_t now, int position, int critical)
{
	const char *path = SESSION_DIR "/power.csv";
	struct stat sb;
	FILE *file;

	if (!session_dir()) return;
	if (stat(path, &sb) == 0 && sb.st_size >= 131072 &&
		rename(path, SESSION_DIR "/previous.csv") < 0) return;
	if ((file = fopen(path, "a")) == NULL) return;
	if (fstat(fileno(file), &sb) == 0 && sb.st_size == 0)
		fputs("uptime_s,unix_s,ac,percent,position,screen,adc,temp,acin,charge,critical\n", file);
	fprintf(file, "%lld,%lld,%d,%d,%d,%s,%d,%d,%d,%d,%d\n",
		(long long)now, (long long)time(NULL), ac_state, percent, position,
		st == DARK ? "off" : st == DIMMED ? "dim" : "on",
		sensor("hw.zapm.battery"), sensor("hw.zapm.temperature"),
		sensor("hw.zapm.acin"), sensor("hw.zapm.charge"), critical);
	fclose(file);
}
static volatile sig_atomic_t reload;	/* SIGHUP: read the settings again */
static volatile sig_atomic_t quit;	/* SIGTERM: the system shutting down */

static void
load_conf(void)
{
	FILE *f = fopen(CONF_FILE, "r");
	char line[512], *k, *v, *e;

	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f) != NULL) {
		if ((k = strtok(line, "=")) == NULL || (v = strtok(NULL, "\n")) == NULL)
			continue;
		while (isspace((unsigned char)*k)) k++;
		if (*k == '#')
			continue;
		for (e = k + strlen(k); e > k && isspace((unsigned char)e[-1]); ) *--e = '\0';
		while (isspace((unsigned char)*v)) v++;
		for (e = v + strlen(v); e > v && isspace((unsigned char)e[-1]); ) *--e = '\0';
		if (strcmp(k, "dim_after") == 0)                conf.dim_after = atol(v);
		else if (strcmp(k, "backlight_off_after") == 0) conf.backlight_off_after = atol(v);
		else if (strcmp(k, "poweroff_after") == 0)      conf.poweroff_after = atol(v);
		else if (strcmp(k, "warn_before") == 0)         conf.warn_before = atol(v);
		else if (strcmp(k, "dim_brightness") == 0)      conf.dim_brightness = atoi(v);
		else if (strcmp(k, "sleep_after") == 0)        conf.sleep_after = atol(v);
		else if (strcmp(k, "lid_sleep") == 0)          conf.lid_sleep = atol(v);
		else if (strcmp(k, "battery_eco") == 0)         conf.eco = atoi(v);
		else if (strcmp(k, "keepalive") == 0)
			strlcpy(conf.keepalive, v, sizeof(conf.keepalive));
	}
	fclose(f);
}

/* wsdisplay parameter (WSDISPLAYIO_PARAM_BACKLIGHT / _BRIGHTNESS); -1 if unsupported */
static int
get_param(int param)
{
	struct wsdisplay_param p = { .param = param };

	if (wsfd < 0 || ioctl(wsfd, WSDISPLAYIO_GETPARAM, &p) == -1)
		return -1;
	return p.curval;
}

static void
set_param(int param, int val)
{
	struct wsdisplay_param p = { .param = param, .curval = val };

	if (wsfd >= 0 && ioctl(wsfd, WSDISPLAYIO_SETPARAM, &p) == -1)
		perror("pda_idle: WSDISPLAYIO_SETPARAM");
}

static long
idle_seconds(XScreenSaverInfo *info)
{
	XScreenSaverQueryInfo(dpy, DefaultRootWindow(dpy), info);
	return (long)(info->idle / 1000);
}

/* Sleep up to `sec` seconds, waking early if the X connection has data. */
static void
nap(double sec)
{
	struct timeval tv = { (time_t)sec, (suseconds_t)((sec - (long)sec) * 1e6) };
	fd_set fds;
	int xfd = ConnectionNumber(dpy);

	XFlush(dpy);
	FD_ZERO(&fds);
	FD_SET(xfd, &fds);
	if (select(xfd + 1, &fds, NULL, NULL, &tv) > 0)
		while (XPending(dpy)) {
			XEvent ev;
			XNextEvent(dpy, &ev);
		}
}

static int
keepalive_running(void)
{
	char cmd[300];

	if (conf.keepalive[0] == '\0')
		return 0;
	/* NetBSD's pgrep matches argv[0], a path when started by one */
	snprintf(cmd, sizeof(cmd), "pgrep -x '(.*/)?%s' >/dev/null 2>&1", conf.keepalive);
	return system(cmd) == 0;
}

/* Keep the brightness the user chose (not the dimmed one) for the next start */
static void
remember_brightness(void)
{

	pda_light_save(st == ACTIVE ? get_param(WSDISPLAYIO_PARAM_BRIGHTNESS) :
	    saved_brightness);
}

static void
restore_backlight(enum state *st, const char *why)
{
	if (*st == ACTIVE)
		return;
	set_param(WSDISPLAYIO_PARAM_BACKLIGHT, 1);
	if (saved_brightness >= 0)
		set_param(WSDISPLAYIO_PARAM_BRIGHTNESS, saved_brightness);
	*st = ACTIVE;
	publish_dark(dpy, 0);
	fprintf(stderr, "pda_idle: %s, backlight restored\n", why);
}

/* A/C state from /dev/apm: 1 on, 0 off, -1 unknown; *empty: battery critical */
static int
power_state(int *empty)
{
	struct apm_power_info pi;
	int fd, ac = -1;

	*empty = 0;
	percent = ac_state = -1;
	if ((fd = open("/dev/apm", O_RDONLY)) == -1)
		return -1;
	memset(&pi, 0, sizeof(pi));
	if (ioctl(fd, APM_IOC_GETPOWER, &pi) == 0) {
		if (pi.battery_life <= 100)
			percent = pi.battery_life;
		ac_state = ac = pi.ac_state == APM_AC_ON ? 1 : pi.ac_state == APM_AC_OFF ? 0 : -1;
		*empty = (pi.battery_flags & APM_BATT_FLAG_CRITICAL) != 0;
	}
	close(fd);
	return ac;
}

static time_t
monotonic_seconds(void)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) {
		perror("pda_idle: CLOCK_MONOTONIC");
		exit(1);
	}
	return ts.tv_sec;
}

static int
cancel_by_input(XScreenSaverInfo *info)
{
	return (lid_closed && read_position() != POS_CLOSED) || idle_seconds(info) < 2;
}

static int
cancel_by_charger(XScreenSaverInfo *info)
{
	int empty;

	(void)info;
	return power_state(&empty) == 1;
}

/* Countdown window before power-off; returns 1 to power off, 0 if cancelled. */
static int
warn_and_wait(XScreenSaverInfo *info, enum state *st, const char *why,
	const char *how, int (*cancelled)(XScreenSaverInfo *))
{
	int scr = DefaultScreen(dpy), w = 440, h = 90, left;
	XSetWindowAttributes a = { .override_redirect = True,
	    .background_pixel = BlackPixel(dpy, scr), .border_pixel = WhitePixel(dpy, scr) };
	Window win;
	GC gc;
	char line[64];

	fprintf(stderr, "pda_idle: %s, power-off warning (%lds)\n", why, conf.warn_before);
	if (!lid_closed)
		restore_backlight(st, "power-off warning");	/* the warning must be readable */
	win = XCreateWindow(dpy, RootWindow(dpy, scr),
	    (DisplayWidth(dpy, scr) - w) / 2, (DisplayHeight(dpy, scr) - h) / 2, w, h, 2,
	    CopyFromParent, InputOutput, CopyFromParent,
	    CWOverrideRedirect | CWBackPixel | CWBorderPixel, &a);
	gc = XCreateGC(dpy, win, 0, NULL);
	XSetForeground(dpy, gc, WhitePixel(dpy, scr));
	XMapRaised(dpy, win);
	for (left = (int)conf.warn_before; left > 0; left--) {
		XClearWindow(dpy, win);
		snprintf(line, sizeof(line), "%s: powering off in %d s", why, left);
		XDrawString(dpy, win, gc, 20, 35, line, (int)strlen(line));
		XDrawString(dpy, win, gc, 20, 60, how, (int)strlen(how));
		nap(1.0);
		if (quit || reload || cancelled(info)) {
			XDestroyWindow(dpy, win);
			XFreeGC(dpy, gc);
			fprintf(stderr, "pda_idle: power-off cancelled\n");
			return 0;
		}
	}
	XDestroyWindow(dpy, win);
	XFreeGC(dpy, gc);
	XFlush(dpy);
	return !quit && !reload && !cancelled(info);
}

static void
poweroff(const char *why)
{
	char msg[64];

	fprintf(stderr, "pda_idle: %s, powering off\n", why);
	remember_brightness();		/* the warning restored it */
	/*
	 * The backlight off first: the shutdown takes a few seconds,
	 * and a Zaurus that only halts (QEMU) stays dark.
	 */
	set_param(WSDISPLAYIO_PARAM_BACKLIGHT, 0);
	snprintf(msg, sizeof(msg), "pda_idle: %s", why);
	execl("/sbin/shutdown", "shutdown", "-p", "now", msg, (char *)NULL);
	perror("pda_idle: shutdown");
	exit(1);
}

/* Only Boxer STR has the short-button lease. A plain read is side-effect
 * free, so sysctl hw.str and the ordinary kernels retain their behavior. */
static int
button_count(void)
{
    int count, listen = 1;
    size_t n = sizeof(count);
    if (sysctlbyname("hw.str.button", &count, &n, &listen, sizeof(listen)))
        return -1;
    return count;
}

static int
str_write(const char *name, int value)
{
    return sysctlbyname(name, NULL, NULL, &value, sizeof(value));
}

static int
can_sleep(void)
{
    char buf[96] = {0};
    size_t n = sizeof(buf);
    if (quit || reload || sysctlbyname("hw.str.power", buf, &n, NULL, 0) ||
        !strstr(buf, " gate=0")) return 0;
    if (strcmp(conf.keepalive,"pda_player") && keepalive_running()) return 0;
    /* Fail closed on a pgrep error, even with an empty keepalive setting. */
    return system("/usr/bin/pgrep -x '(.*/)?(pda_player|pda-unpack|tar|pax|dd|cp|mv|fsck|shutdown)' >/dev/null; test $? -eq 1") == 0;
}

static int
quiet_input(void)
{
    Window root = DefaultRootWindow(dpy), child;
    int x, y, u, v;
    unsigned mask;
    char keys[32], clear[32] = {0};
    XQueryKeymap(dpy, keys);
    return !memcmp(keys, clear, sizeof(keys)) &&
        XQueryPointer(dpy, root, &root, &child, &x, &y, &u, &v, &mask) &&
        !(mask & (Button1Mask | Button2Mask | Button3Mask));
}

/* The desktop has its own one-shot alarm. Restore it after the automatic
 * session. Each RTC maintenance pass returns all devices to the kernel and
 * rechecks power and input before another bounded sleep. */
static int
sleep_session(enum sleep_reason why, int closed, int button, XScreenSaverInfo *info)
{
    int saved = sensor("hw.str.interval"), slept = 0, expected = saved;
    if (saved < 10 || !can_sleep() || !quiet_input()) return 0;
    if (st == ACTIVE) {
        saved_brightness = get_param(WSDISPLAYIO_PARAM_BRIGHTNESS);
        pda_light_save(saved_brightness);
    }
    set_param(WSDISPLAYIO_PARAM_BACKLIGHT, 0);
    st = DARK;
    publish_dark(dpy, 1);
    XSync(dpy, False);
    for (;;) {
        int seconds = sensor("hw.str.verified") == 1 ? 900 : 10;
        int before = sensor("hw.str.cycles");
        if (before < 0 || quit || reload || !quiet_input() ||
            (read_position() == POS_CLOSED) != closed ||
            button_count() != button || (!closed && why == INACTIVE &&
            idle_seconds(info) < conf.sleep_after) ||
            sensor("hw.str.interval") != expected) break;
        if (seconds != expected && str_write("hw.str.interval", seconds)) break;
        expected = seconds;
        if (quit || reload || str_write("hw.str.request", 3)) {
            fprintf(stderr, "pda_idle: suspend refused, blocker %d\n", sensor("hw.str.blocked"));
            break;
        }
        slept = 1;
        unsigned wake = (unsigned)sensor("hw.str.wake");
        int elapsed = sensor("hw.str.elapsed");
        fprintf(stderr, "pda_idle: STR trigger=%d elapsed=%d wake=0x%08x cycles=%d\n",
            why, elapsed, wake, sensor("hw.str.cycles"));
        if (sensor("hw.str.cycles") != before + 1 ||
            sensor("hw.str.resumed") != 1 || sensor("hw.str.frozen") != 0 ||
            !maintenance_wake(wake, elapsed, seconds, sensor("hw.str.verified"))) break;
        /* Allow both hinge samples and any pending key events to arrive. */
        usleep(600000);
        usleep(600000);
        if (!can_sleep() || (!closed && idle_seconds(info) < 1)) break;
    }
    if (!slept && !closed) restore_backlight(&st, "sleep cancelled");
    if (expected != saved && sensor("hw.str.interval") == expected)
        (void)str_write("hw.str.interval", saved);
    return slept;
}

static void
on_hup(int sig)
{

	(void)sig;
	reload = 1;
}

static void
on_term(int sig)
{

	(void)sig;
	quit = 1;
}

/* The X server has gone: stopped, or killed with everything at shutdown */
static int
x_gone(Display *d)
{

	(void)d;
	remember_brightness();
	fprintf(stderr, "pda_idle: X server gone\n");
	exit(1);
}

int
main(void)
{
	struct sigaction sa;
	XScreenSaverInfo *info;
	int ev_base, err_base, light, kept, lmin, lmax;
	long idle, dim, dark, wait;
	struct battery_poll battery = { 0 };
	struct sleep_policy policy = { 0 };
	int button = sensor("hw.str.button");
	int critical, eco, last_position = -1;
	time_t next_log = 0, opened = -1, music_until = 0, closed_at = 0;
	long closed_idle = 0;
	enum state previous = ACTIVE;

	load_conf();
	signal(SIGCHLD, SIG_DFL);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_hup;		/* no SA_RESTART: it ends a nap */
	sigaction(SIGHUP, &sa, NULL);
	sa.sa_handler = on_term;
	sigaction(SIGTERM, &sa, NULL);
	if ((dpy = XOpenDisplay(NULL)) == NULL) {
		fprintf(stderr, "pda_idle: cannot open display\n");
		return 1;
	}
	XSetIOErrorHandler(x_gone);
	if (!XScreenSaverQueryExtension(dpy, &ev_base, &err_base)) {
		fprintf(stderr, "pda_idle: X server has no MIT-SCREEN-SAVER extension\n");
		return 1;
	}
	if ((wsfd = open(DISPLAY_DEV, O_RDWR)) == -1)
		perror("pda_idle: " DISPLAY_DEV " (backlight control disabled)");
	info = XScreenSaverAllocInfo();
	publish_dark(dpy, 0);
	fprintf(stderr, "pda_idle: dim %lds, backlight off %lds, power off %lds\n",
	    conf.dim_after, conf.backlight_off_after, conf.poweroff_after);
	if ((kept = pda_light_saved()) >= 0 &&
	    (light = pda_light(0, &lmin, &lmax)) >= 0 && kept != light) {
		pda_light(kept - light, &lmin, &lmax);
		fprintf(stderr, "pda_idle: brightness %d restored\n", kept);
	}

	for (;;) {
		if (quit) {
			remember_brightness();
			fprintf(stderr, "pda_idle: stopped\n");
			return 0;
		}
		if (reload) {
			reload = 0;
			load_conf();
			battery.next = 0;
			fprintf(stderr, "pda_idle: settings read again: dim %lds, "
			    "backlight off %lds, power off %lds\n", conf.dim_after,
			    conf.backlight_off_after, conf.poweroff_after);
		}
		time_t now = monotonic_seconds();
		int pos = read_position();
		int old_ac = ac_state;
		int sample = now >= next_log || pos != last_position || !battery.next;
		if (pos != last_position) {
			battery.next = 0;
			policy.retry = 0;
		}
		critical = poll_battery(&battery, now, power_state);
		watch_unplug(&battery, now, ac_state, conf.eco, st != DARK && pos != POS_CLOSED);
		eco = battery.on_battery ? conf.eco : 0;
		dim = screen_timeout(conf.dim_after, eco, 0);
		dark = screen_timeout(conf.backlight_off_after, eco, 1);
		/* No synchronous X round trips while the lid gates input. */
		if (lid_closed && pos == POS_CLOSED)
			idle = closed_idle + (now - closed_at);
		else
			idle = idle_seconds(info);
		if (!lid_closed && pos == POS_CLOSED) {
			closed_at = now;
			closed_idle = idle;
		}

		if (lid_closed && pos != POS_CLOSED) {
			opened = now;
			restore_backlight(&st, "lid opened");
		}
		lid_closed = pos == POS_CLOSED;
		if (opened >= 0 && idle > now - opened) idle = now - opened;
		if (!lid_closed && st != ACTIVE && idle < 2)
			restore_backlight(&st, "activity");

		if (!lid_closed && st == ACTIVE && dim > 0 && idle >= dim) {
			saved_brightness = get_param(WSDISPLAYIO_PARAM_BRIGHTNESS);
			pda_light_save(saved_brightness);
			if (saved_brightness > conf.dim_brightness)
				set_param(WSDISPLAYIO_PARAM_BRIGHTNESS, conf.dim_brightness);
			st = DIMMED;
			fprintf(stderr, "pda_idle: idle %lds, dimmed\n", idle);
		}
		if (st != DARK && (lid_closed || (dark > 0 && idle >= dark))) {
			if (st == ACTIVE) {
				saved_brightness = get_param(WSDISPLAYIO_PARAM_BRIGHTNESS);
				pda_light_save(saved_brightness);
			}
			set_param(WSDISPLAYIO_PARAM_BACKLIGHT, 0);
			st = DARK;
			publish_dark(dpy, 1);
			fprintf(stderr, "pda_idle: idle %lds, backlight off\n", idle);
		}
		if (sample || previous != st || old_ac != ac_state || critical) {
			if (sample) next_log = now + 60;
			char status[128];
			snprintf(status, sizeof(status), "%s %d %ld %ld %ld %d",
			    st == DARK ? "off" : st == DIMMED ? "dim" : "on",
			    eco, dim, dark, conf.poweroff_after, lid_closed);
			session_put("policy", status);
			if (button >= 0) {
				snprintf(status, sizeof(status), "%ld %ld", conf.sleep_after, conf.lid_sleep);
				session_put("sleep", status);
			}
			record_power(now, pos, critical);
		}
		previous = st;
		last_position = pos;
		if (critical) {
			if (warn_and_wait(info, &st, "Battery empty",
			    "Connect the charger to cancel", cancel_by_charger))
				poweroff("battery empty");
			battery.next = 0;
			continue;
		}
		if (button >= 0) {
			int count = button_count();
			enum sleep_reason reason = sleep_due(&policy, now,
			    count >= 0 && count != button, lid_closed, now - closed_at,
			    idle, conf.lid_sleep, conf.sleep_after);
			if (count >= 0) button = count;
			if (count >= 0 && reason != NO_SLEEP) {
				int slept = sleep_session(reason, lid_closed, button, info);
				time_t after = monotonic_seconds();
				policy.retry = after + 30;
				if (slept || reason == POWER_KEY) {
					policy.lid_done = lid_closed;
					opened = after;
					closed_at = after;
					closed_idle = 0;
					if (!lid_closed) restore_backlight(&st, "wake");
					battery.next = 0;
					continue;
				}
			}
		}
		if (conf.poweroff_after > 0 && idle >= conf.poweroff_after - conf.warn_before) {
			if (now < music_until || keepalive_running()) {
				if (now >= music_until) music_until = now + 30;
				wait = battery.next - monotonic_seconds();
				nap(wait > 1 ? 1 : wait > 0 ? wait : 1);
				continue;
			}
			if (warn_and_wait(info, &st, "No activity",
			    "Touch the screen or press a key to cancel", cancel_by_input))
				poweroff("no activity");
			continue;
		}

		if (st != ACTIVE) {
			nap(lid_closed ? 1 : 0.5);		/* dimmed or dark: notice input quickly */
			continue;
		}
		wait = next_check(idle, dim, dark, conf.poweroff_after - conf.warn_before,
			battery.next - monotonic_seconds());
		nap(wait > 2 ? 2 : wait);
	}
}
