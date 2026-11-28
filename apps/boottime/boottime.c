/*
 * boottime.c — boot measurements on the Zaurus: prints the time since the
 * kernel started (seconds, with milliseconds) and a label.
 *
 *   /usr/libexec/boottime [label...]   ->   "12.345 label"
 *
 * /etc/rc prints one line after every rc.d script (rc_boottime=YES in
 * rc.conf; /var/run/rc.log, logs/<boot>/rc.txt on the card); pdagui, .xinitrc
 * and pda_home add the start of X and of the desktop to /var/run/boottime.txt
 * (logs/<boot>/boottime.txt). Static: it runs ~30 times per boot.
 */
#include <stdio.h>
#include <time.h>

int
main(int argc, char **argv)
{
	struct timespec ts;
	int i;

	clock_gettime(CLOCK_MONOTONIC, &ts);	/* NetBSD: time since boot */
	printf("%lld.%03ld", (long long)ts.tv_sec, ts.tv_nsec / 1000000);
	for (i = 1; i < argc; i++)
		printf(" %s", argv[i]);
	putchar('\n');
	return 0;
}
