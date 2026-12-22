/* Appended to the private C860 zmci.c. Only the RAM diagnostic init may
 * call this, with the FAT unmounted and all raw descriptors closed. */
#include <dev/sdmmc/sdmmcvar.h>
#include <dev/sdmmc/sdmmcchip.h>
int w26_mmc(int);
int
w26_mmc(int op)
{
    device_t dev=device_find_by_xname("pxamci0");
    if (!dev) return ENXIO;
    struct zmci_softc *z=device_private(dev);
    struct pxamci_softc *host=&z->sc;
    if (!host->sc_sdmmc) return ENXIO;
    struct sdmmc_softc *bus=device_private(host->sc_sdmmc);
    if (op==1) {
        if (host->sc_cmd || w26_hidden || !zmci_card_detect(z)) return EBUSY;
        int error=sdmmc_chip_host_reset(bus->sc_sct,bus->sc_sch);
        if (error) return error;
        bus_space_write_4(host->sc_iot,host->sc_ioh,MMC_CLKRT,host->sc_clkrt);
        return 0;
    }
    /* The driver's discovery thread owns detach, power and enumeration.
     * Do not detach an ld or change the slot supply directly here. */
    if (op!=2 && op!=3) return EINVAL;
    if (op==2 && host->sc_cmd) return EBUSY;
    w26_hidden=(op==2);
    pxamci_card_detect_event(host);
    return 0;
}
