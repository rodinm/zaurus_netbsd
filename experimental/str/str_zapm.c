/* Same driver as production, plus a private battery preflight. */
#include <zaurus/dev/zapm.c>
#ifdef STR_BOXER
bool str_battery_ok(void);
bool
str_battery_ok(void)
{
    device_t dev = device_find_by_xname("zapm0");
    struct zapm_softc *sc = dev ? device_private(dev) : NULL;
    if (!sc || !mutex_tryenter(&sc->sc_mtx)) return false;
    bool ok = sc->battery_life >= 40 && sc->battery_life <= 100 &&
        sc->sc_chg == ZAPM_CHG_OFF && zapm_get_ac_state(sc) == APM_AC_OFF &&
        zapm_get_battery_compartment_state(sc);
    mutex_exit(&sc->sc_mtx);
    return ok;
}
#endif
