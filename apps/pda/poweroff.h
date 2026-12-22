#ifndef RETTYX_POWEROFF_H
#define RETTYX_POWEROFF_H
#include <unistd.h>
/* Allow older updates and a failed X server to shut down normally. */
static inline void desktop_poweroff(const char *why) {
    execl("/usr/bin/pda_home","pda_home","--poweroff",why,(char *)NULL);
    execl("/sbin/shutdown","shutdown","-p","now",why,(char *)NULL);
}
#endif
