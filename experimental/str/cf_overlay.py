"""Private W100 STR build only. Never change the shared NetBSD source."""
from pathlib import Path
import sys

src, dst = map(Path, sys.argv[1:])
if dst.exists() or dst.is_symlink():
    raise RuntimeError("Expected a new overlay directory")
files = {"ata/ata_wdc.c", "ata/wd.c", "pcmcia/wdc_pcmcia.c", "ic/wdc.c"}
def mirror(folder):
    (dst / folder).mkdir()
    for path in (src / folder).iterdir():
        rel = path.relative_to(src)
        if str(rel) in files:
            continue
        if any(f.startswith(str(rel) + '/') for f in files):
            mirror(rel)
        else:
            (dst / rel).symlink_to(path)
mirror(".")

def edit(name, old, new):
    data = (src/name).read_text()
    if data.count(old) != 1:
        raise RuntimeError("Unexpected driver in " + name)
    (dst/name).write_text(data.replace(old,new))

edit("ata/wd.c", """	if (sc->atabus->ata_addref(sc->drvp))
		return true; /* no need to complain */

	wd_flushcache(sc, AT_WAIT);
	wd_standby(sc, AT_WAIT);""", """	if (sc->atabus->ata_addref(sc->drvp))
		return device_unit(dv) != 0;

	extern int str_cf_trial, str_cf_result;
	int error = wd_flushcache(sc, AT_WAIT);
	if (device_unit(dv) != 0)
		wd_standby(sc, AT_WAIT);
	else if (error && error != ENODEV) {
		sc->atabus->ata_delref(sc->drvp);
		return false;
	} else if (str_cf_trial) {
		uint16_t features = sc->sc_params.atap_cmd_set1;
		if (features == 0xffff || !(features & WDC_CMD1_PM) ||
		    (error && (features & WDC_CMD1_CACHE)))
			str_cf_result = EOPNOTSUPP;
		else
			str_cf_result = wd_standby(sc, AT_WAIT);
		if (str_cf_result) {
			sc->atabus->ata_delref(sc->drvp);
			return false;
		}
	}""")
wd = dst / "ata/wd.c"
data = wd.read_text()
anchor = 'retry2:\n\t\tmutex_enter(&wd->sc_lock);'
assert data.count(anchor)==1
wd.write_text(data.replace(anchor,'''retry2:
		if (device_unit(dksc->sc_dev) == 0 && xfer->c_bio.error != REQUEUE) {
			extern unsigned str_cf_errors;
			atomic_inc_uint(&str_cf_errors);
		}
		mutex_enter(&wd->sc_lock);'''))
edit("ic/wdc.c", '\t__wdcerror(chp, "lost interrupt");', '''	{
		extern unsigned str_cf_lost;
		atomic_inc_uint(&str_cf_lost);
	}
	__wdcerror(chp, "lost interrupt");''')
for name in ("ic/wdc.c","ata/wd.c"):
    path = dst / name
    text = path.read_text()
    assert '#include <sys/param.h>' in text
    path.write_text(text.replace('#include <sys/param.h>', '#include <sys/param.h>\n#include <sys/atomic.h>',1))

# Obtain the PCMCIA function through its own driver, not a copied softc layout.
pcm = dst / "pcmcia/wdc_pcmcia.c"
pcm.write_text((src/"pcmcia/wdc_pcmcia.c").read_text()+"""
int str_cf_status(device_t);
int
str_cf_status(device_t dev)
{
	struct wdc_pcmcia_softc *sc = device_private(dev);
	struct wdc_regs *regs = &sc->wdc_regs;
	if (sc->sc_state != WDC_PCMCIA_ATTACHED || !sc->sc_ih ||
	    (sc->sc_wdcdev.cap & WDC_CAPABILITY_NO_AUXCTL))
		return -1;
	return bus_space_read_1(regs->ctl_iot, regs->ctl_ioh, wd_aux_altsts);
}

int str_cf_config(device_t, int);
int
str_cf_config(device_t dev, int saved)
{
	struct wdc_pcmcia_softc *sc = device_private(dev);
	struct pcmcia_function *pf = sc->sc_pf;
	if (sc->sc_state != WDC_PCMCIA_ATTACHED || !pf || !sc->sc_ih)
		return -1;
	int now = pcmcia_ccr_read(pf, PCMCIA_CCR_OPTION);
	if (saved > 0 && now != saved) {
		pcmcia_ccr_write(pf, PCMCIA_CCR_OPTION, saved);
		delay(1000);
		now = pcmcia_ccr_read(pf, PCMCIA_CCR_OPTION);
	}
	return now;
}
""")

# Only the private C860_W100 tree sees this ATA path.
bio = (src/"ata/ata_wdc.c").read_text()
def change(old, new):
    global bio
    if bio.count(old) != 1:
        raise RuntimeError("Unexpected ata_wdc.c near " + old[:70])
    bio = bio.replace(old, new)

change('#include "opt_ata.h"', '#define ATABUS_PRIVATE\n#include "opt_ata.h"')
anchor = "/*\n * Handle block I/O operation."
change(anchor, '#include "cf_queue.h"\n#include "cf_tail.h"\n\n' + anchor)
anchor = "if (atac->atac_cap & ATAC_CAP_NOIRQ)"
change(anchor, """if (cf_mode == 2 && !(ata_bio->flags & (ATA_READ | ATA_POLL)) &&
	    device_is_a(device_parent(atac->atac_dev), "pcmcia") &&
	    !(drvp->drive_flags & (ATA_DRIVE_DMA | ATA_DRIVE_UDMA)) &&
	    !(atac->atac_cap & ATAC_CAP_PIOBM)) {
		ata_bio->flags |= ATA_POLL;
		atomic_inc_uint(&cf_polled);
	}
	""" + anchor)
change("""		/* start timeout machinery */
		callout_reset(&chp->c_timo_callout,
		    ATA_DELAY / 1000 * hz, wdctimeout, chp);""", """		if (cf_mode == 1 && cf_write_tail(xfer) &&
		    !(wdc->cap & WDC_CAPABILITY_NO_AUXCTL) &&
		    device_is_a(device_parent(atac->atac_dev), "pcmcia"))
			callout_reset(&chp->c_timo_callout,
			    CF_EARLY_TICKS, cf_tail_check, chp);
		else
			callout_reset(&chp->c_timo_callout,
			    ATA_DELAY / 1000 * hz, wdctimeout, chp);""")
# drv_done may free xfer. Return continuation from the interrupt function
# rather than examining xfer after completion.
change("""	wdc_ata_bio_intr(chp, xfer, 0);
	return (xfer->c_bio.flags & ATA_ITSDONE) ? ATAPOLL_DONE : ATAPOLL_AGAIN;""",
       """	return wdc_ata_bio_intr(chp, xfer, 0) == 2 ?
	    ATAPOLL_AGAIN : ATAPOLL_DONE;""")
change("""		return 1;
	}

	/* Done with this transfer */""","""		return irq ? 1 : 2;
	}

	/* Done with this transfer */""")
anchor = "drv_err = wdc_ata_err(drvp, ata_bio, tfd);"
change(anchor, anchor + """
	if (cf_write_tail(xfer) && !cf_complete(ATACH_ST(tfd)) &&
	    drv_err != WDC_ATA_ERR) {
		ata_bio->error = TIMEOUT;
		goto err;
	}""")
(dst/"ata/ata_wdc.c").write_text(bio)
(dst/"ata/cf_tail.h").write_text(Path(__file__).with_name("cf_tail.h").read_text())
(dst/"ata/cf_queue.h").write_text(Path(__file__).with_name("cf_queue.h").read_text())
