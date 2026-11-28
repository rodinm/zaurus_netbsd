/*
 * fbbench — raw speed of the LCD frame buffer (W100 video memory on the SL-C860)
 * against system RAM: how many MB/s a full 640x480x16 frame can be written,
 * copied and read. Usage: fbbench [rounds]   (default 10; scribbles on the screen)
 */
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <dev/wscons/wsconsio.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static double
now(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return tv.tv_sec + tv.tv_usec / 1e6;
}

static void
report(const char *what, size_t bytes, int rounds, double secs)
{
	printf("%-34s %7.1f MB/s  (%.1f ms per frame)\n", what,
	    bytes * (double)rounds / secs / 1e6, secs * 1000.0 / rounds);
}

int
main(int argc, char **argv)
{
	struct wsdisplay_fbinfo info;
	u_int stride;
	size_t size;
	int fd, rounds = argc > 1 ? atoi(argv[1]) : 10, r;
	uint8_t *fb, *ram, *ram2;
	volatile uint32_t sum = 0;
	double t;

	if ((fd = open("/dev/ttyE0", O_RDWR)) == -1) {
		perror("fbbench: /dev/ttyE0");
		return 1;
	}
	if (ioctl(fd, WSDISPLAYIO_GINFO, &info) == -1 ||
	    ioctl(fd, WSDISPLAYIO_LINEBYTES, &stride) == -1) {
		perror("fbbench: WSDISPLAYIO_GINFO");
		return 1;
	}
	/* mmap needs the dumb frame buffer mode; X has set it already, so it is not reset */
	{
		int mode = WSDISPLAYIO_MODE_DUMBFB;
		(void)ioctl(fd, WSDISPLAYIO_SMODE, &mode);
	}
	size = (size_t)stride * info.height;
	printf("frame buffer %ux%u, %u bits, %u bytes per line, %zu bytes\n",
	    info.width, info.height, info.depth, stride, size);
	fb = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (fb == MAP_FAILED) {
		perror("fbbench: mmap");
		return 1;
	}
	ram = malloc(size);
	ram2 = malloc(size);
	memset(ram, 0x5a, size);
	memset(ram2, 0, size);

	t = now();
	for (r = 0; r < rounds; r++)
		memcpy(ram2, ram, size);
	report("RAM -> RAM memcpy", size, rounds, now() - t);

	t = now();
	for (r = 0; r < rounds; r++)
		memcpy(fb, ram, size);
	report("RAM -> frame buffer memcpy", size, rounds, now() - t);

	t = now();
	for (r = 0; r < rounds; r++)
		memset(fb, r & 1 ? 0x00 : 0xff, size);
	report("frame buffer memset", size, rounds, now() - t);

	t = now();
	for (r = 0; r < rounds; r++) {
		volatile uint32_t *p = (volatile uint32_t *)fb;
		for (size_t i = 0; i < size / 4; i++)
			p[i] = 0x07e007e0u;		/* green: 32-bit stores */
	}
	report("frame buffer 32-bit stores", size, rounds, now() - t);

	t = now();
	for (r = 0; r < rounds; r++) {
		volatile uint16_t *p = (volatile uint16_t *)fb;
		for (size_t i = 0; i < size / 2; i++)
			p[i] = 0x001f;			/* blue: 16-bit stores */
	}
	report("frame buffer 16-bit stores", size, rounds, now() - t);

	t = now();
	for (r = 0; r < rounds && r < 3; r++) {
		const volatile uint32_t *p = (const volatile uint32_t *)fb;
		for (size_t i = 0; i < size / 4; i++)
			sum += p[i];
	}
	report("frame buffer reads", size, r, now() - t);

	memset(fb, 0, size);
	return 0;
}
