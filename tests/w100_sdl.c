/* Exercise the actual SDL presenter on NetBSD/arm with a RAM framebuffer. */
#include <sys/ioctl.h>
#include <assert.h>
#include <stdarg.h>
static int model(int, unsigned long, ...);
#define ioctl model
#define ZAURUS_W100_SDL
#include "../patches/sdl/SDL_zaurusfb.c"
static uint32_t pixels[128][100], shown[128][96], screen[480][320];
static int failure, calls;
static int model(int fd,unsigned long req,...)
{
    va_list args;
    va_start(args,req);
    if (req==W100IO_BENCH) {
        struct wb_cmd *c=va_arg(args,struct wb_cmd *);
        c->chip=0x57411002; c->pitch=1280;
        va_end(args);
        return 0;
    }
    assert(fd==17 && req==W100IO_RECT);
    struct wb_rect *r=va_arg(args,struct wb_rect *);
    va_end(args);
    assert(r->surface==WB_SCREEN && r->dx+r->w<=640 && r->dy+r->h<=480);
    calls++;
    if (failure) { errno=failure; return -1; }
    for (unsigned y=0;y<r->h;y++) for (unsigned x=0;x<r->w/2;x++)
        screen[r->dy+y][r->dx/2+x]=r->op==WB_FILL ? r->color*65537U :
            screen[r->sy+y][r->sx/2+x];
    return 0;
}
static void verify(void)
{
    for (int y=0;y<128;y++) {
        assert(!memcmp(shown[y],pixels[y],384));
        assert(!memcmp(screen[y+19]+7,pixels[y],384));
    }
}
int main(void)
{
    z.mem=(uint8_t *)screen; z.stride=1280; z.fb_w=640; z.fb_h=480;
    z.x=14; z.y=19; z.pitch=400; z.w=192; z.h=128; z.state=1;
    z.shown=shown[0]; z.pixels=(uint8_t *)pixels;
    unsetenv("SDL_ZAURUS_W100"); w100_open(17); assert(!accel.enabled);
    setenv("SDL_ZAURUS_W100","1",1); z.force=1; w100_open(17); assert(!accel.enabled);
    z.force=0; w100_open(17); assert(accel.enabled);
    write_rect(0,0,192,128,1); verify(); assert(accel.fills==1);
    write_rect(0,0,192,128,0); assert(calls==1);
    for (int y=0;y<64;y++) for(int i=0;i<32;i++) pixels[y][i]=7+y*32+i;
    write_rect(0,0,64,64,0); verify();
    for(int y=0;y<64;y++) memcpy(pixels[y]+32,pixels[y],128);
    write_rect(64,0,64,64,0); verify(); assert(accel.copies==1);
    for(int y=0;y<64;y++) memcpy(pixels[y]+64,pixels[y],128);
    pixels[59][75]^=123;
    write_rect(128,0,64,64,0); verify(); assert(calls==2);
    pixels[100][12]=123;
    write_rect(25,100,1,1,0); verify();
    setenv("RETTYX_FALLOUT_SCROLL","1",1);
    w100_open(17);
    for (int y=0;y<128;y++) for(int i=0;i<96;i++) pixels[y][i]=1+y*96+i;
    write_rect(0,0,192,128,1); verify();
    for (int sign=-1;sign<=1;sign+=2) {
        int prev=calls;
        for (int y=0;y<128;y++)
            memmove(pixels[y]+(sign>0?16:0),pixels[y]+(sign<0?16:0),80*4);
        pixels[31][40]^=123;
        write_rect(0,0,192,128,0); verify(); assert(calls>prev);
        prev=calls;
        memmove(pixels+(sign>0?12:0),pixels+(sign<0?12:0),116*sizeof(pixels[0]));
        write_rect(0,0,192,128,0); verify(); assert(calls>prev);
    }
    int previous=calls;
    failure=ENOTTY;
    memset(pixels,17,sizeof(pixels));
    write_rect(-4,-2,210,144,0); verify(); assert(!accel.enabled && calls==previous+1);
    failure=ETIMEDOUT; w100_open(17);
    memset(pixels,33,sizeof(pixels));
    write_rect(0,0,192,128,0); assert(z.state<0 && calls==previous+2);
    assert(shown[0][0]==0x11111111 && screen[19][7]==0x11111111);
    puts("PRESENTER_OK");
    return 0;
}
