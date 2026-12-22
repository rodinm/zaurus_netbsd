/* Fixed, bounded CF plans. Do not execute text from the card. */
enum { MIX=4, STRESS, MEASURE, REFERENCE, NIGHT };
struct lab_stage { const char *name; int id, count, seconds; unsigned needs; };
static const struct lab_stage plan[] = {
    {"Deep",0,3,10,0}, {"VRAM",8,3,10,1}, {"PLL",9,3,10,3},
    {"LCD",11,3,10,1}, {"Combined",13,1,120,15},
    {"Stress",13,20,10,31}, {"Combined ADC",13,2,600,63},
    {"Deep ADC",0,2,600,1}, {"Night",13,32,900,63},
    /* Independent short checks, then mirror the order for a second
     * sample. A failed pin test must disqualify dependent combinations. */
    {"Remote",14,2,10,1}, {"Keys",15,2,10,1}, {"Both",16,2,10,0x601},
    {"Deep A",0,1,600,1}, {"Remote A",14,1,600,0x201},
    {"Keys A",15,1,600,0x401}, {"Both A",16,1,600,0xe01},
    {"Both B",16,1,600,0x8e01}, {"Keys B",15,1,600,0x4401},
    {"Remote B",14,1,600,0x2201}, {"Deep B",0,1,600,0x1001}
};
static unsigned plan_mask(const char *s) {
    if (!strcmp(s,"sweep")) return 0xe1f;
    if (!strcmp(s,"survey")) return 0xffe1f;
    if (!strcmp(s,"matrix")) return 0xffe01;
    if (!strcmp(s,"quick")) return 31;
    if (!strcmp(s,"day")) return 63;
    if (!strcmp(s,"full")) return 255;
    if (!strcmp(s,"night")) return 63 | (1U<<NIGHT);
    return 0;
}
/* Replay only complete records in order. An interrupted stage is quarantined
 * on recovery, including every later stage depending on its success. */
struct progress { unsigned done, passed; int active; };
static int next_stage(unsigned mask, unsigned done) {
    for (int i=0;i<(int)(sizeof(plan)/sizeof(plan[0]));i++) if (mask & ~done & (1U<<i)) return i;
    return -1;
}
static int replay(FILE *f,const char *name,unsigned mask,struct progress *p) {
    char line[512],header[64];
    snprintf(header,sizeof(header),"W23 %s\n",name);
    *p=(struct progress){0,0,-1};
    if (!fgets(line,sizeof(line),f) || strcmp(line,header)) return 0;
    while (fgets(line,sizeof(line),f)) {
        if (!strchr(line,'\n')) return 0;
        if (*line=='#') continue;
        int i=next_stage(mask,p->done);
        char expected[24];
        snprintf(expected,sizeof(expected),"%c %d\n",line[0],i);
        if (i<0 || strcmp(line,expected)) return 0;
        unsigned bit=1U<<i;
        int ready=(plan[i].needs & p->passed)==plan[i].needs;
        if (*line=='B' && p->active<0 && ready) p->active=i;
        else if ((*line=='P' && p->active==i) ||
            (*line=='S' && (p->active==i || !ready))) {
            p->done|=bit;
            if (*line=='P') p->passed|=bit;
            p->active=-1;
        } else return 0;
    }
    return !ferror(f);
}
