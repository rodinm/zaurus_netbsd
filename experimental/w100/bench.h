/* Fixed offscreen RGB565 test. No addresses or dimensions from userspace. */
#ifndef W100_BENCH_H
#define W100_BENCH_H
#define WB_OFFSET 0x100000U
#define WB_SECOND 0x126000U
#define WB_QUERY 2U
#define W100IO_FLIP _IOW('W',0xa3,uint32_t)
#define WB_PITCH 320
#define WB_LINES 240
#define WB_X 8
#define WB_Y 168
#define WB_SOURCE(n) (8 + (n) * 80)
#define WB_W 304
#define WB_H 64
#define WB_COLOR(n) ((n) ? 0x07e0U : 0xf81fU)
enum { WB_PROBE, WB_FILL, WB_COPY };
struct wb_cmd {
    uint32_t op, pattern;
    uint32_t chip, memory, status, pitch;
};
#define W100IO_BENCH _IOWR('W', 0xa1, struct wb_cmd)
/* RGB565 pixel coordinates. No user-provided addresses or pitches. */
enum { WB_SCRATCH, WB_SCREEN };
enum { WB_HW, WB_CPU };
struct wb_rect {
    uint32_t op, surface, sx, sy, dx, dy, w, h, color, backend;
};
#define W100IO_RECT _IOWR('W', 0xa2, struct wb_rect)
#endif
