# reTTYx Z860 — NetBSD 10.2 для Sharp Zaurus SL-C860

Общение с пользователем — на русском.

## Media Center и Library 2.0 · 15.12.2026

4 открывает Media, L и кнопка Books открывают библиотеку. Ctrl+Tab
показывает запущенные окна. Памятка docs/Start.txt на FAT в Books.
Для проверки после сборки запустить python3 -m tests.media images/zaurus_cf.img.
Проверить на железе память, переключение, звук, SD и скорость видео.

## Pen и Library · 14.12.2026

D открывает блокнот, L — библиотеку. Тетради и закладки в /var/db.
Книги в Books на FAT/SD. Конвертер scripts/prepare_book.py.
Проверка через python3 -m tests.sketch с путём к домашнему образу.

## Desktop 2.0 и Personal · 14.12.2026

Ветка codex/c860-stability. P открывает Personal, Ctrl+Tab показывает окна.
База /var/db/pda-personal.sqlite, настройки /var/db/pda-desktop.
Проверка через make test-personal PROFILE=public после сборки образа.
На C860 проверить память, стилус и сигнал часов. См. docs/ROADMAP.md.

## Цель
Дистрибутив NetBSD 10.2 (earmv5) для SL-C860 (Boxer): PXA255 400 МГц, 64 МБ RAM,
640×480 ATI Imageon 100 (`w100lcd`), клавиатура corgi (`zkbd`), тачскрин `ztp`,
кодек **WM8731** (не WM8750 — `zaudio` различает по `ZAURUS_ISC860`), корень на CF 2 ГБ (`wd0`).
Окружение: X11 wsfb + ctwm + своя панель `pda_home`, Doom (doomgeneric), NES, аудиоплеер.
Тестирование — QEMU 8.2.2 (`tools/qemu-8.2.2/build/qemu-system-arm`, `-M spitz`).

## Энергосбережение (14.12.2026)

- При закрытой крышке каталог ставит на паузу только свою группу процессов
  игры. Музыка работает. Автовыключение и защита аккумулятора остаются.
- B на рабочем столе показывает `pda-power`, R открывает сохранённое приложение.
  `exchange_stop` сохраняет сеанс и переносит статистику с tmpfs на FAT.
- `make power-audit` проверяет символы ядра C860. `make test-power PROFILE=public`
  проверяет имитацию крышки, паузу NES и восстановление после перезапуска X.
  В штатных ядрах сон, смена частоты и гибернация не включены.
- Отдельные экспериментальные ядра STR собираются через `make kernels-str`.
  `make test-str PROFILE=public` проверяет 30 переходов CP14 в spitz,
  `make test-str-regression PROFILE=public` проверяет PSPR и запускает
  тесты после пробуждения. На C860 не проверено. См. docs/STR.md.


## Рабочий стол (14.12.2026)

- Общие элементы интерфейса в `apps/pda/ui.h`. Карточка Files запускает
  `pda_files`, M открывает nnn в текущей папке. Клавиша T на рабочем столе
  меняет размер шрифта терминала, просмотра файлов, nnn и Music.
- `pda-term` запускает xterm, для интерактивной оболочки использует tmux и ksh.
  Для вкладок нужны дополнительные пары PTY. В образе без ptyfs используется
  `MAKEDEV pty0`, на старых картах недостающие пары создаёт `pda-term`.
- Проверка в QEMU через `make test PROFILE=public`. Стилус, клавиатуру
  и поворот экрана нужно проверить на C860.

## Проверка кандидата (13.12.2026)

- Новый план и перечень аппаратных проверок — `docs/ROADMAP.md`.
- `make test-policy`, `make test-power PROFILE=public`, `make test-transfers PROFILE=public`,
  `make test-stability`. Отчёты в `build/test_reports/<профиль>/run-*/`.
- `pda-sd` импортирует игры, архивирует и восстанавливает сохранения, включая Fallout.
  В QEMU проверяется FAT на vnd. Проверка разъёма SD, зарядки и повторного включения
  требует C860. Battery Eco ограничивает время подсветки. Полноценного сна пока нет.

