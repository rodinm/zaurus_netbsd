/* W33 uses the W32 power sequence without the one-shot lab protocol. */
enum { RESET_ONLY, CONTROL, SHARP_ALL, LINUX_ALL };
static inline int
daily_deep(int mode, int profile, int cf, int errors, int lost, int failures)
{
    return mode==3 && profile==2 && cf==1 && !errors && !lost && !failures;
}
static inline int
daily_interval(int seconds, int qualified)
{
    return !qualified ? 10 : seconds>600 ? 600 : seconds;
}
