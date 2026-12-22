# reTTYx Z860 — NetBSD 10.2 image for the Sharp Zaurus SL-C860.
# Every step is a script in scripts/; each one skips work that is already done.
#
#   make            everything: QEMU, sources, sets, toolchain, sysroot, kernels, image
#   make image TRIAL_BUILD=1    validate a disposable image, keep existing CF image
#   make public     the image for publishing: no gamedata/, Freedoom, UTC
#                   -> images/zaurus_cf_public.img (the home image stays as it is)
#   make release    public image + kernel + sources -> build/release/<date>/ (VERSION=)
#   make export     the tracked tree into a public git repository (build/public-repo)
#   make test       all QEMU tests (3 tiers + unittest suite); PROFILE=public: of
#                   the public image
#   make run        boot the image in a QEMU window (serial console in this terminal)
#   make diag       headless boot with screenshots -> build/diag/

.PHONY: all qemu fetch src tools sysroot libs kernels image public release export test run diag clean

all: image

qemu:
	./scripts/00_setup_qemu.sh

fetch:
	./scripts/01_fetch_netbsd.sh

src:
	./scripts/01_fetch_src.sh

tools: src
	./scripts/04_build_tools.sh

sysroot: fetch
	./scripts/04_make_sysroot.sh

libs: tools sysroot
	./scripts/04_build_libs.sh

kernels: tools
	./scripts/04_build_kernel.sh

image: qemu fetch sysroot libs kernels
	./scripts/02_create_image.sh

.PHONY: kernels-public
kernels-public: kernels
	W21=yes bash scripts/build_str.sh C860_W100
	W33=yes bash scripts/build_str.sh C860_W100

public: qemu fetch sysroot libs kernels-public
	PROFILE=public ./scripts/02_create_image.sh

release: public
	./scripts/07_release.sh

export:
	./scripts/07_export_public.sh

test:
	ZAURUS_PROFILE=$(PROFILE) python3 tests/deep_test_runner.py --all
	ZAURUS_PROFILE=$(PROFILE) ./scripts/05_test_boot.sh

run:
	./scripts/03_run_qemu.sh

diag:
	./scripts/diag_boot.sh

# Build outputs only; downloads, sources, the toolchain and QEMU stay.
clean:
	rm -rf build/rootfs build/obj/apps build/obj/doom build/fat build/diag build/kernels build/.extracted_*
	rm -rf build/public build/release
	rm -f images/zaurus_cf.img images/zaurus_cf_public.img

.PHONY: test-stability
test-stability:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.stability

.PHONY: test-desktop31
test-desktop31:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.desktop31

.PHONY: test-policy test-transfers
test-policy:
	mkdir -p build
	$(CC) -Wall -Wextra -Werror -o build/test-policy tests/idle_policy.c
	build/test-policy
	$(CC) -Wall -Wextra -Werror -o build/test-battery tests/battery_display.c
	build/test-battery
	mkdir -p build/cf-mock/sys
	touch build/cf-mock/sys/atomic.h
	$(CC) -Wall -Wextra -Werror -Ibuild/cf-mock -o build/test-cf-tail tests/cf_tail.c
	build/test-cf-tail
	mkdir -p build/cf-mock/dev/ata
	touch build/cf-mock/sys/timevar.h build/cf-mock/dev/ata/wdvar.h build/cf-mock/dev/ata/atareg.h
	$(CC) -Wall -Wextra -Werror -Ibuild/cf-mock -o build/test-cf-resume tests/cf_resume.c
	build/test-cf-resume
	$(CC) -Wall -Wextra -Werror -DWLAB=32 -Ibuild/cf-mock -o build/test-w32-resume tests/cf_resume.c
	build/test-w32-resume
	$(CC) -Wall -Wextra -Werror -o build/test-sleep-probe tests/sleep_probe.c
	build/test-sleep-probe
	$(CC) -Wall -Wextra -Werror -DTEST_W31 -o build/test-w31 tests/sleep_probe.c
	build/test-w31
	$(CC) -Wall -Wextra -Werror -DTEST_W32 -o build/test-w32 tests/sleep_probe.c
	build/test-w32
	$(CC) -Wall -Wextra -Werror -o build/test-panel-sleep tests/panel_sleep.c
	build/test-panel-sleep
	$(CC) -Wall -Wextra -Werror -o build/test-panel-stage tests/panel_stage.c
	build/test-panel-stage
	$(CC) -Wall -Wextra -Werror -o build/test-lab-plan tests/lab_plan.c
	build/test-lab-plan
	$(CC) -Wall -Wextra -Werror -o build/test-cold-sleep tests/cold_sleep.c
	build/test-cold-sleep
	$(CC) -Wall -Wextra -Werror -o build/test-reset-sleep tests/reset_sleep.c
	build/test-reset-sleep

