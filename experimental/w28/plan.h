/* token, existing STR lab code, expected trial, RTC seconds.
 * A zero label marks qualification only. BUS uses W24 PCFR with no CF. */
static const struct w28_step {
    int token, code, trial, seconds;
    const char *label;
} w28_plan[] = {
    {1,100,0,10,0}, {2,6000,0,600,"Deep A"},
    {3,107,7,10,0}, {4,6007,7,600,"PXA"},
    {5,56010,16,10,0}, {6,56600,16,600,"GPIO"},
    {7,100,0,10,0}, {8,6000,0,600,"Bus"},
    {9,108,8,10,0}, {10,6008,8,600,"VRAM"},
    {11,109,9,10,0}, {12,6009,9,600,"+PLL"},
    {13,20011,11,10,0}, {14,20012,12,10,0},
    {15,30010,13,10,0}, {16,30600,13,600,"Panel+PXA"},
    {17,100,0,10,0}, {18,6000,0,600,"Deep B"}
};
#define W28_COUNT (sizeof(w28_plan)/sizeof(w28_plan[0]))
static inline int w28_bus(int token) { return token==7 || token==8; }
