#ifndef PDA_BATTERY_DISPLAY_H
#define PDA_BATTERY_DISPLAY_H
#include <time.h>

/* Voltage is biased while charging. Keep the APM sample intact for
 * diagnostics and critical power decisions. Negative means no estimate. */
struct battery_display {
    time_t last, unplug, high, step;
    int value, initialized, on_ac, checking_high;
};

static inline int
battery_display_update(struct battery_display *b, time_t now, int ac,
    int charge, int raw, int critical)
{
    if (ac == 1 || charge == 1) {
        *b = (struct battery_display){ .on_ac = 1 };
        return -1;
    }
    if (ac != 0 || raw < 0 || raw > 100) return -1;
    if (b->on_ac) {
        b->unplug = now + 90;
        b->on_ac = 0;
    }
    if (critical || raw <= 20) {
        *b = (struct battery_display){ .initialized = 1, .value = raw,
            .step = now, .last = now };
        return raw;
    }
    if (now < b->unplug) return -1;
    if ((b->initialized || b->checking_high) && (now < b->last || now-b->last > 120))
        *b = (struct battery_display){0};
    b->last = now;
    /* A cold start immediately after charging can read 214 for two
     * minutes, then fall to 209. Require sustained high readings. */
    if (raw == 100) {
        if (!b->checking_high) b->high = now;
        b->checking_high = 1;
        if (now-b->high < 180) return b->initialized ? b->value : -1;
    } else b->checking_high = 0;
    if (!b->initialized) {
        b->initialized = 1;
        b->value = raw;
        b->step = now;
    } else if (raw <= b->value) {
        b->value = raw;
        b->step = now;
    } else if (now-b->step >= 60) {
        /* Limit apparent recovery when a heavy load stops. */
        b->value++;
        b->step = now;
    }
    return b->value;
}
#endif
