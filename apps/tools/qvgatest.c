/*
 * qvgatest [seconds] — tries the SL-C860 panel's 320x240 mode (kernel:
 * patches/kernel-w100-qvga.patch). Draws a test picture into the 320x240
 * frame, switches the panel to it for a few seconds (default 5), then back
 * to the 640x480 desktop, which shows again unchanged. Run it in the desktop
 * terminal; Ctrl-C switches back at once. Should the screen stay wrong,
 * switch the Zaurus off and on.
 *
 * The picture: a white frame on the outermost pixels (all four sides must be
 * visible), eight colour bars, a 16x16 checkerboard (every square sharp, no
 * shimmer) and a red diagonal from the top left to the bottom right corner.
 */
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* as in sys/arch/zaurus/dev/w100var.h */
#define W100IO_QVGA		_IOW('W', 0xa0, int)
#define W100_QVGA_OFFSET	0x00100000
#define W			320
#define H			240

static int fd = -1;

static void
back(int sig)
{
	int off = 0;

	if (ioctl(fd, W100IO_QVGA, &off) == -1)
		perror("qvgatest: back to 640x480");
	_exit(sig != 0);
}

static uint16_t
rgb(int r, int g, int b)
{
	return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}

int
main(int argc, char **argv)
{
	static const int bars[8][3] = {
		{ 255, 255, 255 }, { 255, 255, 0 }, { 0, 255, 255 }, { 0, 255, 0 },
		{ 255, 0, 255 }, { 255, 0, 0 }, { 0, 0, 255 }, { 0, 0, 0 },
	};
	int secs = argc > 1 ? atoi(argv[1]) : 5, on = 1, x, y;
	uint16_t *frame, line[W];
	volatile uint32_t *fb;
	struct timeval t0, t1;

	if ((fd = open("/dev/ttyE0", O_RDWR)) == -1) {
		perror("qvgatest: /dev/ttyE0");
		return 1;
	}
	fb = mmap(NULL, W * H * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, W100_QVGA_OFFSET);
	if (fb == MAP_FAILED) {
		perror("qvgatest: mmap (kernel without the 320x240 mode?)");
		return 1;
	}
	if ((frame = malloc(W * H * 2)) == NULL)
		return 1;
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			const int *c = bars[x * 8 / W];
			uint16_t p = y < H / 2 ? rgb(c[0], c[1], c[2]) :
			    ((x / 16 + y / 16) & 1) ? rgb(255, 255, 255) : rgb(0, 0, 0);
			if (x == 0 || y == 0 || x == W - 1 || y == H - 1)
				p = rgb(255, 255, 255);
			if (x == y * (W - 1) / (H - 1))
				p = rgb(255, 0, 0);
			frame[y * W + x] = p;
		}
	/* into the W100 as 32-bit stores, the way the games will */
	gettimeofday(&t0, NULL);
	for (y = 0; y < H; y++) {
		for (x = 0; x < W; x++)
			line[x] = frame[y * W + x];
		for (x = 0; x < W / 2; x++)
			fb[y * W / 2 + x] = ((uint32_t *)line)[x];
	}
	gettimeofday(&t1, NULL);
	printf("qvgatest: 320x240 frame written in %ld ms\n",
	    (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_usec - t0.tv_usec) / 1000));

	signal(SIGINT, back);
	signal(SIGTERM, back);
	signal(SIGHUP, back);
	if (ioctl(fd, W100IO_QVGA, &on) == -1) {
		perror("qvgatest: switching to 320x240 (not an SL-C860?)");
		return 1;
	}
	printf("qvgatest: 320x240 for %d s (the kernel log has the 640x480 registers)\n", secs);
	sleep(secs > 0 ? (unsigned)secs : 5);
	back(0);
	return 0;
}
