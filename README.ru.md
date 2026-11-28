# zaurus_os — NetBSD 10.2 для Sharp Zaurus SL-C860

[English version](README.md)

Образ CompactFlash-карты, который делает из **Sharp Zaurus SL-C860** (2002–2003: Intel PXA255
400 МГц, 64 МБ, экран 640×480 на ATI Imageon W100) маленький карманный компьютер на NetBSD 10.2.
Загружается из штатной прошивки Sharp без перепрошивки, показывает свой рабочий стол под стилус
и клавиатуру: игры, файлы, терминал, музыка.

- NetBSD 10.2 (earmv5), ядро из исходников с правками для клавиатуры, кнопки питания, батареи,
  режимов экрана и звука C860
- рабочий стол `pda_home` (X11): шесть карточек, клавиатура и стилус, портретный вид в планшете
- игры: Doom (doomgeneric; в публичном образе — Freedoom), NES (InfoNES, вывод прямо в видеопамять
  W100), Fallout 1 (Fallout CE; данные игры — свои)
- плеер MP3/WAV, «Настройки» (время, пояс, яркость, сроки бездействия), батарея и зарядка, журналы
  каждой загрузки на FAT-разделе карты
- обновления без перезаписи карты (`inbox/update/` на FAT)
- собирается на Mac из релизных исходников NetBSD, проверяется в QEMU (`-M spitz`)

## Скриншоты

| Рабочий стол (`pda_home`) | Каталог игр (`pda_games`) |
|---|---|
| ![Рабочий стол](docs/screenshots/desktop.png) | ![Каталог игр](docs/screenshots/games.png) |
| **NES (`InfoNES`)** | **Doom (`doomgeneric`)** |
| ![NES](docs/screenshots/nes.png) | ![Doom](docs/screenshots/doom.png) |
| **Fallout 1 (`Fallout CE`)** | **Файлы (`nnn`)** |
| ![Fallout 1](docs/screenshots/fallout.png) | ![Файлы](docs/screenshots/files.png) |

## Состояние

Любительский проект: работает на C860 автора. Многое сначала написано и проверено в QEMU, а он
изображает другой Zaurus (SL-C3000: PXA270, другие экран и клавиатура).

| | На настоящем SL-C860 | В QEMU |
|---|---|---|
| Загрузка из прошивки Sharp (zboot, пакеты `.ipk`) | работает, ~26 с от ядра до рабочего стола | — (QEMU грузит ядро сам) |
| Клавиатура, стилус, Fn — громкость и яркость, кнопка питания (коротко) | работает | работает |
| Doom | работает, ~38 кадров/с в `-timedemo` | работает |
| NES (InfoNES) | работает, полная скорость (50/60 кадров/с) | работает |
| Fallout 1 | запускается, медленно (64 МБ — своп) | работает |
| Плеер, «Настройки», батарея и зарядка | написано, на устройстве ещё не проверено | работает |
| Выключение через загрузчик Sharp, планшет | написано, на устройстве ещё не проверено | работает (имитация) |
| Сон и пробуждение | **нет**: сна PXA255 с пробуждением пока нет | — |
| Зависание в «Настройках» при быстрой смене часа | было один раз на устройстве, причина не найдена | не повторилось |

План и все принятые решения — [docs/ROADMAP.md](docs/ROADMAP.md).

## Готовый образ

В выпусках лежат `zaurus_cf_public-<версия>.img.xz`, ядро C860 и исходники.
Образ пишется на CF-карту от 2 ГБ (при первой загрузке он растягивается на всю карту):

```bash
xz -dc zaurus_cf_public-<версия>.img.xz | sudo dd of=/dev/rdiskN bs=1m
```

Сначала найдите нужный `N` в `diskutil list`: `dd` перезаписывает весь диск. Запуск из прошивки
Sharp — [docs/HARDWARE_BOOT.md](docs/HARDWARE_BOOT.md): установить `netbsd-boot` из
`Documents/Install_Files` на карте или в терминале Sharp `insmod -f zbsdmod.o` и `./zboot`.
Руководство — [docs/GUIDE.md](docs/GUIDE.md).

Свои данные игр — в `inbox/` на FAT-разделе карты (читается на любом компьютере): `doom1.wad`,
`*.nes`, а `master.dat`, `critter.dat` и `data/` Fallout — в `inbox/fallout1/`. NetBSD разберёт их
при следующей загрузке.

## Как сделать из публичного образа полноценный

В публичном образе нет коммерческих данных игр (для Doom используется Freedoom, для NES — один
тестовый ROM) и выставлен часовой пояс UTC. Превратить его в полноценный можно двумя способами:

1. **Без пересборки (через FAT-раздел `ZAURUS` записанной карты):**
   Подключите CF-карту к компьютеру и скопируйте файлы на FAT-раздел:
   - **Doom:** положите `doom1.wad` (или другой IWAD) в `inbox/` — при следующей загрузке система
     перенесёт его в `/games/doom/`.
   - **NES:** положите файлы `*.nes` в `inbox/` — они перенесутся в `/games/roms/`.
   - **Fallout 1:** положите `master.dat`, `critter.dat` и папку `data/` в `inbox/fallout1/` —
     система перенесёт их в `/games/fallout1/` и автоматически применит конфиги под Zaurus
     (`FALLOUT.CFG`, `F1_RES.INI`).
   - **Музыка:** положите `.mp3` или `.wav` в папку `music/` на FAT-разделе — карточка плеера (4)
     играет их оттуда напрямую.
   - **Сохранения:** при переносе с другой карты положите `saves.tgz` в `inbox/`.
   - **Часовой пояс и настройки:** откройте карточку **Settings** (5) на рабочем столе и задайте
     часовой пояс, время, яркость и тайм-ауты бездействия.