## Структура
- `Makefile` — `make` (всё), `make test`, `make run`, `make diag`; шаги — `scripts/00..05_*.sh`.
- Две сборки одной системы (`PROFILE` в `scripts/02_create_image.sh`): **домашняя** (`make`) — образ
  `images/zaurus_cf.img` из `build/rootfs` с данными из `gamedata/` (ROM, Fallout, `doom1.wad`),
  Москва; **публичная** (`make public`) — `images/zaurus_cf_public.img` из `build/public/rootfs`
  (каждый раз с нуля), без `gamedata/`, Doom на Freedoom, UTC. Тесты/QEMU публичной —
  `make test PROFILE=public` (`tests/profile.py`), `make run PROFILE=public`. Выпуск — `make release`
  (`scripts/07_release.sh` → `build/release/<дата>/`, сначала проверка, что в публичной сборке нет
  файлов из `gamedata/`), публичный репозиторий без домашней истории — `make export`
  (`scripts/07_export_public.sh` → `build/public-repo`, ничего не пушит). Лицензия — `LICENSE`
  (BSD-2-Clause), чужие компоненты — `THIRD_PARTY.md`; README на английском, `README.ru.md` — по-русски.
- `config/ZAURUS_C860`, `config/ZAURUS_QEMU` — конфиги ядер; `scripts/04_build_kernel.sh` → `build/kernels/netbsd-*`.
- `scripts/04_build_libs.sh` — SDL 1.2/SDL2 для игр (`make libs`).
- `scripts/04_build_tools.sh` — полный тулчейн NetBSD в `build/tools`; `scripts/04_make_sysroot.sh` + `scripts/cross-cc.sh` — сборка своих программ.
- `patches/` — правки исходников NetBSD (`patches/*.patch`) и QEMU (`patches/qemu/`), применяются автоматически.
- `scripts/diag_boot.sh` — headless-диагностика загрузки: лог serial + screendump каждые N с → `build/diag/`.
- `scripts/diag_cocoa.sh` — то же в окне cocoa; `scripts/diag_ddb.py` — вход в DDB по BREAK через сокет консоли.
- `src/` — исходники NetBSD 10.2 из релизных архивов (`scripts/01_fetch_src.sh`), не git; свои программы — в `apps/{pda,nes,player,doom}`.
- `gamedata/` (не в git) — данные игр владельца: `nes/`, `fallout1/`, `doom/doom1.wad` (раньше лежал в `apps/doom`).
- `build/tools` — тулчейн build.sh, `build/sysroot` — заголовки и библиотеки из сетов; `build/rootfs` — распакованные сеты; `images/zaurus_cf.img` — образ 1900 МБ.
- `tests/` — 3-уровневые тесты (preflight ELF / serial boot / GUI screendump).

## Текущий статус (24.10.2026)
- Образ собирается из исходников: ядра `ZAURUS_C860` и `ZAURUS_QEMU` из конфигов (с символами DDB),
  свои программы — кросс-gcc NetBSD + sysroot. Бинарный патч ядра и самодельный crt0 убраны.
- В QEMU: загрузка до shell ~12 с, рабочий стол pda_home на экране; все тесты (`deep_test_runner.py --all`,
  `05_test_boot.sh`) проходят.
- QEMU-ядро одно: консоль на последовательном порту, рабочий стол запускает `/etc/rc.d/pdagui`
  (не зависит от консоли; на C860 консоль на экране). Нужен `wscons=YES` и `screen 0` в wscons.conf.
- **Зависания загрузки после `uhub0`** — баг QEMU: запись любого OSMR перепланировала все match-таймеры
  PXA, и основной тик откладывался на ~19 мин. Исправлено патчем `patches/qemu/` (было ~1/3 загрузок,
  стало ~1/12). Второй путь — в ядре NetBSD: после опоздавшего тика `sa11x0_ost.c` ставил следующее
  срабатывание на «сейчас + 3 мкс» без проверки, и под QEMU оно оказывалось позади счётчика — часы
  гостя вставали на ~22 мин («зависание через минуту», игры висели в `nanosleep`). Исправлено патчем
  `patches/kernel-saost-rearm-missed-match.patch`. Перезапуск при зависании в тестах оставлен.
- Образ (этап 2) размечен для zboot: MBR + FAT16 + NetBSD; при первой загрузке растягивается
  на всю карту (`resize_disklabel`/`resize_root`) и включает WAPBL (`/etc/rc.d/zaurus_firstboot`).
  Логи каждой загрузки и `inbox/` — на FAT (`/etc/rc.d/exchange`, монтируется в `/exchange`).
- В QEMU после перезагрузки `kloader` грузит `/netbsd` (ядро C860) и виснет — это ожидаемо;
  тест растягивания делается в две загрузки.
