/* NetBSD guest probe. Compare the same idle workload on two builds. */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static unsigned long long
sample(int pid)
{
	struct kinfo_proc2 k;
	size_t size = sizeof(k);
	int mib[] = { CTL_KERN, KERN_PROC2, KERN_PROC_PID, pid, sizeof(k), 1 };

	if (sysctl(mib, 6, &k, &size, NULL, 0) < 0) {
		perror("KERN_PROC2");
		exit(1);
	}
	if (size != sizeof(k) || k.p_pid != pid) {
		fprintf(stderr, "Process unavailable\n");
		exit(1);
	}
	return k.p_uru_nvcsw;
}

int
main(int argc, char **argv)
{
	int pid;
	if (argc != 2 || (pid = atoi(argv[1])) <= 0) {
		fprintf(stderr, "Usage: power_switches PID\n");
		return 1;
	}
	unsigned long long a = sample(pid);
	if (sleep(20)) return 1;
	unsigned long long b = sample(pid);
	if (b < a) return 1;
	printf("voluntary %llu -> %llu delta=%llu\n", a, b, b - a);
	return 0;
}
