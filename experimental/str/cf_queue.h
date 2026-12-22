/* Private W13 ata_wdc.c extension. The C860 socket is single-channel PIO.
 * Inspect both lists under the channel lock. Never export a transfer pointer. */
int str_cf_busy(struct ata_channel *, int, int *, int *, int *);
void str_cf_release(struct ata_channel *);

int
str_cf_busy(struct ata_channel *ch, int hold, int *kind, int *left, int *flags)
{
    ata_channel_lock(ch);
    struct ata_queue *q = ch->ch_queue;
    struct ata_xfer *x = ata_queue_get_active_xfer_locked(ch);
    int pending = x == NULL;
    if (pending) x = SIMPLEQ_FIRST(&q->queue_xfer);
    int busy = x != NULL || q->queue_active || q->queue_freeze;
    if (x) {
        *kind = x->ops != &wdc_bio_xfer_ops ? 3 :
            (x->c_bio.flags & ATA_READ) ? 1 : 2;
        if (pending) *kind += 4;
        *left = x->c_bcount;
        *flags = x->c_flags;
    } else if (busy) {
        *kind = 4;
        *left = *flags = 0;
    } else if (hold) {
        /* Same counter as ata_channel_freeze_locked (private to ata.c).
         * Do not freeze a busy queue or stack with another freeze. */
        q->queue_freeze++;
    }
    ata_channel_unlock(ch);
    return busy;
}

void
str_cf_release(struct ata_channel *ch)
{
    int s = splbio();
    ata_channel_lock(ch);
    ata_channel_thaw_locked(ch);
    ata_channel_unlock(ch);
    atastart(ch);
    splx(s);
}
