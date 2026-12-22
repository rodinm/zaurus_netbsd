/* SL-C860 root CF only. W32 also recovers a power-cycled socket. */
#include <dev/ata/wdvar.h>
#include <sys/timevar.h>
#include <dev/ata/atareg.h>
extern int str_cf_status(device_t);

extern int str_cf_config(device_t, int);
int cf_mode = 1, cf_alt = -1;
unsigned cf_checks, cf_rescued, cf_polled;
static int
set_cf_mode(SYSCTLFN_ARGS)
{
    struct sysctlnode node = *rnode;
    int choice = cf_mode;
    node.sysctl_data = &choice;
    int error = sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
    if (choice < 0 || choice > 2) return EINVAL;
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
    cf_mode = choice;
    atomic_swap_uint(&busy, 0);
    return 0;
}
unsigned str_cf_errors, str_cf_lost;
static int cf_before, cf_after, cf_ms, cf_ready, cf_irq;

/* W12. Keep the first cause even if a subsequent probe succeeds. */
static int cf_tries, cf_first, cf_status, cf_fixed, cf_ident, cf_failures;
extern int str_cf_busy(struct ata_channel *, int, int *, int *, int *);
extern void str_cf_release(struct ata_channel *);
static struct ata_channel *cf_held;
static int cf_pre_ticks, cf_pre_kind, cf_pre_left, cf_pre_flags;
static int cf_post_ticks, cf_post_kind, cf_post_left, cf_post_flags;

/* Bound each side of suspend to one second of scheduled waits. Never
 * sleep with the channel locked. A busy controller retains its own
 * timeout and completion path. */
static int
cf_wait_idle(struct ata_channel *ch, int before, int hold)
{
    int *wait_ticks = before ? &cf_pre_ticks : &cf_post_ticks;
    while (str_cf_busy(ch, hold, before ? &cf_pre_kind : &cf_post_kind,
        before ? &cf_pre_left : &cf_post_left,
        before ? &cf_pre_flags : &cf_post_flags)) {
        if (*wait_ticks >= hz) return before ? 20 : 15;
        ++*wait_ticks;
        (void)kpause("cfidle", false, 1, NULL);
    }
    if (hold) cf_held = ch;
    return 0;
}

static void
cf_release(void)
{
    if (cf_held) {
        str_cf_release(cf_held);
        cf_held = NULL;
    }
}

static int __unused
cf_prepare(void)
{
    device_t ctrl = device_find_by_xname("wdc0");
    cf_pre_ticks = cf_pre_kind = cf_pre_left = cf_pre_flags = 0;
    cf_post_ticks = cf_post_kind = cf_post_left = cf_post_flags = 0;
    cf_ms = cf_ready = cf_tries = cf_first = 0;
    cf_before = cf_after = cf_fixed = cf_status = cf_ident = cf_irq = -1;
    if (!ctrl || !device_is_a(device_parent(ctrl), "pcmcia")) return 11;
    cf_before = str_cf_config(ctrl, -1);
    return (cf_before <= 0 || cf_before >= 0x80) ? 12 : 0;
}

/* No resets or writes to the medium. Never issue IDENTIFY into a
 * pending data phase, after a model mismatch or after a command error. */
static int
cf_probe(struct wd_softc *wd, struct ata_channel *ch, device_t ctrl)
{
    struct ataparams params;
    int reason = 0;
    int option = str_cf_config(ctrl, -1);
    if (cf_tries == 1) cf_after = option;
    cf_fixed = option;
    if (option < 0 || option == 0xff) return 13;
    if (option != cf_before)
        cf_fixed = str_cf_config(ctrl, cf_before);
    if (cf_fixed != cf_before) return 13;
#if defined(WLAB) && (WLAB == 32 || WLAB == 33)
    /* Check alternate status while the ATA queue is still frozen. */
    if (cf_held) {
        cf_status=str_cf_status(ctrl);
        if ((cf_status & (WDCS_BSY|WDCS_DRDY|WDCS_DRQ|WDCS_DWF))!=WDCS_DRDY)
            return 16;
    }
#endif
    if (wd->atabus->ata_addref(wd->drvp)) return 14;
    /* Restore the PCMCIA mapping before restarting queued work. */
    cf_release();
    reason = cf_wait_idle(ch, 0, 0);
    if (!reason) {
        cf_status = str_cf_status(ctrl);
        if ((cf_status & (WDCS_BSY | WDCS_DRDY | WDCS_DRQ | WDCS_DWF)) != WDCS_DRDY) {
            reason = 16;
        } else {
            cf_ident = wd->atabus->ata_get_params(wd->drvp, AT_POLL, &params);
            if (cf_ident != CMD_OK) reason = cf_ident == CMD_AGAIN ? 17 : 18;
            else if (memcmp(params.atap_model, wd->sc_params.atap_model,
                        sizeof(params.atap_model))) reason = 19;
        }
    }
    wd->atabus->ata_delref(wd->drvp);
    return reason;
}

static int
cf_recover(device_t disk)
{
    struct wd_softc *wd = device_private(disk);
    struct ata_channel *ch = wd->drvp->chnl_softc;
    device_t ctrl = ch->ch_atac->atac_dev;
    struct timespec start, end;
    static const unsigned waits[] = {10000, 40000, 100000};
    int reason = 11;
    if (ctrl != device_find_by_xname("wdc0")) return reason;
    nanouptime(&start);
    for (unsigned i = 0; i < __arraycount(waits); i++) {
        if (!i) delay(waits[i]);
        else (void)kpause("cfprobe", false, MAX(1, mstohz(waits[i]/1000)), NULL);
        cf_tries++;
        reason = cf_probe(wd, ch, ctrl);
        if (cf_tries == 1) cf_first = reason;
        if (!reason || reason == 15 || reason >= 18) break;
    }
    nanouptime(&end);
    cf_ms = (end.tv_sec - start.tv_sec) * 1000 +
        (end.tv_nsec - start.tv_nsec) / 1000000;
    cf_ready = reason == 0;
    return reason;
}