- SDL (этап 3): SDL 1.2.15 (wscons/X11) и SDL2 2.30.9 (X11) в `/usr/pkg`, самопроверки
  `sdl2-selftest`/`sdl12-selftest` проходят в QEMU. В X-сессии `SDL_VIDEODRIVER=x11` обязателен.
  QEMU нужен звуковой бэкенд `wav` (с `none` гостевой звук блокируется) — уже в тестах и скриптах.
- Отладочные программы в QEMU без пересборки образа: `scripts/dev_put_fat.sh` (FAT копии образа,
  монтируется noexec — копировать в /tmp).
- Ядро `ZAURUS_C860` собрано, но на железе не проверено (QEMU его не запускает).
- 26.10.2026: обновление без перезаписи карты (`inbox/update/`, откат `inbox/rollback`), быстрая загрузка
  (30 сценариев `rc.d` из 137 — `scripts/lib/trim_rcd.py`, X без GLX, кеш `xkbcomp`, автозагрузка из
  `rc5.d`, отметки времени в `rc.txt`/`boottime.txt`), прямой вывод SDL (`patches/sdl`), звук Doom,
  `DOOM_SCALE=full`. В QEMU проверено, на C860 — ещё нет.
- 26.10.2026 (вечер): ядро C860 — Fn+1/Fn+2 громкость и Fn+3/Fn+4 яркость в `zkbd` (работают в X и играх),
  кнопка питания (коротко — экран, 1 с — выключение через `powerd`), батарея/сеть в `zapm` (только показ,
  зарядкой не управляет), петля — `sysctl hw.zkbd.hinge`; режим 320×240 панели (`W100IO_QVGA`, проверка —
  `qvgatest`). Рабочий стол 3×2 с «Files» (nnn) и «Status»; «Избранное»/«Недавние» в каталоге.
  Патчи `patches/kernel-w100-qvga.patch`, `patches/kernel-zaurus-c860-keys-power-battery.patch`; на C860 не проверено.
- 27.10.2026: на C860 проверены клавиши, кнопка питания, «Status», `qvgatest`, MK2 (в бою чёрная часть
  сцены — бит 5 `$D000` у маппера 90, отложено). Загрузка 42 с от ядра; ускорение — вход без `login`
  (`/usr/libexec/pdalogin`, gettytab `lo`), заглушки порядка в `rc.d` (`trim_rcd.py` `STUB`), `syslogd`
  после рабочего стола, `exchange` без `fsck_msdos` на пути загрузки. Зарядка C860 в `zapm` (`hw.zapm`),
  выключение при пустой батарее (`pda_idle`). В QEMU проверено, на C860 — ещё нет.
- Fallout (этап 5): fallout1-ce (`scripts/build_fallout1.sh`, `patches/fallout1/`), данные пользователя —
  `gamedata/fallout1/` (не в git) → `/games/fallout1`. В QEMU: ролики без артефактов (ошибка `getOffset`
  в декодере MVE), главное меню, новая игра до первой карты; вывод в 16-битную поверхность окна без
  рендерера SDL. 28.10 на C860 (карта перезаписана): тормоза, стилус как тачпад, плохой звук →
  чтение данных без блокировок stdio (CPU игры в 6 раз меньше), стилус — точка касания, Menu =
  правая кнопка, звук смешивается в целых числах (движок отдавал SDL каждый сэмпл с плавающей
  точкой); запуск через `/usr/libexec/fallout1` с журналом и профилем (`apps/tools/sdlprof.c` →
  `logs/<загрузка>/fallout*.txt`, разбор — `scripts/lib/sdlprof_report.py`). **Не давать потокам
  приоритет реального времени**: звуковой поток SDL с ним повесил C860 намертво.
- Планшет (28.10.2026): положение экрана — `sysctl hw.zkbd.position` (0 открыт, 2 сложен экраном вверх,
  3 закрыт; по Linux `corgi_kbd.c`, `patches/kernel-zaurus-c860-tablet-hinge.patch`). В планшете
  `pda_home` рисует карточки 2×3 на портретном холсте 480×640 и поворачивает его в окно — X и W100
  остаются 640×480, ничего не перезапускается; клавиатура под экраном не читается (кроме кнопок сбоку
  и питания), закрытая крышка гасит экран. В QEMU датчиков нет — `/var/run/pda_position`. На C860 не проверено.
