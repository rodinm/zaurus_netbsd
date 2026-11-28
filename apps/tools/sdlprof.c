/*
 * sdlprof.so — LD_PRELOAD profiler for SDL2 games on the SL-C860, where there
 * is no debugger and QEMU says nothing about the speed of the real PXA255.
 * Does nothing unless SDLPROF_OUT names a file. Then it writes there, every
 * 10 s, what went into frames on the screen (SDL window surface updates and
 * renderer presents: calls, time, pixels) and into blits (the 8-bit to
 * 16-bit conversion of palette games); and it samples where the CPU time
 * goes: SIGPROF every 10 ms of the process's CPU time, the interrupted pc
 * and lr appended to SDLPROF_OUT.samples, the loaded objects (address
 * ranges) to SDLPROF_OUT.maps. scripts/lib/sdlprof_report.py turns them into
 * a profile by function with the unstripped programs of the build machine.
 * The signal goes to one thread of the process, in practice mostly the main
 * one: CPU time of other threads (SDL's sound) is not where it shows up, so
 * /usr/libexec/fallout1 also logs the CPU time of each thread.
 */
#include <sys/types.h>
#include <sys/time.h>
#include <sys/ucontext.h>
#include <link.h>
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <SDL.h>

#define NSAMPLES	(1 << 14)	/* ring; written out every 10 s (~1000 then) */

static const char *out;
static uintptr_t samples[NSAMPLES][2];	/* pc, lr */
static volatile unsigned nsamples;
static struct timespec start;

static struct counter {
	const char *name;
	unsigned long calls;
	uint64_t ns;
	uint64_t pixels;
} c_update = { "window surface updates" }, c_present = { "renderer presents" },
  c_blit = { "blits" };

static uint64_t
now_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

static void
count(struct counter *c, uint64_t t0, uint64_t pixels)
{
	c->calls++;
	c->ns += now_ns() - t0;
	c->pixels += pixels;
}

static void *
real(const char *name)
{
	void *f = dlsym(RTLD_NEXT, name);

	if (f == NULL) {
		fprintf(stderr, "sdlprof: no %s\n", name);
		abort();
	}
	return f;
}

int
SDL_UpdateWindowSurfaceRects(SDL_Window *w, const SDL_Rect *rects, int n)
{
	static int (*f)(SDL_Window *, const SDL_Rect *, int);
	uint64_t t0 = now_ns(), px = 0;
	int r, i;

	if (f == NULL)
		f = real("SDL_UpdateWindowSurfaceRects");
	r = f(w, rects, n);
	for (i = 0; i < n; i++)
		px += (uint64_t)rects[i].w * (uint64_t)rects[i].h;
	count(&c_update, t0, px);
	return r;
}

int
SDL_UpdateWindowSurface(SDL_Window *w)
{
	static int (*f)(SDL_Window *);
	uint64_t t0 = now_ns();
	int r, ww, wh;

	if (f == NULL)
		f = real("SDL_UpdateWindowSurface");
	r = f(w);
	SDL_GetWindowSize(w, &ww, &wh);
	count(&c_update, t0, (uint64_t)ww * (uint64_t)wh);
	return r;
}

void
SDL_RenderPresent(SDL_Renderer *rd)
{
	static void (*f)(SDL_Renderer *);
	uint64_t t0 = now_ns();

	if (f == NULL)
		f = real("SDL_RenderPresent");
	f(rd);
	count(&c_present, t0, 0);
}

int
SDL_UpperBlit(SDL_Surface *src, const SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
	static int (*f)(SDL_Surface *, const SDL_Rect *, SDL_Surface *, SDL_Rect *);
	uint64_t t0 = now_ns();
	int r;

	if (f == NULL)
		f = real("SDL_UpperBlit");
	r = f(src, srcrect, dst, dstrect);
	count(&c_blit, t0, dstrect != NULL ? (uint64_t)dstrect->w * (uint64_t)dstrect->h
	    : src != NULL ? (uint64_t)src->w * (uint64_t)src->h : 0);
	return r;
}