2. **Сборка собственного образа с нуля (`make` вместо `make public`):**
   Положите свои файлы в `gamedata/` (`gamedata/doom/doom1.wad`, `gamedata/nes/*.nes` или `*.zip`,
   `gamedata/fallout1/{master.dat,critter.dat,data/}`) и запустите `make` — соберётся образ
   `images/zaurus_cf.img` со всеми играми сразу.

## Сборка

Нужны macOS, Xcode Command Line Tools, Homebrew-пакеты для QEMU и **том, различающий регистр букв**
(исходники NetBSD на обычном томе macOS не собираются), вне iCloud:

```bash
brew install ninja pkg-config pixman glib
```

```bash
hdiutil create -size 40g -type SPARSEBUNDLE -fs "Case-sensitive APFS" -volname zaurus ~/zaurus.sparsebundle
```

```bash
hdiutil attach ~/zaurus.sparsebundle
```

Проект — в `/Volumes/zaurus/zaurus_os`. Дальше:

```bash
make
```

```bash
make test
```

```bash
make run
```

`make` скачивает QEMU 8.2.2, сеты и исходники NetBSD 10.2, собирает тулчейн, sysroot, ядра и образ
`images/zaurus_cf.img`. Первый раз — около часа, дальше — минуты: каждый шаг пропускает сделанное.

Сборок две, система одна:

| | `make` / `make image` (домашняя) | `make public` (для публикации) |
|---|---|---|
| Образ | `images/zaurus_cf.img` | `images/zaurus_cf_public.img` |
| Данные игр | из `gamedata/` (не в git): ROM NES, Fallout, `doom1.wad` | нет; для Doom — Freedoom |
| Часовой пояс | Europe/Moscow | UTC |
| Корень | `build/rootfs` (копится между сборками) | `build/public/rootfs` (каждый раз заново) |

Тесты и QEMU для публичного образа — `make test PROFILE=public`, `make run PROFILE=public`.
`make release` собирает публичный образ и кладёт файлы выпуска в `build/release/<дата>/`: сжатый
образ, ядро, исходники, `SHA256SUMS`; сначала проверяет, что в публичной сборке нет ни одного
файла из `gamedata/`. `make export` переносит файлы из git в
отдельный публичный репозиторий `build/public-repo` (без истории домашнего).

## Как устроен образ

| Раздел карты | Содержимое |
|---|---|
| MBR 0, FAT16 «ZAURUS» (64 МБ) | `zboot`, `zbsdmod.o`, запасное ядро, пакеты `.ipk`, `logs/` (журналы загрузок), `inbox/` (файлы с компьютера), `music/` |
| MBR 1, NetBSD | `wd0a` — весь раздел: корень с ядром `/netbsd` (с начала раздела — там его ищет zboot), растягивается на всю карту при первой загрузке; swap — файл `/swap` 128 МБ |

Ядра собираются из `config/`: `ZAURUS_C860` — для устройства, `ZAURUS_QEMU` — для `qemu -M spitz`
(эмулятор изображает SL-C3000, поэтому ядро C860 в нём не запускается).

## Структура

```
apps/          свои программы: pda_home, каталог игр, «Настройки», NES, плеер, бэкенд Doom
config/        конфиги ядер ZAURUS_C860, ZAURUS_QEMU
docs/          руководство, загрузка на устройстве, план, питание, README для FAT
patches/       правки NetBSD, QEMU, SDL, InfoNES и Fallout CE (применяются сборкой)
scripts/       шаги сборки (00–07), кросс-компиляторы, диагностика (diag_*)
tests/         тесты в QEMU: проверка образа, загрузка по serial, рабочий стол по скриншотам
third_party/   upstream-код, скачивается сборкой (не в git)
gamedata/      свои данные игр для домашней сборки (не в git)
```

## Как сделан

Проект написан вместе с Claude (модель Anthropic) в Claude Code: это видно по коммитам
(`Co-Authored-By`), а `CLAUDE.md` — заметки, по которым работает модель. Каждую сборку владелец
устройства проверял на настоящем Zaurus. Правила NetBSD не принимают такой код без одобрения
core, поэтому правки из `patches/` выложены как есть, а не предложены в NetBSD; какие ошибки они
исправляют — в `patches/README.md`.

## Документы
- [docs/GUIDE.md](docs/GUIDE.md) — руководство пользователя ([по-английски](docs/GUIDE.en.md))
- [docs/HARDWARE_BOOT.md](docs/HARDWARE_BOOT.md) — запись карты, загрузка, чек-лист, логи
- [docs/ROADMAP.md](docs/ROADMAP.md) — этапы и принятые решения
- [docs/POWER.md](docs/POWER.md) — питание, сон и выключение
- [patches/README.md](patches/README.md) — зачем каждая правка исходников
- [docs/PUBLISHING.md](docs/PUBLISHING.md) — как выпустить публичную версию
- [LICENSE](LICENSE), [THIRD_PARTY.md](THIRD_PARTY.md) — лицензии
