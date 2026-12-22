#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../apps/pda/lab_plan.h"
static struct progress p;
static int read_test(const char *text) {
    FILE *f=tmpfile();
    assert(f);
    fputs(text,f);
    rewind(f);
    int ok=replay(f,"day",plan_mask("day"),&p);
    fclose(f);
    return ok;
}
int main(void) {
    assert(!plan_mask("day;shutdown"));
    assert(!plan_mask("matrix2"));
    assert(plan_mask("survey")== (plan_mask("matrix")|plan_mask("quick")));
    assert(plan_mask("sweep")==0xe1f);
    FILE *f=tmpfile();
    assert(f);
    unsigned mask=plan_mask("matrix"), done=0;
    int seconds=0, cycles=0, id[]={0,14,15,16,16,15,14,0};
    fputs("W23 matrix\n",f);
    for (int i;(i=next_stage(mask,done))>=0;) {
        if (i>=12) {
            assert(plan[i].id==id[i-12]);
            seconds+=10;
            cycles++;
        }
        seconds+=plan[i].count*plan[i].seconds;
        cycles+=plan[i].count;
        fprintf(f,"B %d\nP %d\n",i,i);
        done|=1U<<i;
    }
    rewind(f);
    assert(replay(f,"matrix",mask,&p) && p.passed==mask && p.active==-1);
    assert(seconds==4970 && cycles==25);
    fclose(f);
    assert(plan_mask("full")==255 && plan_mask("night")==319);
    assert(read_test("W23 day\nB 0\n# sample\nP 0\nB 1\n"));
    assert(p.active==1 && p.done==1 && p.passed==1);
    assert(read_test("W23 day\nB 0\nP 0\nB 1\nS 1\nS 2\nB 3\nP 3\nS 4\nS 5\n"));
    assert(p.passed==9 && next_stage(63,p.done)==-1);
    assert(!read_test("W23 day\nB 0\nP 0\nB 1\nS 1\nB 2\n"));
    assert(!read_test("W23 full\n"));
    assert(!read_test("W23 day\nB 0\nP 0"));
    assert(!read_test("W23 day\nP 0\n"));
    assert(!read_test("W23 day\nSUMMARY PASS\n"));
}