- NES (этап 4): основной — InfoNES (`scripts/build_infones.sh`, `apps/nes/infones_zaurus.cpp`,
  патчи ядра `patches/infones/`) → `/games/nes/nes`; запасной — PeakRacing/nes
  (`scripts/build_nes.sh`, `apps/nes/zaurus_port.c`) → `/games/nes/nes-accurate`, каталог запускает
  его сам при коде выхода 3 (маппер не поддержан). Настройки — `/etc/nes.conf`. На C860 кадр пишется
  прямо в видеопамять W100 (~14 МБ/с) под окном X, только изменённые участки строк; звук — прямо в
  `/dev/audio`, темп по очереди звука; PAL (Europe) — 50 Гц. Замеры: `tools/bench.sh` на FAT.
- Прежняя запись: ядро PeakRacing/nes + порт SDL 1.2 `apps/nes/zaurus_port.c` (теперь `nes-accurate`).
  Звук — кольцевой буфер без `SDL_LockAudio` (с блокировкой эмулятор зависал через ~0,5 с).
  `NES_EXIT_AFTER=<кадров>` — выход сам (для тестов). Сохранения — `/games/saves`.
- Каталог игр `pda_games` (карточка 1): Doom + `/games/roms/*.nes`. Свои ROM пользователя —
  `gamedata/nes/` (*.nes, *.zip; не в git), сборка распаковывает в образ.
- Клавиатура QEMU spitz: без `-rotate 90` QEMU показывает петлю закрытой и `zkbd` отбрасывает все
  клавиши (GUI-тест запускается с ним; свои стенды — тоже). Esc не доходит до X, F5 приходит как «вправо» — в тестах NES
  управляется клавишами 5 (сохранить) и Q (выход). На C860 Cancel = Esc.
- Энергосбережение: `pda_idle` гасит подсветку и выключает систему при бездействии. Выключение C860
  (03.11.2026, на C860 не проверено): `halt -p` гасит зелёный светодиод и сбрасывает процессор — загрузчик
  Sharp выключает устройство, кнопка питания стартует прошивку Sharp, как в Linux `corgi_poweroff()`
  (`patches/kernel-zaurus-c860-poweroff.patch`). Свой сон PXA255 (02.11) не просыпался — после
  выключения по бездействию помогало только вынуть батарею; проверка 02.11 была ложно удачной.
  В штатном ядре сна с сохранением памяти нет — см. `docs/POWER.md`. План развития — `docs/ROADMAP.md`, «План развития (02.11.2026)».
- 03.11.2026 (в QEMU проверено, на C860 — нет; обновление `build/update-20261103`):
  - «Настройки» `pda_settings` (карточка 5): время, пояс, яркость, сроки `pda_idle`.
  - Каталог по файлам `.game`: серые пункты без данных, портретный вид.
  - Руководство `docs/GUIDE.md`.
  - Звук 44,1 кГц (`patches/kernel-pxa2x0-dmac-abort.patch`).
  - Яркость сохраняется между загрузками: `/var/db/pda_brightness` (`pda_dev.h`, `pda_idle`).
  - Запуск X быстрее: пустой `protocol.txt`, свои правила XKB, кеш `xkbcomp` на C, `fonts/pda`.
  - **`pgrep`/`pkill -x` в NetBSD сравнивают `argv[0]`**, а не имя процесса: программы из `.xinitrc`
    запущены полным путём, поэтому шаблон — `-x '(.*/)?имя'`.
- 03.11.2026 (вечер), в QEMU проверено, на C860 — нет:
  - **C860 завис в «Настройках»** при быстрой смене часа; кнопка питания не отвечала, значит
    встало ядро. В QEMU не повторилось, причина не найдена.
  - Что сделано: часы ставятся один раз (через 1,5 с после последнего нажатия или при выходе);
    паника видна поверх X (`patches/kernel-wsdisplay-panic-over-x.patch`, `reboot` в DDB выключает);
    журналы незавершённой загрузки — на FAT при следующей (`no-shutdown.txt`).
  - Плеер: MP3 потоком, WAV по блокам, `--bench`. Карточка 4 играет `music/` на FAT.
  - Проверка размера ядра C860 под буфер `zbsdmod` (5 МБ).
  - Файлы, скопированные на FAT macOS, NetBSD видит в 8.3 заглавными (`BIG.MP3`); поиск по имени
    регистр не различает, а шаблоны оболочки — различают.

