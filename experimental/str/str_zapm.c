/* Same driver as production, plus a private battery preflight. */
#include <zaurus/dev/zapm.c>
#ifdef STR_BOXER
static int
power_reason(struct zapm_softc *sc, int ac, int adc, int stable)
{
    int reason = 0;
    if (!stable || adc < 0 ||
        (ac == APM_AC_OFF ? adc != 0 :
         (adc < C860_CHARGE_ACIN_LOW || adc > C860_CHARGE_ACIN_HIGH)))
        reason = 2;
    else if (ac != APM_AC_OFF) reason = 3;
    else if (!zapm_get_battery_compartment_state(sc)) reason = 4;
    else if (sc->sc_chg != ZAPM_CHG_OFF) reason = 5;
    else if (sc->battery_life < 40 || sc->battery_life > 100) reason = 6;
    return reason;
}

/* Read the ADC independently of the charger's cached sc_acin. No changes
 * to charger outputs or the charge state machine. Reject a moving plug. */
int str_power_sample(char *, size_t);
int
str_power_sample(char *buf, size_t len)
{
    device_t dev = device_find_by_xname("zapm0");
    struct zapm_softc *sc = dev ? device_private(dev) : NULL;
    if (!sc || !ZAURUS_ISC860) return ENODEV;
    if (!mutex_tryenter(&sc->sc_mtx)) return EBUSY;
    int pin = pxa2x0_gpio_get_bit(sc->sc_ac_detect_pin);
    int adc = max1111_adc_value_avg(JK_VAD, 1);
    int stable = pin == pxa2x0_gpio_get_bit(sc->sc_ac_detect_pin);
    snprintf(buf, len, "pin=%d adc=%d cached=%d ac=%d charge=%d lock=%d gate=%d",
        pin, adc, sc->sc_acin, sc->ac_state, sc->sc_chg,
        zapm_get_battery_compartment_state(sc),
        power_reason(sc, pin ? APM_AC_ON : APM_AC_OFF, adc, stable));
    mutex_exit(&sc->sc_mtx);
    return stable ? 0 : EAGAIN;
}

/* hw.str.blocked codes, also used by the power dialog. */
int str_power_block(void);
int
str_power_block(void)
{
    device_t dev = device_find_by_xname("zapm0");
    struct zapm_softc *sc = dev ? device_private(dev) : NULL;
    if (!sc || !ZAURUS_ISC860 || !mutex_tryenter(&sc->sc_mtx)) return 1;
    int ac = zapm_get_ac_state(sc);
    int adc = max1111_adc_value_avg(JK_VAD, 1);
    /* RTC maintenance wakes may precede the next APM poll. Use a fresh
     * reading as well as the cached percentage (C860 no-AC 40% = 189). */
    int volt = zapm_get_battery_volt();
    int reason = power_reason(sc, ac, adc, ac == zapm_get_ac_state(sc));
    if (!reason && (volt < 189 || volt > 255)) reason = 6;
    mutex_exit(&sc->sc_mtx);
    return reason;
}
#endif
