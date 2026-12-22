/* Ordered test protocol. Zero seconds means awake. */
enum { RESET_ONLY, CONTROL, SHARP_ALL, LINUX_ALL };
static const struct w28_step {
    int token, code, trial, seconds;
    const char *label;
    int path;
} w28_plan[] = {
    {1,20011,11,0,"W29 reset",RESET_ONLY},
#if WLAB == 30
    {2,20011,11,10,"Panel",CONTROL},
    {3,20012,12,10,"Cold",CONTROL},
    {4,30010,13,10,"Control",CONTROL},
    {5,30010,13,10,"Sharp",SHARP_ALL},
    {6,30010,13,10,"Linux",LINUX_ALL},
    {7,30600,13,600,"Control",CONTROL},
    {8,30600,13,600,"Sharp",SHARP_ALL},
    {9,30600,13,600,"Linux",LINUX_ALL},
    {10,30600,13,600,"Linux",LINUX_ALL},
    {11,30600,13,600,"Sharp",SHARP_ALL},
    {12,30600,13,600,"Control",CONTROL},
#elif WLAB == 31 || WLAB == 32
    {2,20011,11,10,"Panel",CONTROL},
    {3,20012,12,10,"Cold",CONTROL},
    {4,30010,13,10,"LinuxCF",LINUX_ALL},
#define SAMPLE(n) {n,30600,13,600,"LinuxCF",LINUX_ALL}
#define HOUR(n) SAMPLE(n),SAMPLE(n+1),SAMPLE(n+2),SAMPLE(n+3),SAMPLE(n+4),SAMPLE(n+5)
    HOUR(5), HOUR(11),
#if WLAB == 32
    HOUR(17), HOUR(23), HOUR(29), HOUR(35), HOUR(41), HOUR(47),
#endif
#undef HOUR
#undef SAMPLE
#elif WLAB != 29
#error Invalid W100 plan
#endif
};
#define W28_COUNT (sizeof(w28_plan)/sizeof(w28_plan[0]))
static inline int w28_bus(int token) { return (WLAB == 31 || WLAB == 32) && token >= 4 && token <= (int)W28_COUNT; }
