/* No device access. Same deterministic replay on host and NetBSD/arm. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../experimental/w100/pages.h"
static struct q_pages state;
static uint32_t vram[0x160000/4], before[Q_WORDS];
static volatile uint32_t *pages[]={vram+WB_OFFSET/4,vram+Q_SECOND/4};
static uint16_t src[240][324];

static void frame(unsigned w,unsigned h,int stretch)
{
    uint32_t offset=0;
    unsigned front=state.front;
    memcpy(before,(const void *)pages[front],Q_BYTES);
    assert(q_prepare(&state,pages,src[0],w,h,324,stretch));
    assert(!q_submit(&state,0,&offset) && !offset);
    assert(!q_confirm(&state,1));
    assert(q_submit(&state,1,&offset));
    assert(offset==(front ? 0x925580 : 0x94b580));
    assert(!q_submit(&state,1,&offset));
    assert(!q_prepare(&state,pages,src[0],w,h,324,stretch));
    assert(!memcmp(before,(const void *)pages[front],Q_BYTES));
    assert(q_confirm(&state,1) && state.front!=front);
    for (int y=0;y<240;y++) for(int x=0;x<320;x++) {
        int sx=stretch ? x*(int)w/320 : x-(320-(int)w)/2;
        int sy=stretch ? y*(int)h/240 : y-(240-(int)h)/2;
        unsigned ref=(unsigned)sx<w && (unsigned)sy<h ? src[sy][sx] : 0;
        unsigned word=pages[state.front][y*160+x/2];
        assert(((word>>(16*(x&1)))&65535)==ref);
    }
}
int main(void)
{
    memset(vram,0xa5,sizeof(vram));
    assert(Q_SECOND==0x126000 && Q_SECOND+Q_BYTES<=sizeof(vram));
    assert(!q_prepare(&state,pages,src[0],321,200,324,0));
    assert(!q_prepare(&state,pages,src[0],320,240,319,0));
    for(unsigned y=0;y<240;y++) for(unsigned x=0;x<320;x++)
        src[y][x]=(uint16_t)(x+321*y+1);
    frame(320,200,0); assert(state.bytes==153600);
    frame(320,200,0); assert(state.bytes==153600);
    frame(320,200,0); assert(!state.bytes);
    src[20][120]^=7;
    frame(320,200,0); assert(state.bytes==4);
    frame(320,200,0); assert(state.bytes==4);
    frame(320,200,0); assert(!state.bytes);
    frame(320,200,1); frame(256,240,0); frame(256,240,1);
    frame(320,240,0);
    unsigned front=state.front;
    uint32_t offset;
    assert(q_prepare(&state,pages,src[0],320,240,324,0));
    assert(q_submit(&state,1,&offset) && !q_confirm(&state,0));
    assert(state.front==front && !q_prepare(&state,pages,src[0],320,240,324,0));
    assert(!q_confirm(&state,1));
    for(unsigned i=0;i<sizeof(vram);i+=4)
        if (i<WB_OFFSET || (i>=WB_OFFSET+Q_BYTES && i<Q_SECOND) ||
            i>=Q_SECOND+Q_BYTES) assert(vram[i/4]==0xa5a5a5a5);
    puts("PAGES_OK 320x200 256x240 320x240 dirty=4+4+0 timeout=stopped VGA=intact");
    return 0;
}