- 17.11.2026: публичная сборка рядом с домашней (`make public`, см. «Структура»): в QEMU проходят все
  тесты обеих сборок, в публичной Freedoom доигрывает DEMO1–4. `doom1.wad` перенесён в
  `gamedata/doom/`; `inbox/*.wad` → `/games/doom`; настройки Fallout ставятся и без данных и
  восстанавливаются после `inbox/fallout1`. Шрифт `apps/pda/font_8x16.h` — `vt220iso8x16` NetBSD
  (BSD-4-Clause, уведомление добавлено). Порядок выпуска — `docs/PUBLISHING.md`.

## Устройство пользователя
SL-C860 со **штатной прошивкой Sharp** (Linux 2.4 в NAND) — загрузка NetBSD через
`zbsdmod.o` + `zboot` из терминала Sharp. CF-карта 2 ГБ ещё не пришла (24.10.2026):
проверить на железе пока нельзя, всё C860-специфичное (PXA255, w100lcd, corgi, WM8731) не проверено.

## План работ
Полный план по этапам 0–7 (включая Fallout CE и NES) — `docs/ROADMAP.md`; отмечать там выполненное.

## Известные проблемы (план работ по порядку)
1. **QEMU spitz ≠ C860**: эмулируется C3000 (PXA270, `lcd0`, spitz-клавиатура, microdrive).
   Видео/клавиатура/звук C860 в эмуляторе не проверяются — нужен чек-лист для реального железа.
2. ~~Разметка CF для zboot~~ — решено (этап 2): MBR → FAT16 «ZAURUS» (zboot, логи, inbox) +
   раздел NetBSD 169 (disklabel: a=корень с `/netbsd` на весь раздел, swap — файл `/swap`), рост на
   всю карту при первой загрузке; инструкция — `docs/HARDWARE_BOOT.md`. **zboot читает hd0a с
   начала MBR-раздела и не смотрит смещение в disklabel** — корень обязан начинаться там (первая
   проба на C860 с swap в начале: `open netbsd: No such file or directory`).
3. ~~Ядро патчится по жёстким смещениям~~ — решено: ядра из `config/`.
4. ~~Тулчейн без comp/sysroot~~ — решено: `build/tools` + `build/sysroot`, `scripts/cross-cc.sh`.
5. ~~Регистронезависимый APFS~~ — решено: проект живёт на case-sensitive томе
   `/Volumes/zaurus` (образ `~/zaurus.sparsebundle`, после перезагрузки Mac подключать
   `hdiutil attach ~/zaurus.sparsebundle`). **Не класть проект в ~/Documents или ~/Desktop**:
   iCloud выгружает файлы, и сборка/git ломаются.

Мелочи: нет swap (64 МБ); `preflight.check_cf_image` всегда возвращает `has_valid_header: True`;
скрипты завязаны на macOS (`sed -i ''`, `/tmp/netbsd_inc`).

## Правила
- `03_run_qemu.sh` и тесты гоняют образ со `snapshot=on` — образ на диске не меняется.
- Для автоматических проверок QEMU запускать headless (`-display none`, serial в файл,
  `-monitor stdio` для `screendump`/`sendkey`/`quit`) с таймаутом, а не интерактивно.

## 15.12.2026 — Pocket Unix и карты

U и M на рабочем столе, Сервис 2 и 6. Книги открываются через L и Books.
Исходники и атлас в apps/unix. После сборки образа запускайте make test-pocket.
Для проверки установки поверх Pen/Library выполните python3 scripts/package_pocket.py
и python3 -m tests.pocket путь-к-образу. Тест работает на копии с временным FAT.
Проверить на C860 скорость карт с SD, стилус и последовательный порт.

## 15.12.2026 — энергосбережение

Battery Eco в Settings поддерживает Off, Eco и Max. B показывает активные
таймеры и доступность ручного STR. pda_idle уведомляет X-клиенты об отключении
подсветки через _PDA_BACKLIGHT_OFF. Проверки — make test-policy и make test-power
на обновлённом образе. Замер pda_home описан в docs/POWER.md. Автосон не включён.

## 15.12.2026 — ручной STR из меню питания

Только экспериментальное ядро. 6 → S → C выполняет PMF, откат, контекст.
Отдельное S после проверок инициирует CP14. Удержание клавиши и новый ввод
мешают переходу. До первого подтверждённого пробуждения по RTC на C860
интервал 10 секунд. См. docs/STR.md. На железе пробуждение не проверено.
make test-str-gui запускается на домашнем образе STR_DEFAULT=1. QEMU
использует собственное ядро spitz и будильник OST2. Автосон выключен.
