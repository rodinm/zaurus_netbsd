/* Compact system summary for the Z860 terminal. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#include <dev/apm/apmbios.h>
#include <dev/apm/apmio.h>
#include <uvm/uvm_extern.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *cyan = "", *orange = "", *reset = "";

static void
label(const char *name)
{
    printf("  %s%-10s%s", cyan, name, reset);
}

int
main(void)
{
    struct utsname u;
    struct uvmexp_sysctl vm = {0};
    struct apm_power_info pi = {0};
    struct timespec ts;
    size_t n = sizeof(vm);
    unsigned int physical;
    size_t bytes = sizeof(physical);
    const char *term = getenv("TERM");
    int fd;

    if (uname(&u) < 0) {
        perror("uname");
        return 1;
    }
    if (isatty(STDOUT_FILENO) && term && strcmp(term, "dumb") && !getenv("NO_COLOR")) {
        cyan = "\033[36m";
        orange = "\033[33m";
        reset = "\033[0m";
    }
    printf("\n  %s __  ___ %s___ ___ _ _ %s_ _%s\n"
           "  %s|_) |_   %s |   |   Y  %s X %s\n"
           "  %s| \\ |__  %s |   |   |  %s/ \\%s\n",
           orange, reset, cyan, reset, orange, reset, cyan, reset,
           orange, reset, cyan, reset);
    printf("\n  %sre%sTTY%sx%s  Z860  1.0.1\n  %s----------------------------%s\n",
        orange, reset, cyan, reset, orange, reset);
    label("OS");
    printf("%s %s (%s)\n", u.sysname, u.release, u.machine);
    if (strstr(u.version, "ZAURUS_QEMU")) {
        label("Device"); puts("QEMU spitz");
        label("CPU"); puts("PXA270");
    } else {
        label("Device"); puts("Sharp Zaurus SL-C860");
        label("CPU"); puts("Intel PXA255 400 MHz");
        label("GPU"); puts("ATI Imageon W100");
    }
    label("Display"); puts("640x480 RGB565");
    label("Desktop"); puts("reTTYx Desktop 3.2");
    label("Memory");
    if (sysctlbyname("hw.physmem", &physical, &bytes, NULL, 0) == 0 &&
        sysctlbyname("vm.uvmexp2", &vm, &n, NULL, 0) == 0 &&
        vm.pagesize > 0 && physical > 0 && vm.free >= 0 && vm.free <= physical / vm.pagesize)
        printf("%lld / %lld MiB (incl. cache)\n",
            (long long)((physical - vm.free * vm.pagesize) >> 20),
            (long long)(physical >> 20));
    else
        puts("unavailable");
    label("Battery");
    fd = open("/dev/apm", O_RDONLY);
    if (fd >= 0 && ioctl(fd, APM_IOC_GETPOWER, &pi) == 0 &&
        !(pi.battery_flags & (APM_BATT_FLAG_NO_SYSTEM_BATTERY | APM_BATT_FLAG_NOBATTERY)) && pi.battery_life <= 100)
        printf("%u%%%s\n", (unsigned)pi.battery_life, pi.ac_state == APM_AC_ON ? " (AC)" : "");
    else
        puts("unavailable");
    if (fd >= 0)
        close(fd);
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        label("Uptime");
        printf("%ldh %02ldm\n", (long)(ts.tv_sec / 3600), (long)(ts.tv_sec / 60 % 60));
    }
    putchar('\n');
    return 0;
}