test-transfers:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.transfers

.PHONY: test-power
test-power:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.power

.PHONY: power-audit
power-audit:
	python3 tests/power_audit.py

# Opt-in only. Requires prepared NetBSD sources and cross tools.
.PHONY: kernels-str test-str
kernels-str:
	./scripts/build_str.sh

test-str:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.str

.PHONY: test-auto-sleep
test-auto-sleep: test-policy
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.auto_sleep

.PHONY: test-str-regression
test-str-regression:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.str_regression

.PHONY: test-personal
test-personal:
	mkdir -p build
	$(CC) -Wall -Wextra -Werror -o build/test-personal tests/personal_store.c -lsqlite3
	build/test-personal
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.personal

.PHONY: test-media
test-media:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.media

.PHONY: test-pocket
test-pocket:
	python3 scripts/package_pocket.py
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.pocket

.PHONY: test-str-gui
test-str-gui:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.str_gui

.PHONY: w100 test-w100
w100:
	./scripts/build_w100.sh

test-w100:
	mkdir -p build/w100
	$(CC) -Wall -Werror -O2 tests/w100_engine.c -o build/w100/test
	build/w100/test
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.w100_qemu

.PHONY: w100-x11 test-w100-x11
w100-x11:
	./scripts/build_w100_x11.sh

test-w100-x11: w100-x11
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.w100_x11

.PHONY: w100-sdl test-w100-sdl
w100-sdl:
	W100_SDL_TRIAL=1 ./scripts/04_build_libs.sh sdl2
	W100_SDL_TRIAL=1 ./scripts/04_build_libs.sh sdl12
	./scripts/cross-cc.sh -Wall -Werror -Iexperimental/w100 -O2 tests/w100_sdl.c -o build/w100/sdl-model -lX11

test-w100-sdl: w100-sdl
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.w100_sdl

.PHONY: test-w100-pages
test-w100-pages:
	mkdir -p build/w100
	$(CC) -Wall -Werror -O2 tests/w100_pages.c -o build/w100/pages-host
	build/w100/pages-host
	./scripts/cross-cc.sh -Wall -Werror -O2 tests/w100_pages.c -o build/w100/pages-arm
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.w100_pages

.PHONY: test-game-video
test-game-video:
	mkdir -p build/w100/games-test
	$(CC) -O2 -Wall -Werror tests/game_video.c -o build/w100/gv-test
	build/w100/gv-test
	$(CC) -O2 -Wall -Werror tests/w100_flip.c -o build/w100/flip-test
	build/w100/flip-test
	./scripts/cross-cc.sh -O2 -Wall -Werror tests/game_video.c -o build/w100/games-test/model
	./scripts/cross-cc.sh -O2 apps/pda/pda_games.c -o build/w100/games-test/pda_games -lX11
	ROOTFS_DIR="$(CURDIR)/build/w100/games-test" ./scripts/build_doom.sh
	ROOTFS_DIR="$(CURDIR)/build/w100/games-test" ./scripts/build_infones.sh
	ROOTFS_DIR="$(CURDIR)/build/w100/games-test" ./scripts/build_nes.sh
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.game_video

.PHONY: test-w100-fallout
test-w100-fallout: w100-sdl
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.w100_fallout

.PHONY: test-power-lab
test-power-lab: test-policy
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.power_lab

.PHONY: test-power-scan
test-power-scan: test-policy
	LAB_SCAN=1 ZAURUS_PROFILE=$(PROFILE) python3 -m tests.power_lab

.PHONY: desktop32 test-desktop32
desktop32:
	scripts/build_desktop32.sh

test-desktop32:
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.desktop32

.PHONY: test-sleep-shutdown
test-sleep-shutdown: test-policy
	ZAURUS_PROFILE=$(PROFILE) python3 -m tests.sleep_shutdown
