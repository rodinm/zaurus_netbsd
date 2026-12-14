#ifndef PDA_POSITION_H
#define PDA_POSITION_H
#include <stdio.h>
#include <sys/types.h>
#include <sys/sysctl.h>

#define POS_TABLET 2
#define POS_CLOSED 3
#define POS_FILE "/var/run/pda_position"

/* The test override is in /var/run. No sensor or a failed read means open. */
static inline int read_position(void) {
    FILE *f = fopen(POS_FILE, "r");
    int pos = 0;
    size_t len = sizeof(pos);
    if (f) {
        if (fscanf(f, "%d", &pos) != 1)
            pos = 0;
        fclose(f);
    } else if (sysctlbyname("hw.zkbd.position", &pos, &len, NULL, 0) < 0)
        return 0;
    return pos;
}
#endif
