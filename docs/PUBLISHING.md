# Выпуск публичной версии

Домашняя сборка (`make`, `images/zaurus_cf.img`, данные из `gamedata/`) остаётся для своего Zaurus.
Для публикации — отдельные сборка, выпуск и репозиторий.

## 1. Образ и проверка
```bash
make public
```
```bash
make test PROFILE=public
```
`make public` каждый раз собирает корень `build/public/rootfs` с нуля: в нём нет ничего из
`gamedata/`, для Doom — Freedoom, часовой пояс UTC.

## 2. Файлы выпуска
```bash
make release VERSION=0.1
```
`scripts/07_release.sh` сначала ищет в публичной сборке данные игр (файлы с тем же содержимым,
что в `gamedata/`, любые `.wad` кроме Freedoom, `.nes` кроме тестового, данные Fallout) и при
находке останавливается. Затем кладёт в `build/release/0.1/`: `zaurus_cf_public-0.1.img.xz`,
ядро C860, исходники (этот репозиторий и upstream-архивы: doomgeneric, SDL, InfoNES, nes,
Fallout CE, nnn), `RELEASE_NOTES.md`, `SHA256SUMS`. С `NETBSD_SOURCES=1` — ещё наборы исходников
NetBSD 10.2, из которых собрана система (~560 МБ).

## 3. Публичный репозиторий
В истории домашнего репозитория остался `doom1.wad`, а в коммитах — имя машины. Поэтому публичный
репозиторий отдельный: `make export` кладёт файлы текущего коммита в `build/public-repo` одним
коммитом поверх прошлых экспортов. Автор публичных коммитов задаётся один раз:
```bash
git -C build/public-repo config user.name "Имя"
```
```bash
git -C build/public-repo config user.email "адрес"
```
```bash
make export
```
Скрипт ничего не отправляет. Первый раз — завести пустой репозиторий на GitHub или Codeberg,
затем:
```bash
git -C build/public-repo remote add origin <адрес репозитория>
```
```bash
git -C build/public-repo push -u origin main
```

## 4. Выпуск на GitHub
Новый Release с тегом `v0.1`, текст — из `RELEASE_NOTES.md`, файлы — из `build/release/0.1/`
(каждый меньше 2 ГБ). Копию стоит положить и на archive.org.

## Перед выпуском
- проверить публичный образ на C860 (хотя бы загрузку, Doom/Freedoom, NES, выключение);
- обновить таблицу «на C860 / в QEMU» в `README.md` и `README.ru.md`;
- `LICENSE`: сейчас «the zaurus_os authors» — при желании поставить своё имя.
