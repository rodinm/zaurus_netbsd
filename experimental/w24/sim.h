/* Only linked into the QEMU test ramdisk. Storage and unmount are real. */
static int id,sec;
static int power_ready(void) { return 1; }
static int request(int code) { id=code/1000; sec=code%1000; return 0; }
static int read_stat(const char *key) {
#define VAL(k,v) if (!strcmp(key,"hw.str." #k)) return (v)
    VAL(lab_version,24); VAL(cf_ready,1); VAL(w24_ready,1); VAL(resumed,1);
    VAL(w24_id,id); VAL(armed_seconds,sec); VAL(elapsed,sec); VAL(wake,0x80000000U);
    VAL(cf_cpr,0x80c2); VAL(cpr_after,0x80c2); VAL(w24_cpr,cut_cf(id)?0x8040:0x80c2);
    VAL(sleep_pcfr,sharp_bus(id)?1:7); VAL(preflight_adc,210); VAL(resume_adc,208);
    return 0;
}
