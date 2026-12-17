# Publishing a Public Release

The home build (`make`, `images/zaurus_cf.img`, game data from `gamedata/`) stays for
your own Zaurus. Publishing uses a separate build, release directory, and git repository.

## 1. Build and Test the Public Image
```bash
make public
```
```bash
make test PROFILE=public
```
`make public` builds `build/public/rootfs` from scratch every time: nothing from
`gamedata/` is included, Doom uses Freedoom, and the time zone is UTC.

## 2. Release Artifacts
```bash
make release VERSION=0.1
```
`scripts/07_release.sh` first scans the public build for any game data (matching files
from `gamedata/`, any `.wad` other than Freedoom, any `.nes` other than the test ROM,
or Fallout data) and aborts if anything is found. It then writes to `build/release/0.1/`:
- `reTTYx-Z860-0.1.img.xz`
- `netbsd-ZAURUS_C860-0.1.gz` (C860 kernel)
- `reTTYx-Z860-0.1-sources.tar.gz` (this repository + upstream tarballs: doomgeneric, SDL,
  InfoNES, nes, Fallout CE, nnn)
- `RELEASE_NOTES.md`, `SHA256SUMS`

With `NETBSD_SOURCES=1`, it also includes the NetBSD 10.2 source sets (~560 MB).

## 3. Public Git Repository
The home repository history contains `doom1.wad` and local machine details, so the
public repository is separate: `make export` exports the current `HEAD` tree into
`build/public-repo` as a single clean commit. Configure the author once:
```bash
git -C build/public-repo config user.name "Name"
```
```bash
git -C build/public-repo config user.email "email@example.com"
```
```bash
make export
```
The script does not push automatically. On the first run, create an empty repository on
GitHub or Codeberg, then:
```bash
git -C build/public-repo remote add origin <repo-url>
```
```bash
git -C build/public-repo push -u origin main
```

## 4. GitHub Release
Create a new Release with tag `v0.1`, paste `RELEASE_NOTES.md` as the description, and
attach the files from `build/release/0.1/` (each under 2 GB). Consider mirroring to
archive.org as well.

## Pre-Release Checklist
- Test the public image on a real C860 (at least boot, Doom/Freedoom, NES, power off).
- Update the "On a real SL-C860 / In QEMU" table in `README.md` and `README.ru.md`.
- Check `LICENSE` (currently credited to "the zaurus_os authors").

## Telegram · @textdumptxt

The GitHub Actions workflow **Telegram release news** announces published
stable releases in @textdumptxt. Drafts, prereleases, edits, pushes and reruns
do not post. Publish from the GitHub UI or an authenticated maintainer CLI.
A release created by a workflow with its default GITHUB_TOKEN does not trigger
another workflow.

Create a bot with @BotFather, give it permission to post in the channel and
save its token as the repository Actions secret `TELEGRAM_BOT_TOKEN`.
Run **Telegram release news → Run workflow** on main to verify access without
posting. No token belongs in source files or release notes.

Include a short Russian summary in the release notes, for example

    <!-- telegram: В меню появились управление сеансом и график заряда. -->

Keep the summary under 280 characters. Otherwise the release title or the
first two bullet points supply the text. The workflow adds the tag and link.

Attach one or two screenshots named `telegram-1.png` and `telegram-2.png`
to the release draft before publishing. JPEG also works. Without attachments
or if Telegram rejects the images, the workflow posts text only. On timeout
check the channel manually. Reruns skip delivery to avoid duplicates.

The [Desktop 3.2 preview](PREVIEW-Z860.md) includes sample copy and two
QEMU screenshots. Use them only for a release that includes these features.
