/* W11: only the last already-submitted PIO write to the C860 CF.
 * Keep reads, DMA, command transfers and intermediate DRQ phases untouched. */
#include <sys/atomic.h>
extern int cf_mode;
extern unsigned cf_checks, cf_rescued, cf_polled;
extern int cf_alt;

static bool
cf_write_tail(const struct ata_xfer *x)
{
    return x->ops == &wdc_bio_xfer_ops &&
        !(x->c_flags & (C_DMA | C_PIOBM | C_ATAPI | C_TIMEOU)) &&
        !(x->c_bio.flags & ATA_READ) && x->c_bio.nbytes > 0 &&
        x->c_bcount == x->c_bio.nbytes;
}

static bool
cf_complete(unsigned st)
{
    return (st & (WDCS_BSY | WDCS_DRQ | WDCS_DWF | WDCS_ERR | WDCS_DRDY))
        == WDCS_DRDY;
}

#define CF_EARLY_TICKS MAX(1, hz / 10)
static void
cf_tail_check(void *arg)
{
    struct ata_channel *chp = arg;
    int s = splbio();
    callout_ack(&chp->c_timo_callout);
    if (!(chp->ch_flags & ATACH_IRQ_WAIT)) goto out;
    struct ata_xfer *x = ata_queue_get_active_xfer(chp);
    if (!x || ata_timo_xfer_check(x)) goto out;
    /* This is the original single-channel timeout, not a second callout.
     * A normal completion cancels it, including the rearmed deadline. */
    callout_reset(&chp->c_timo_callout, ATA_DELAY / 1000 * hz - CF_EARLY_TICKS,
        wdctimeout, chp);
    if (!cf_write_tail(x) || (x->c_flags & C_POLL)) goto out;
    struct wdc_regs *regs = &CHAN_TO_WDC(chp)->regs[chp->ch_channel];
    atomic_inc_uint(&cf_checks);
    cf_alt = bus_space_read_1(regs->ctl_iot, regs->ctl_ioh, wd_aux_altsts);
    /* The normal interrupt handler still reads primary status, handles
     * errors and accounts for every byte. Never replay data here. */
    if (cf_complete(cf_alt) && wdcintr(chp) == 1)
        atomic_inc_uint(&cf_rescued);
out:
    splx(s);
}
