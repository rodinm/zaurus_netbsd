/* Record every LZ9JG18 command, including DAC clocks. No real rail sensing. */
#include <assert.h>
#include <stdint.h>
static unsigned seq[256], count, pos;
static void push(unsigned cmd) {
    assert(count < sizeof(seq)/sizeof(seq[0]));
    seq[count++] = cmd;
}
static void zssp_write_lz9jg18_reg(unsigned reg, unsigned val) {
    assert(reg < 8 && reg != 2 && val < 32);
    push((reg << 5) | val);
}
static void cpu_drain_writebuf(void) { push(256); }
static void delay(unsigned us) { push(256+us); }
#include "../experimental/w100/panel_sleep.h"

static void expect(unsigned v) {
    assert(pos < count && seq[pos++] == v);
}
static void edge(unsigned value) {
    expect(0x60 + value);
    expect(266);
}
static void bias(unsigned base, unsigned com) {
    edge(base+3); edge(base+1); edge(base);
    for (int i=0; i<3; i++) {
        unsigned byte=0;
        for (int j=0; j<9; j++) {
            assert(pos<count);
            unsigned bit=(seq[pos]>>1)&1;
            if (j==8) assert(!bit);
            else byte=2*byte+bit;
            edge(base+2*bit); edge(base+2*bit+1); edge(base+2*bit);
        }
        assert(byte==(i==0?0x9c:i==1?0:com));
    }
    edge(base); edge(base+1); edge(base+3);
}
int main(void) {
    uint32_t pixels[5]={0};
    tg_off(pixels,4);
    for (int i=0;i<4;i++) assert(pixels[i]==UINT32_MAX);
    assert(!pixels[4]);
    expect(256); expect(34256);
    expect(0x86); expect(0xc8); expect(0x74);
    bias(20,0);
    expect(0x84); expect(0x64); expect(0xde); expect(0x60); expect(0x80);
    assert(count==pos);
    count=pos=0;
    tg_on();
    expect(0xdf); expect(0x63); expect(0x80); expect(0x84); expect(3256);
    expect(0x67); expect(0xc9);
    bias(4,125);
    expect(0x77); expect(0x86); expect(2256);
    expect(0xc1); expect(0x7f); expect(0x87); expect(0xc0);
    expect(0x21); expect(0xe0); expect(1256); expect(0);
    assert(count==pos);
}