static void
on_prof(int sig, siginfo_t *si, void *ctx)
{
	ucontext_t *uc = ctx;
	unsigned i = nsamples;

	(void)sig;
	(void)si;
	samples[i % NSAMPLES][0] = (uintptr_t)uc->uc_mcontext.__gregs[_REG_PC];
	samples[i % NSAMPLES][1] = (uintptr_t)uc->uc_mcontext.__gregs[_REG_LR];
	nsamples = i + 1;
}

static int
map_object(struct dl_phdr_info *info, size_t size, void *arg)
{
	FILE *f = arg;
	int i;

	(void)size;
	for (i = 0; i < info->dlpi_phnum; i++)
		if (info->dlpi_phdr[i].p_type == PT_LOAD)
			fprintf(f, "%#lx %#lx %#lx %s\n", (unsigned long)info->dlpi_addr,
			    (unsigned long)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr),
			    (unsigned long)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr +
			    info->dlpi_phdr[i].p_memsz),
			    info->dlpi_name[0] != '\0' ? info->dlpi_name : "main");
	return 0;
}

/* new samples to .samples, the objects loaded now to .maps */
static void
write_samples(void)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static unsigned done;
	char path[1024];
	unsigned n = nsamples;
	FILE *f;

	pthread_mutex_lock(&lock);
	snprintf(path, sizeof(path), "%s.samples", out);
	if (n - done > NSAMPLES)
		done = n - NSAMPLES;	/* lost: more than the ring holds */
	if (n != done && (f = fopen(path, "a")) != NULL) {
		for (; done != n; done++)
			fprintf(f, "%lx %lx\n", (unsigned long)samples[done % NSAMPLES][0],
			    (unsigned long)samples[done % NSAMPLES][1]);
		fclose(f);
	}
	snprintf(path, sizeof(path), "%s.maps", out);
	if ((f = fopen(path, "w")) != NULL) {
		fprintf(f, "# bias start end object\n");
		dl_iterate_phdr(map_object, f);
		fclose(f);
	}
	pthread_mutex_unlock(&lock);
}

static void
write_counters(FILE *f)
{
	static struct counter last[3];
	struct counter *c[3] = { &c_update, &c_present, &c_blit };
	struct timespec ts;
	int i;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	fprintf(f, "%lds:", (long)(ts.tv_sec - start.tv_sec));
	for (i = 0; i < 3; i++) {
		struct counter d = *c[i];

		if (d.calls == last[i].calls)
			continue;
		fprintf(f, " %s %lu (%lu ms, %lu kpx)", d.name, d.calls - last[i].calls,
		    (unsigned long)((d.ns - last[i].ns) / 1000000u),
		    (unsigned long)((d.pixels - last[i].pixels) / 1000u));
		last[i] = d;
	}
	fprintf(f, "; CPU samples %u\n", nsamples);
	fflush(f);
}

static void *
writer(void *arg)
{
	FILE *f = arg;
	sigset_t prof;

	/* not sampled itself, and its sleep not cut short by SIGPROF */
	sigemptyset(&prof);
	sigaddset(&prof, SIGPROF);
	pthread_sigmask(SIG_BLOCK, &prof, NULL);
	for (;;) {
		sleep(10);
		write_counters(f);
		write_samples();
	}
	return NULL;
}

static void
at_exit(void)
{
	FILE *f = fopen(out, "a");

	if (f != NULL) {
		write_counters(f);
		fprintf(f, "exit\n");
		fclose(f);
	}
	write_samples();
}

__attribute__((constructor)) static void
init(void)
{
	struct sigaction sa;
	struct itimerval it;
	pthread_t t;
	FILE *f;

	out = getenv("SDLPROF_OUT");
	if (out == NULL || *out == '\0' || (f = fopen(out, "a")) == NULL)
		return;
	setvbuf(f, NULL, _IOLBF, 0);
	clock_gettime(CLOCK_MONOTONIC, &start);
	fprintf(f, "sdlprof: every 10 s what went into frames on the screen since the last line\n");
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = on_prof;
	sa.sa_flags = SA_SIGINFO | SA_RESTART;
	sigaction(SIGPROF, &sa, NULL);
	memset(&it, 0, sizeof(it));
	it.it_interval.tv_usec = it.it_value.tv_usec = 10000;
	setitimer(ITIMER_PROF, &it, NULL);
	atexit(at_exit);
	pthread_create(&t, NULL, writer, f);
}
