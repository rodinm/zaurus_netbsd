"""Exercise the Boxer-only menu path with a simulated verified RTC wake."""
from pathlib import Path
import subprocess
import tempfile

src = (Path(__file__).resolve().parents[1] / 'apps/pda/pda_home.c').read_text()
code = """
#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <string.h>
#define XBell(a,b) ((void)0)
#define XSync(a,b) ((void)0)
#define system(cmd) player
static int player, gate, released=1, interval=10, cycles=1, result, count, modes_seen[16];
static int sleep_input_released(void) { return released; }
static int sleep_gate(void) { return gate; }
static void sleep_log(int before,int err) {}
static int str_value(const char *key) {
    if (!strcmp(key,"hw.str.cycles")) return cycles;
    if (!strcmp(key,"hw.str.interval")) return interval;
    if (!strcmp(key,"hw.str.result")) return result;
    return !strcmp(key,"hw.str.resumed");
}
static int sysctlbyname(const char *key,void *a,void *b,int *v,size_t n) {
    if (!strcmp(key,"hw.str.interval")) { interval=*v; return 0; }
    assert(!strcmp(key,"hw.str.request"));
    modes_seen[count++]=*v;
    if (*v==3) cycles++;
    errno=result=*v==4 ? ECANCELED : 0;
    return result ? -1 : 0;
}
"""
code += src[src.index('enum { POWER_MENU'):src.index('static int str_value')]
code += src[src.index('static void next_alarm'):src.index('static int term_size')]
code += """
int main(void) {
    confirm_power=POWER_MENU; sleep_seconds=10;
    next_alarm(); assert(interval==10);
    sleep_action(); assert(confirm_power==SLEEP_CHECK && count==0);
    sleep_action(); assert(confirm_power==SLEEP_READY && count==3);
    confirm_power=POWER_MENU; timed_wake=1;
    int expected[]={60,300,600,1800,10};
    for(int i=0;i<5;i++) { next_alarm(); assert(interval==expected[i]); }
    gate=3; sleep_action(); assert(sleep_blocked==3 && cycles==1);
    confirm_power=POWER_MENU; gate=0; released=0; sleep_action();
    assert(sleep_error==ECANCELED && cycles==1);
    confirm_power=POWER_MENU; released=1; player=1; sleep_action();
    assert(sleep_error==EBUSY && cycles==1);
    confirm_power=POWER_MENU; player=0; count=0; sleep_action();
    assert(count==4 && cycles==2 && !sleep_error && confirm_power==SLEEP_REPORT);
    assert(modes_seen[0]==1 && modes_seen[1]==4 && modes_seen[2]==2 && modes_seen[3]==3);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "menu"
    subprocess.run(["cc", "-Wall", "-Werror", "-x", "c", "-", "-o", exe],
                   input=code, text=True, check=True)
    subprocess.run([exe], check=True)
print("STR menu passed")
