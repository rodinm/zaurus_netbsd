#include <assert.h>
#include <stdio.h>
#include "../apps/pda/battery_display.h"

int main(int argc, char **argv)
{
    struct battery_display b = {0};
#define sample(t,ac,ch,pct) battery_display_update(&b,t,ac,ch,pct,0)
    assert(sample(0,0,0,85)==85);
    assert(sample(10,0,0,88)==85);
    assert(sample(70,0,0,88)==86);
    assert(sample(80,1,1,100)==-1);
    assert(sample(100,1,2,100)==-1);
    assert(sample(110,0,0,98)==-1);
    assert(sample(200,0,0,85)==85);
    assert(sample(201,0,0,10)==10);
    b=(struct battery_display){0};
    for (int i=0;i<180;i++) assert(sample(i,0,0,100)==-1);
    assert(sample(180,0,0,100)==100);
    assert(sample(181,0,0,90)==90);
    assert(sample(182,0,0,-1)==-1);
    int n=0, raw_full=0, shown_full=0, charging=0;
    for (int i=1;i<argc;i++) {
        FILE *f=fopen(argv[i],"r");
        assert(f);
        b=(struct battery_display){0};
        char line[512];
        assert(fgets(line,sizeof(line),f));
        while (fgets(line,sizeof(line),f)) {
            int t,ac,pct,ch,critical;
            assert(sscanf(line,"%d,%*d,%d,%d,%*d,%*[^,],%*d,%*d,%*d,%d,%d",
                &t,&ac,&pct,&ch,&critical)==5);
            int v=battery_display_update(&b,t,ac,ch,pct,critical);
            if (ch==1 || ac==1) assert(v==-1);
            raw_full+=pct==100;
            charging+=pct==100 && ch==1;
            shown_full+=v==100;
            n++;
        }
        fclose(f);
    }
    if (argc>1) printf("%d logs %d samples raw100=%d charging100=%d shown100=%d\n",
        argc-1,n,raw_full,charging,shown_full);
}
