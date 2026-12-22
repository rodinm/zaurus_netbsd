# Suspend-to-RAM для SL-C860 · эксперимент

**Не устанавливать на рабочую CF.** Потеря питания SDRAM или неверный
переход из ROM могут потребовать холодного старта, привести к потере данных
и повредить файловую систему. Предыдущий эксперимент с PXA255 в ноябре
требовал снятия батареи. На SL-C860 подтверждены возврат из режима 3 и пробуждение по RTC.
По фото второго цикла: elapsed=10, resumed=1, verified=1, result=0,
frozen=0, wake=0x80000000. На четвёртом цикле экран включился сам через
60 секунд. Владелец проверил клавиатуру, стилус, приложения и звук.
Эти пробы не измеряют ток. Пробуждение кнопкой Power проверено отдельно в VGA.

## Автосон на тестовой CF

На C860 подтверждено пробуждение по Power. До добавления автосна
получено 32 с при таймере 60 с, wake=1, resumed=1 и result=0.
Открытие крышки само не разбудило КПК. Датчик SCOOP опрашивается
программно. Откройте крышку и коротко нажмите Power.

Короткое Power, закрытие крышки (3 с после распознавания) и 5 минут
простоя запрашивают сон. Удержание Power около секунды выключает КПК.
Settings → Sleep after и Lid sleep after меняют таймеры. Never отключает
один таймер. При закрытой крышке из них действует только второй.
Выбирайте время выключения больше времени сна.

Требуются работа от батареи, заряд от 40%, закрытый замок и отсутствие
плеера. Перед длительной записью отключите оба таймера. Первая проверка
RTC через 10 с, затем каждые 15 минут. Повторный сон только по чистому
событию RTC после проверки питания и ввода. Перед каждым входом ядро
измеряет напряжение батареи. При отказе продолжают действовать правила
экрана и выключения. Автосон ещё требует аппаратной проверки.

В pda-power видны таймеры. На FAT в logs после выключения смотрите
pda_idle.log. trigger=1 означает Power, 2 — крышку, 3 — простой.
Для отката последнего обновления создайте пустой файл inbox/rollback.
При необходимости в zboot используйте boot path:/mnt/cf/netbsd.ac
для запуска предыдущего ядра с этой тестовой карты.

Тест ZAURUS_PROFILE=public python3 -m tests.auto_sleep использует
ядро spitz STR и имитацию входов C860 только на временной копии.

## Меню с выбором таймера

После каждой перезагрузки первый сон запускается через **6 → S → C → S**.
После подтверждённого RTC в этой загрузке **6 → S** выполняет проверки
и сразу запрашивает ручной сон. В этом меню **T** или касание длительности
переключает 10, 60, 300, 600 и 1800 секунд. **C → C** отдельно запускает
диагностику без сна. При отказе режима 3 ядро возвращает интервал 10 с.
Для проверки кнопки выберите 60 с и через 15 с коротко нажмите Power
один раз. Если экран остался тёмным, дождитесь RTC. Сравните elapsed
и wake в журнале.

## Ручной вход с рабочего стола · 15.12.2026

На тестовой карте с ядром STR откройте **6 → S**. Обычное ядро
не показывает эту команду. В главном меню питания Y по-прежнему выключает КПК.
Сохраните работу, остановите плеер, таймеры запуска программ, игры и запись
на носители. Подготовьте резервную копию и проверьте загрузку запасного ядра.
Для первого аппаратного испытания следуйте разделу «Ограничения» ниже.

- **C** запускает проверки PMF, отката и регистров (1, 4, 2) без сна.
  Ожидаемая отмена при проверке отката обрабатывается автоматически.
  Q отменяет продолжение. При сбое проверьте `sysctl hw.str`.
- Только после проверки ввода, экрана и диска отдельное **S** запрашивает
  переход через CP14. Возможна потеря данных. Отсоедините адаптер, заряд от
  40%, крышка аккумулятора закрыта, экран VGA, свободный будильник RTC.
- Для первого сна C860 ставится будильник на 10 секунд. Пробуждение проверено на C860.
  На spitz используется OST2 на одну секунду.
- После возврата проверить `hw.str.resumed=1`, `hw.str.result=0`,
  `hw.str.frozen=0`, рост cycles, время, дисплей, клавиатуру, звук и CF.
  Лишь после возврата по RTC в той же загрузке и проверки устройства
  разрешён более длинный тест. Например, `sysctl -w hw.str.interval=60`
  до открытия меню. Диапазон 10–1800 секунд. Перезагрузка сбрасывает
  интервал. Ручной таймер не задаёт период автосна.

При отказе `failed_phase` показывает этап (1 подготовка, 2 контекст,
3 переход, 4 восстановление), `step` — номер драйвера при подготовке.
`frozen` отмечает блокировку FFS, `resumed` — физический возврат,
`verified` — зафиксированное пробуждение C860 по RTC.

## Сборка и проверка

Нужны подготовленные исходники NetBSD 10.2 с патчами проекта, инструменты
из `build/tools`, для тестов также QEMU 8.2.2 проекта и образ `make public`.
На macOS собирать на томе с учётом регистра имён.

```sh
make kernels-str
make test-str PROFILE=public
make test-str-regression PROFILE=public
```

Сборка создаёт отдельное дерево конфигурации и объекты в `build/str`.
В нём появляются `netbsd-ZAURUS_C860_STR` для Boxer и
`netbsd-ZAURUS_QEMU_STR` для spitz. Для одной цели запустить
`scripts/build_str.sh C860` или `scripts/build_str.sh QEMU`.
Сама сборка ядер не меняет образы. Для отдельной тестовой карты после
`make kernels-str` запустите `STR_DEFAULT=1 make image`. Это заменит
домашний образ `images/zaurus_cf.img`. В нём zboot по умолчанию загрузит
STR из `hd0a:netbsd`. На FAT будут штатное ядро `netbsd` и копия
`netbsd.str`. Для разовой загрузки штатного ядра в интерактивном
zboot выполните `boot path:/mnt/cf/netbsd`. При автоматическом запуске
из Sharp для перехода к ручному запуску создайте файл `NOAUTO` на FAT.
Для проверки меню в QEMU выполните `make test-str-gui`.
Обычная сборка без STR_DEFAULT оставляет штатное ядро основным.
Сборка проверяет ограничение размера zbsdmod. Обычное ядро не предоставляет hw.str.button.

Проверки запускаются без окна с временными изменениями CF
(`snapshot=on`). Первая выполняет негативные проверки и 30 циклов
в одной загрузке, сверяет данные в tmpfs и на корневой ФС, PID панели,
таймеры, запуск и закрытие Settings с клавиатуры и обе версии SDL.
Отчёт об успешном прогоне сохраняется в `build/str/test.json`.
Вторая сверяет PSPR и PC через монитор во время паузы и состояние
после возврата, затем запускает тесты загрузки, звука, X11, NES,
Doom и wscons на той же виртуальной машине.

## Что происходит

В экспериментальном ядре доступен ручной запрос root
`sysctl -w hw.str.request=N`. Читать состояние через `sysctl hw.str`.

| N | Действие |
|---|---|
| 1 | sync, остановка выбранных устройств через PMF и обратный запуск |
| 2 | То же с сохранением и восстановлением регистров, без отключения MMU и без сна |
| 3 | Попытка сна через CP14 с возвратом через физический адрес PSPR |
| 4 | Искусственный отказ после audio0, ожидается ECANCELED и откат |

`attempts` считает принятые запросы, `cycles` только успешные возвраты
режима 3. После завершения `phase` равен 0, `result` содержит errno.
`vector` выводится как знаковое 32-битное число. `elapsed` в секундах.
На spitz `wake` показывает PSSR, `ticks` разность OSCR. На C860
`wake` показывает PEDR. У этих регистров разные значения битов.

Перед переходом проверяются физические адреса по таблицам ядра.
Код ARMv5 сохраняет банковые регистры и состояние CP15, очищает
кэш, запрашивает self-refresh SDRAM и режим 3 CP14. При возврате
временная таблица L1 отображает первые 64 МиБ SDRAM одновременно по
физическим и виртуальным адресам. После восстановления MMU, таблицы
ядра и стека проверяется метка физического входа. Восстанавливаются
OSCR и совпадения таймеров, настенные часы корректируются отдельно.

В QEMU 8.2.2 модель PXA270 в `hw/arm/pxa2xx.c` обнуляет регистры
и часть CP15, подставляет адрес PSPR вместо загрузчика и останавливает
виртуальный процессор. Для пробуждения разрешено прерывание OST2 через
3 250 000 тиков. Это проверяет исполняемый код возврата. QEMU не
моделирует сохранность SDRAM без тактирования, ROM Sharp, расход тока,
внешнюю CF, W100, зарядку и разводку GPIO Boxer.

## Ограничения и первые пробы C860

1. Нужны запасная карта с копией данных, проверенный путь возврата
   к штатному ядру и средства диагностики старта. Сначала проверить
   передачу управления из ROM Sharp через PSPR, восстановление SDRAM и
   требования загрузчика к зарезервированным адресам. Для ручных проб отключить оба таймера сна.
2. Остановить игры, музыку, запись, обмен с картой. Пробовать 1, 4, 2
   по отдельности. После каждого проверить клавиатуру, тачскрин, экран,
   звук, часы, запись и чтение CF. При любой ошибке прекратить испытания.
3. Только после этих проверок рассматривать режим 3. Нужен известный
   заряд от 40%, закрытый отсек, отключённый адаптер, отсутствие зарядки,
   watchdog и занятого будильника RTC. Использовать VGA. При первом входе программируется
   будильник через 10 секунд и фронты GPIO 0, 1, 3, 11. **Пробуждение
   через 10 секунд не гарантировано.** Проверить время, PEDR, периферию,
   питание CF и ток. Не повторять при аномалии.

PMF вызывается для audio0, zaudio0 на Boxer, зарегистрированного ztp0, zkbd0, W100 на
Boxer и wd0 с обратным порядком запуска. Вызов vfs_suspend блокирует новые транзакции корневой FFS,
vfs_resume снимает блокировку после восстановления драйверов и при откате.
Полной заморозки процессов, FAT, SD и swap нет. Буфер кадра копируется обратно
после запуска W100. На Boxer перед self-refresh код снижает частоту
до 99,53 МГц с учётом [PXA255 erratum 31](https://android.googlesource.com/kernel/tegra/%2B/0119509c4fbc9adcef1472817fda295334612976/arch/arm/mach-pxa/sleep.S),
возвращает исходный CCCR для ROM и восстанавливает режим Turbo из контекста. CF предполагается запитанной, сохраняются тайминги
шины, GPIO и управляющие регистры SCOOP. Потеря питания карты и повторная
инициализация контроллера не отработаны. Копия VGA в RAM защищает
содержимое кадра, но драйвер W100 не реализует полный холодный запуск
после потери питания. Аналогично требуется проверка WM8731 и DMA.
Эти ограничения исключают использование для повседневного сна.

Для сверки аппаратной последовательности см.
[управление питанием PXA25x](https://android.googlesource.com/kernel/common/%2B/f81cbfc4f82a75ca0a2dc181a9c93b88f0e6509d/arch/arm/mach-pxa/pxa25x.c)
и [настройку Corgi в Linux](https://android.googlesource.com/kernel/tegra/%2B/a1744d3bee19d3b9cbfb825ab316a101b9c9f109/arch/arm/mach-pxa/corgi_pm.c).

## Результат 14.12.2026

На публичном образе итоговое ядро spitz прошло две серии по 30 циклов.
Отдельная загрузка с наблюдением PSPR и PC прошла 14 тестов после
пробуждения. В ранней сборке после 30 циклов SDL2 превысил таймаут.
В итоговой сборке обе платформы восстанавливают таймер одинаково.
При повторных проверках таймаут не воспроизвёлся. WAV подтвердил
воспроизведение. Входы WM8750 недоступны с этим аудиобэкендом,
запись с микрофона не проверялась. Аппаратные пробы описаны в начале документа.

## Проверки 15.12.2026

Ядро spitz прошло по 30 переходов на предыдущем и новом домашнем образе.
На итоговом образе после серии сохранены PID панели и контрольная сумма
512 КиБ, проверены запись в FFS, ход времени, Settings и звук обеих версий SDL.
При отдельной загрузке через монитор зафиксированы PSPR 0xa020f4e0 и PC 0xa020f4e8.

Первый тест запуска из меню выявил преждевременное пробуждение через
195861 тик при вводе с клавиатуры. Теперь перед вызовом ядра панель ждёт
отпускания клавиш и пера. При повторе прошло 3252866 тиков OST, приложение
вернулось к тому же рабочему столу, затем успешно запустился Pocket Unix.
QEMU не проверяет изменение частоты Boxer, реальный будильник и возврат из ROM.

## Диагностика адаптера на C860

При отключённом адаптере наблюдались AC connected и charge=-1, при
подключённом — not connected и charge=0. В обоих случаях acin=0.
Значение hw.zapm.acin хранится с последней проверки зарядки.
На SL-C860 вход GPIO1 оказался активным по высокому уровню. После исправления
в журнале ac-UC7MRa на батарее до и после подключения зафиксировано
`pin=0 adc=0 ac=0 charge=0 gate=0`. Под питанием получено
`pin=1 adc=119…121 ac=1 charge=1 gate=3`, загорелся оранжевый индикатор.
Показания 68% и 80% относятся к разным режимам измерения и не доказывают
рост заряда за несколько секунд.

Новая панель после C проверяет поле gate до показа готовности. Проверка
ядра при S остаётся обязательной. При ручной попытке панель сохраняет
последнюю пару строк в `logs/<загрузка>/str.txt` на FAT. Первая строка
request содержит состояние до запроса, вторая return — после него.
Одна строка request означает отсутствие записи о возврате. Она не доказывает,
что процессор успел уснуть. Без доступной FAT журнал может отсутствовать.
Диагностика не инициирует сон.

Для одноразовой загрузки скопировать netbsd-ZAURUS_C860_STR новой сборки
на FAT под именем netbsd.ac и в приглашении zboot ввести
`boot path:/mnt/cf/netbsd.ac`. Штатные netbsd и netbsd.str оставить на месте.
Сравнить `sysctl -n hw.str.power` при отключённом и подключённом адаптере.
pin — уровень GPIO 1, adc — свежая выборка JK_VAD, cached — последняя
выборка драйвера зарядки, ac — кэш APM, charge — состояние зарядки,
lock — датчик фиксатора батареи. Значения АЦП даны в отсчётах.
При EAGAIN или EBUSY повторить чтение после стабилизации разъёма.
Диагностика не изменяет полярность GPIO и не управляет зарядкой.

### QVGA в экспериментальном STR_W100

В режиме 3 под блокировкой дисплея ядро проверяет разметку видеопамяти,
готовность ускорителя и адрес текущей страницы. Для копий двух страниц
320×240 RGB565 нужно дополнительно 300 КиБ. Если память недоступна
или адрес неизвестен, запрос отклоняется. Перед приостановкой устройств
драйвер переходит в VGA. После возобновления он возвращает обе страницы
и выбирает прежнюю видимую страницу. При ошибке переключения запрашивает
VGA. В этом случае игру может потребоваться перезапустить.

Команда `make test-auto-sleep` проверяет политику и моделирует видеопамять
на ARM в QEMU. Реальные регистры, удержание RAM и расход проверяются на C860.

### Проверка звука после STR на C860

В экспериментальном ядре netbsd.w6 после остановки audio0 приостанавливается
его родитель zaudio0. При возврате драйвер WM8731 временно включает тактирование
I²S, сбрасывает интерфейс, восстанавливает делитель и кодек до запуска audio0.
В QEMU spitz используется другой кодек, этот путь проверяется на C860.

1. Сохраните рабочее ядро. Для одной загрузки через zboot используйте
   `boot path:/mnt/cf/netbsd.w6`. Проверьте музыку до первого сна.
2. Остановите плеер, на батарее усыпите устройство, разбудите кнопкой Power.
   Запустите тот же файл. Проверьте продвижение счётчика и звук, затем игру.
3. При проблеме запустите `sh /exchange/tools/audio-check.sh` в терминале
   во время воспроизведения. Снимок содержит состояние STR, микшер, ожидающие
   процессы и два опроса аудиоустройства. Файл остаётся в /exchange/logs.
   Если воспроизведение зависает уже при холодной загрузке, проверьте также
   прежнее ядро до сна.

### W8 Deep Sleep · SL-C860

Однократный запуск через штатный Sharp launcher с FAT. Скрипт zboot
возвращает исходный загрузчик из zboot.bak до запуска netbsd.w8.
Рабочее ядро NetBSD на корневом разделе остаётся прежним. При ручном
запуске из zboot используйте `boot path:/mnt/cf/netbsd.w8`.

W8 выставляет OPDE на время сна PXA255 и возвращает прежний PCFR при
пробуждении. WM8731 получает POWEROFF после перехода в standby.
Перед сохранением экрана проверяется завершение операций 2D.
Отключение питания W100 и корневого слота CF не выполняется.
wd0 использует штатный flush и standby. Состояние CKEN, PCFR и SCOOP CPR
перед сном доступно в hw.str и pda_idle.log.

Первое контрольное пробуждение RTC через 10 секунд. После подтверждения
таймера и измерения на батарее интервал до 60 минут при АЦП от 205,
до 30 минут от 199, иначе 15 минут. Новая сессия с уже проверенным RTC
начинается с 15 минут. Ядро сокращает интервал при снижении напряжения.
Отказ ниже 40% или 189 сохраняется. На старых ядрах интервалы прежние.
После восстановления устройств драйвер обновляет оценку APM на батарее.
В pda-power строка W8 показывает последний интервал и АЦП до и после сна.
Отрицательный результат означает отсутствие измерения.

Проверить сначала короткое пробуждение Power, работу CF и звук, затем
сон с закрытой крышкой 75–90 минут. После пробуждения дождаться двух
минут работы и штатно выключить устройство для экспорта журналов.
Сравнивать АЦП при одинаковом исходном заряде и нагрузке. Это не замер тока.

### W9 Power Lab

hw.str.profile принимает 0 (A), 1 (B) и 2 (C). Изменение атомарно с
запросами STR, сбрасывает verified и возвращает интервал 10 с.
hw.str.last_profile показывает профиль последнего входа в сон.
Профиль A сохраняет исходный PCFR, включая OPDE, если тот уже был включён.
При сравнении смотрите на hw.str.sleep_pcfr. Пороги батареи и защита CF
одинаковы во всех режимах. См. [руководство](GUIDE.md).
make test-power-lab запускает приложение в QEMU с моделируемыми sysctl W9.

### W10 CF recovery

Only the C860_W100 private source overlay changes wd0 suspend. It keeps
cache flushing, skips ATA Standby and leaves socket power on. Normal
shutdown retains the original ATA policy. W10 saves the PCMCIA option
register, clears the stale GPIO17 edge, restores the falling-edge trigger
and checks the option register after wake. The polled ATA IDENTIFY must
match the drive model before normal STR completion. Failure is reported
as blocker 11. The filesystem is thawed even on error to allow recovery.

hw.str.cf_before and cf_after show the option register before STR and
before repair. cf_irq samples the input level, not the interrupt count.
cf_ready and cf_ms show the last probe outcome and latency. The boot-wide
str_cf_errors and str_cf_lost count wd0 retry-path errors (excluding
REQUEUE) and WDC lost interrupts. Check messages.txt for the cause.
Power Lab appends peak probe ms, peak temporary file I/O ms, retry delta
and lost interrupt delta to powerlab.csv. Existing rows remain readable.
The 2000 ms diagnostic threshold is independent of the ATA driver timeout.
The test reports latency after the I/O returns and never aborts a write.

Run profile C Quick Sleep on the same CF. Confirm ten RTC wakes, no
counter changes, no timeouts in messages.txt and working speaker playback.
QEMU models the W10 counters and cannot validate the C860 socket.

### W11 CF writes

W10 reported CF INIT FAIL on the third wake. A timeout with 512 bytes
remaining can also mean that the last data block was sent but its
completion IRQ never arrived. W11 tests that hypothesis separately.

hw.str.cf_mode defaults to 1 (Auto). After about 100 ms the C860_W100
overlay checks alternate status once for a pending final PCMCIA PIO
write. Only DRDY with BSY, DRQ, DWF and ERR clear can dispatch wdcintr.
The ordinary handler reads primary status and accounts for the data.
The original timeout remains armed for the balance of the deadline.
Mode 0 uses normal IRQ timing. Mode 2 requests ATA_POLL for PIO writes
and can increase CPU use. The final status guard applies in all modes.
Mode changes are volatile and independent of profiles A/B/C.

CSV test 4 (key 7) runs twelve temporary file checks without STR.
The file sizes cycle through 512, 2048 and 16384 bytes. Each check writes
a pattern, calls fsync, closes, reopens, compares and removes the file.
Cache hits are possible. Filesystem buffering also determines ATA sizes.
After wake the same check uses 16384 bytes. Fields 13–17 are cf_mode,
deltas of cf_checks, cf_rescued and cf_polled, and last cf_alt (decimal,
-1 until sampled). Counters include concurrent I/O and exclude appending
the row itself. CF RECOVERED means wdcintr handled an early check during
an otherwise successful run. A delayed IRQ can also produce this result.

Run `make test-policy` for the host callback tests and
`python3 -m tests.power_lab` for simulated counters and guest file I/O.

### W12 CF readiness

W11 on Hyperstone passed 12 awake checks. Quick Sleep stopped after one
successful cycle with blocker 11. One completion used the early handler.
The retry and lost IRQ counters both stayed at zero for that run.

W12 samples alternate status before polled IDENTIFY. The three probe
delays are 10, 40 and 100 ms, cumulative 150 ms plus bus and command time.
The last two probes run only for transient conditions 13–17. A command
error or model mismatch ends recovery immediately. Firmware keeps power
on the root slot. Each wake or CF veto emits a kernel message prefixed
`W12 CF`. The option triple is saved, observed and final PCMCIA option.
The IRQ field is the GPIO level at resume. Status is the most recent
alternate status sampled before IDENTIFY. A value of -1 indicates no
sample for that field (ffffffff in hex). Check `messages.txt` for the
current boot, as logs may contain earlier boots.

| Blocker | Stage |
| --- | --- |
| 11 | Missing or unexpected controller |
| 12 | Invalid pre-sleep PCMCIA option |
| 13 | Socket configuration read or restore failed |
| 14 | ATA bus reference unavailable |
| 15 | Active ATA transfer |
| 16 | Not ready, busy, drive fault or pending data |
| 17 | IDENTIFY could not acquire a command slot |
| 18 | IDENTIFY command error or timeout |
| 19 | Returned model differs from the boot drive |

Power Lab key 8 runs Auto then Poll. Each mode creates a test 5 row
(12 awake checks) and a test 6 row (3 RTC wakes with CF and audio).
A failure stops the comparison. The app restores the original mode on
normal exit from the comparison, including early stops. CF REPROBE
means that a later probe succeeded. CF RECOVERED takes display priority
if both mechanisms ran. CSV fields 18–24 contain blocker, number of wakes
requiring more than one probe, final probe count, first cause, status,
final option and IDENTIFY result. See hw.str.cf_failures for cumulative
failed CF checks. pda_idle pauses automatic sleep and RTC re-entry until
reboot if any one of cf_failures, str_cf_errors or str_cf_lost reaches
two. Explicit power-key sleep remains available subject to normal checks.

### W13 CF queue

On the C860 W12 passed 12 awake writes in Auto. The second sleep
reported blocker 15 after three probes. Both alternate status and
IDENTIFY were unsampled. The transfer type is unknown.

W13 checks active transfers, the pending queue and freeze count under
the ATA channel lock. It waits before wd0 suspend, then checks again
after the driver's cache flush. Only an idle queue gets a temporary
freeze, acquired in the same critical section as the check. The C860
root drive is the last PMF target. After wake the driver restores the
socket mapping, releases its own freeze, restarts the channel and waits
for idle before IDENTIFY. The unwind path releases the hold even when
entry or recovery fails. No transfer is discarded or completed by this
gate. Each side has a budget of hz single-tick sleeps with the channel
unlocked. Time spent in commands and scheduling is additional.

- Blocker 20 means the queue stayed busy before entry. The CPU did not sleep.
- Blocker 15 means the queue stayed busy after wake. Polling IDENTIFY was skipped.
- Other W12 blocker codes retain their meanings.

The W13 kernel exports hw.str.cf_pre_ and hw.str.cf_post_ counters with
suffixes ticks, kind, left and flags. Ticks count waits. The other fields
describe the last busy observation. Kinds are 0 idle, 1 read, 2 write,
3 other command, 4 held or unavailable, 5–7 pending read, write or command.
Left is c_bcount in bytes. Flags are the transfer c_flags.

Power Lab buffers samples in RAM during the test and appends them to
`/exchange/logs/cfqueue.csv` at the end of each sleep series. Columns
are save time, kernel attempt, CF mode, resumed, blocker, then the four
pre and four post values in the above order, with text kinds and hex flags.
The existing powerlab.csv summary remains compatible. Automatic sleep
reports queue fields in pda_idle.log. Tests in `make test-policy` use a
mock channel. Hardware verification still requires the C860.

### W14 Power Lab full test

The W13 Auto vs Poll comparison passed on the C860 in profile C. All six
RTC wakes had idle queues after resume. Auto waited 13 and 14 ticks
before two sleeps with 512 bytes remaining on a write. Poll did not wait.
Both modes reported 10 ms peak CF initialization and no lost IRQs or retries.

W14 exposes hw.str.preflight_pct and hw.str.resume_pct. They use the same
samples as preflight_adc and resume_adc through the C860 discharge curve.
An unavailable reading is -1. The RTC and battery interlocks are unchanged.

Power Lab **9 → Y** uses the selected profile and CF mode for all stages.

1. Quick Sleep checks ten 10-second RTC wakes, CF I/O and audio progress.
2. Battery requests 1200 seconds of sleep.
3. Extended requests 3600 seconds of sleep.

In the full test, an RTC limit of 900 or 1800 seconds triggers a new
checked request for the remainder after the wake and file checks. Power
or a mixed wake source stops the series. A denied request, missing sample,
disk error, audio failure or failed log write also stops the series.
Assisted completions and successful reprobes remain visible as CHECK CF.
The separate 2 and 3 tests retain their single-interval behavior.

Each full run creates a unique text file under `/exchange/logs/energy-*`.
The report is flushed before and after each stage. It records the armed
interval, actual sleep, wake mask, raw ADC and estimated percentage at
both ends of each cycle, plus stage totals and CF diagnostics. The total
is the sum of sampled sleep durations. A complete run with a positive
drop shows (first percentage minus last percentage) × 3600 / total sleep
seconds in percentage points per hour. Brief awake work contributes to
the drop. Voltage rebound, load and coarse thresholds affect this estimate.
There is no direct measurement of current, capacity or energy in watt-hours.
The test does not start automatically on boot.

### W15 component trials

W14 profile C with CF Auto completed 14 timed wakes in 4900 seconds on
SL-C860. Ten waits for 512-byte writes occurred before entry. All post
queues were idle. ADC declined from 204 to 195 (78% to 55% on the driver
curve). The hour-long stage alone went from 70% to 55%. Voltage rebound
between intervals limits the accuracy of the estimate.

The private C860_W100 kernel accepts three additional single-cycle values
for hw.str.request. Each is restricted to Deep (C), runs all ordinary
interlocks and needs its own successful ten-second RTC wake before longer
requests. The existing request 3 remains the default for pda_idle and
the desktop. No experiment persists across reboots.

| Request | Trial ID | Effect |
| --- | --- | --- |
| 5 | 1 W100 | Disable display fetch and set low-power mode during STR. Restore GRAPHIC_CTRL before screen resume. Blocker 21 indicates an invalid state or readback failure. |
| 6 | 2 CF | Ask wd0 for STANDBY IMMEDIATE after flushing the cache. Require ATA power management support. Reject a missing flush with advertised write cache. Blocker 22 indicates an unsupported or failed transition. Keep the socket powered and run W13 recovery. |
| 7 | 3 Audio | Clear only speaker amplifier and mic bias pins configured as SCOOP outputs, then restore the saved output word. The codec still uses profile C. |

W100 fields follow [Linux w100fb.h](https://github.com/torvalds/linux/blob/v5.10/drivers/video/fbdev/w100fb.h).
The [Linux resume sequence](https://github.com/torvalds/linux/blob/v5.10/drivers/video/fbdev/w100fb.c)
reinitializes the chip and restores video memory. NetBSD's w100_initialize
only sets panel geometry, so W15 keeps the PLL, LCD timing and VRAM
refresh running. Readback verifies register programming only. Treat all
three trials as experimental and use a backed-up CF.

Power Lab writes logs/rails.csv after each sleep series. Columns are
save time, attempt, trial ID, resumed, blocker, W100 GRAPHIC_CTRL before,
requested-state readback and restore readback, CF standby errno, SCOOP GPWR
before and during sleep, SCOOP GPCR and PXA PGSR0/1/2. Registers use hex.
An unsampled value is -1 (ffffffff). A zero standby errno indicates
command completion. An unchanged GPWR can mean the audio pins were
already low. Neither register state nor command success measures current.

For a matched off-state reference, alternate manual 0 samples before
shutdown and after boot on battery. logs/offstate.csv records local
timestamp, cached ADC, APM percentage and before/after. Use a separate
clock because the ROM may reset wall time. Match charge, screen brightness
and settling time. The difference includes shutdown and boot cost.

## W16 unattended trials

W15 ran 22 successful W100 cycles on the C860. Its full series showed
ADC 214 to 207 over 4900 seconds with no CF retries. W14 started at 204
and ended at 195. Initial charge and the number of wakes differed.

The [Linux Corgi wake policy](https://github.com/torvalds/linux/blob/v5.10/arch/arm/mach-pxa/corgi_pm.c#L86-L128)
separates user events from RTC wake. The [archived OpenBSD SCOOP driver](https://github.com/openbsd/src/blob/d85314b1ca0f7e9bbde98c616caa1499f8788c38/sys/arch/zaurus/dev/zaurus_scoop.c#L363-L414)
saves output state and restores it after resume. Its C3000 masks are
board-specific. W16 keeps the C860 masks and stops on non-RTC wake.

hw.str.lab_version = 16 identifies the lab ABI. A write to hw.str.lab_request
sets duration and device for one synchronous request under the STR busy
lock. Encode seconds times ten plus trial (0 normal, 1 W100, 2 CF, 3 audio).
Only Deep and guarded CF Auto are accepted, with 10 to 900 seconds and
fresh ADC at least 195. Longer sleeps require a successful RTC check
and experimental modes require matching trial qualification. A failed
cycle resets interval to 10. Normal requests retain their own policy.

A FAT w16.once marker is renamed w16.used before launching Power Lab.
The scan uses fixed parameters and never executes commands from the file.
Each BEGIN and result in logs/scan-* is flushed separately. A final BEGIN
without a result identifies an interrupted step. The SUMMARY totals omit
the 10-second qualification sleeps. Check rails.csv for unchanged audio
pins, standby errors and W100 restore values. Equal ADC values do not
imply zero current. Avoid extrapolating runtime from one scan.

Run make test-policy and LAB_SCAN=1 python3 -m tests.power_lab. QEMU
models sysctl responses and tests the desktop, file updates and reports.
Only a backed-up C860 can validate physical standby and recovery.

## W17 clock trials on Boxer

W16 on the SL-C860 completed all eight wakes with CF standby returning
zero twice. The four ten-minute windows each lost one ADC count. SCOOP
GPWR stayed 0x40 even in Audio, so the new scan replaces that comparison.

W17 retains W16 requests 0–3 and adds three IDs only on hw.str.lab_request.
Each long request requires its own successful short trial. Ordinary idle
and lid sleep never select these modes.

| ID | What changes during suspend |
|---|---|
| 0 | Deep reference, with the same register sampling |
| 4 | Clear PXA255 CKEN bits for the integrated LCD, AC97, I2S, FICP and USB device |
| 5 | W15 fetch pause and dynamic W100 clocks for CP, E2, E3 and IDCT |
| 6 | Both clock changes and CF standby, with socket power retained |

Every BEGIN in logs/scan-* precedes the sleep and is flushed before it.
CKEN and SCLK are triples (before, programmed readback, restored readback).
The changed fields are XOR masks. Zero means no additional bits changed.
These are observations at entry, not live measurements during STR.
GPDR, GPLR and PGSR show direction, current level and sleep latch by bank.
Consider output direction and pin mux before changing GPIO values.
CPR is sampled before sleep and after SCOOP restore. CFcmd is -1 when
standby was not attempted. Blockers 24, 25 and 26 indicate W100 SCLK,
PXA CKEN and socket power readback failures respectively.

The [Linux W100 clock configuration](https://github.com/torvalds/linux/blob/v4.19/drivers/video/fbdev/w100fb.c#L1221-L1229)
uses dynamic force bits. The [suspend sequence](https://github.com/torvalds/linux/blob/v4.19/drivers/video/fbdev/w100fb.c#L1531-L1584)
also changes memory mapping and LCD outputs. The [resume path](https://github.com/torvalds/linux/blob/v4.19/drivers/video/fbdev/w100fb.c#L597-L625)
initializes the chip and restores video memory. W17 records PLL, clock
and external RAM configuration without changing them. Full power removal
requires a separate cold initialization path for the C860 panel and RAM.

Use make test-power-scan for simulated ARM application tests.
The Sharp reference helper requires a separate boot of the original ROM
and /proc/apm. Unknown percentages and AC readings abort sampling.
Compare repeated runs at similar initial charge and temperature. The
two systems may use different voltage-to-percent curves.

## W18 external RAM and PLL trials

The W17 C860 report (scan-lJTVan) showed unchanged CKEN 0x10e8 and
SCLK 0x301, with zero XOR masks on all eight wakes. The 10-minute
windows lost 1, 0, 1 and 0 ADC counts. These small differences also
occurred when hardware settings were identical.

W18 adds three lab-only IDs to hw.str.lab_request. Commands for the
ordinary lid and idle policy remain unchanged.

| ID | Stage | Operation |
|---|---|---|
| 0 | Normal | Deep reference |
| 7 | Ports | Gate SSP and three UART clocks during CP14 sleep. Gate MMC only when SD detect is high (empty). |
| 8 | VRAM | Pause fetch, unmap external RAM inside W100, stop its clock, then reinitialize and verify memory. |
| 9 | PLL | Run the same RAM test with PCLK and SCLK on XTAL and the PLL held in reset and power down. |

For 8 and 9 require the W17 clock and RAM fingerprint, VGA, no game
page switching, and a successful allocation for the whole 0x160000-byte
aperture mapped by NetBSD. Each long stage requires a successful timed
wake for its own trial. Checkpoint BEGIN on FAT before entering the
kernel. If firmware hangs, the last BEGIN without a result identifies
the interrupted operation.

The RAM profile matches [Corgi board data](https://github.com/torvalds/linux/blob/v4.19/arch/arm/mach-pxa/corgi.c#L191-L197).
See the Linux W100 [memory setup](https://github.com/torvalds/linux/blob/v4.19/drivers/video/fbdev/w100fb.c#L1392-L1409),
[external clock stop](https://github.com/torvalds/linux/blob/v4.19/drivers/video/fbdev/w100fb.c#L1531-L1560)
and [clock test](https://github.com/torvalds/linux/blob/v4.19/drivers/video/fbdev/w100fb.c#L1037-L1065).
W18 preserves the crystal, panel sync, host interface and power rails.
The PLL restore uses the known pre-sleep calibration. Compare test
counts within two ticks after up to two lock attempts. Leave the muxes
on XTAL on failure. Reissue RAM mode commands on every exit after
withdrawal. Copy back and compare all 360448 mapped words before fetch
resumes. A second RAM initialization and copy is allowed on error.

In logs/scan-* a successful cold stage has step 5 and errors 0. Steps
1–4 cover fingerprint, RAM, clock mux and sleep respectively. Blocker
27 indicates an incompatible configuration, 28 a PLL failure, 29 a
mapping or RAM clock failure and 30 an unsuccessful RAM restore.
The clock counter measures frequency relative to its reference. It
cannot measure current. A Sharp /proc/apm sample in logs/sharp18.log
is taken at boot if available. Use the separate W17 reference procedure
for a timed Sharp measurement.

Run make test-policy for the W17 register replay and simulated failures.
Run make test-power-scan and make test-power-lab for the two QEMU suites.
These models do not emulate the electrical behavior of W100 or C860 ROM.

## W18.1 calibration and video-only boot scan

W18 completed Normal and Ports on C860. The first VRAM check stopped
at blocker 27 before unmapping RAM. PLL_CNTL was 0x4b008600 on W18
and 0x4b004600 on W17. Only bits 15:14 (pll_ioffset) differed.
Ignore this field only when comparing the board fingerprint. Use the
unmodified value sampled at entry for PLL reset, restore and readback.
The full-word restore check and frequency tolerance remain in force.

hw.str.lab_version stays 18 and hw.str.lab_revision is 1. The report
includes the sampled offset and hw.str.cold_config as a hex mismatch
mask. Bits 0 through 11 identify map, IO, performance monitor, BIST,
RAM control, timing, mode, SCLK, PCLK, PLL control, PLL divider and
active fetch respectively. Zero means a matching configuration.
ffffffff means that the check did not run.

The Sharp loader restores zboot before requesting netbsd.w181. Home
consumes w181.once as w181.used only with the W18.1 kernel. Automatic
Scan runs VRAM and PLL in order, with a 10-second test then a 600-second
measurement each. A successful automatic report ends in PASS 2/2.
Manual Scan and Night retain the full four-mode comparison.

## W19 paired comparison

On C860 W18.1 passed both video trials (scan-oWwJy6). VRAM dropped zero
counts and PLL two over 600 s each near full charge. This cannot establish
a winner. The W17 quiet mask alone had no effect on CKEN 0x10e8.
W19 trial 10 combines the quiet mask with trial 7 port gating and trial 8
VRAM restore. MMC stays clocked if an SD card is present and its clock was
enabled. PLL shutdown and ATA standby are excluded. Existing trial IDs use
the original encoding. Only trial 10 uses hw.str.lab_request = 10000 + seconds
(10 through 900). Deep, CF Auto and the RTC qualification rules still apply.

Use experimental/str/zboot-w19.sh as the temporary zboot with zboot.bak,
netbsd.w19 and w19.once on FAT. Home consumes the marker as w19.used only
on lab_version 19. The automatic series uses IDs 0,8,10,10,8,0. Each pair
of 10 s and 600 s requests is checkpointed before and after each sleep.
Only the two long samples per mode contribute to ADC_drop. Manual tests
and unattended idle defaults are unchanged.

## W20 overnight trial

W19 on Boxer (scan-HOoOtS) passed all twelve wakes. CKEN went from
0x10e8 to zero and back on combined trials. All eight VRAM checks passed.
Raw ADC drops over 1200 s per mode were 2, 1 and 1. A one-count difference
does not establish a reliable energy saving.

The new lab_version 20 permits requests above 900 s only for ID 10,
in 900 s increments up to 3600 s. Deep, Auto, RTC qualification, full
frame save and restoration, CF and voltage interlocks still apply.
pda_idle selects ID 10 only for lid sleep on this kernel with Deep and
Auto, unless /var/run/w20-standard-lid exists. Idle and button requests
retain normal STR. The first combined request requires a 10 s RTC wake.

Install zboot-w20.sh with the original loader as zboot.bak, netbsd.w20,
w20.once and matching pda_home, pda_idle, power_lab and pda-power.
Home consumes w20.once as w20.used before launching --overnight.
Each RTC wake is checked and synced to night-* before another request.
Below ADC 205 the kernel limits sleep to 1800 s, below 199 to 900 s.
The remaining part of the hour is requested separately. Below 195 the
series stops. SUMMARY measured counts completed armed seconds, actual
counts their RTC elapsed seconds. Both exclude the 10 s qualification.
Endpoint estimates include intervening awake time and CF checks.

Run `python3 scripts/night_report.py "/Volumes/ZAURUS 1"/logs/night-*`
on the Mac to inspect complete and interrupted W20 runs. The script
splits ADC changes into preflight-to-resume and resume-to-next-preflight
differences. These are voltage readings affected by load and recovery,
not independent energy measurements. The approximate awake time uses
the first measured BEGIN and final HOUR timestamps minus RTC sleep time.

## Six-hour stock ROM reference

Copy experimental/str/sharp6.sh to tools/sharp6.sh on CF. Leave zboot
unchanged. On stock Sharp Linux with CF mounted, charge fully, unplug,
set an external six-hour reminder and run in a root terminal:

    sh /mnt/cf/tools/sharp6.sh

The script checks /proc/apm, requires at least 90%, saves entry samples
and requests apm -s after 10 seconds. If still awake after another five
seconds, use Power once. Keep the card inserted. Wake with Power at six
hours and wait for DONE before using Sharp's safe card removal.
No RTC alarm, scheduled logging, NAND changes or automatic poweroff.
The script runs from /tmp and retries the CF mount check after wake.
If the card stays unavailable, the terminal shows the RAM log path.
logs/sharp6-*.log contains raw APM rows, optional voltage and temperature
nodes, and wall-clock elapsed time. WINDOW_OK means within five minutes
of the target. A clock gap is indirect evidence only. Neither suspend
residency nor equivalence of the two battery scales is guaranteed.
Run python3 -m unittest tests.sharp6 on the host for simulated cases.

### W21 · bounded sleep

The W21 loader in experimental/str/zboot-w21.sh selects netbsd.w21 on each Sharp launcher invocation, with zboot.bak as the original loader. See [card instructions](fat/W21.txt). No overnight job is armed.

hw.str.auto_request sets a per-call RTC interval without changing manual settings. pda_idle counts verified RTC-only sleep across regular or combined lid cycles. It checks input, battery, hinge and busy state before shutdown. Failed session capture cancels timer shutdown. The one-shot marker in /var/db/pda-resume-once offers /var/db/pda-after-sleep independently of manual workspaces. The default is 30 minutes. Zero in /var/db/pda-sleep-minutes disables this policy.

Run make test-sleep-shutdown for policy checks and a headless spitz test with simulated C860 wake telemetry and a shutdown sentinel. Physical power removal, RTC duration, CF and cold boot need hardware verification. See [Sharp ROM comparison](SHARP_SLEEP.md).

### W22 · one-shot SL-C860 panel tests

See [test instructions](fat/W22.txt) and [Sharp comparison](SHARP_SLEEP.md).
Build with scripts/build_str.sh C860_W100, make desktop32 and
scripts/package_w22.sh. The incremental archive requires the W21 loader
backup, kernel and desktop. Preserve any pending inbox update. Install
w22.once last. The launcher consumes the marker before trying netbsd.w22.
Subsequent cold starts use W21. The updated desktop supports both versions.

On W22 the desktop consumes panel22.once by renaming it to panel22.used
before launching Power Lab with --panel. This survives X restarts without
repeating the run. The file contains no executable commands. Re-arm by
creating both panel22.once and w22.once on CF. Use LAB_PANEL=pass or
LAB_PANEL=fault with python3 -m tests.power_lab for the spitz simulation.

Manual mode in Power Lab W22.2 uses P then Y for LCD and V then Y for LCD + VRAM + PLL. Each cycle lasts 10 s. With profile C and
CF Auto, lab_request 20011 runs trial 11 with VGA panel rails and display
fetch disabled. A successful RTC wake qualifies 20012 (trial 12), adding
the W18.1 VRAM and PLL path with readback. The UI requires a clean first
run. Auto mode waits four seconds before trial 12, with any key cancelling. It remembers the clean attempt number in /var/run/pda-panel-pass and checks it against kernel telemetry. It records BEGIN
before suspend and END after the checks in /exchange/logs/panel22.log.
tg_step 1 means the shutdown commands completed, 2 means the wake commands
also completed. The bus is write-only and these values do not measure rails.

The sequence follows the LZ9JG18 register protocol described by Sharp
ROM 1.10. PMF already blanks the backlight. The saved white-frame transition
covers only the visible VGA image. The bootstrap does not supply Sharp
CMAD/PHAD, so this experiment uses the ROM fallback COM 125 and manual
phase 1. Check for flicker and stop on any artifacts. A reset of the whole
W100 and Sharp's final clock-pin/power-management writes are deliberately
excluded until full device reinitialization exists. Neither manual test is
used for W21-style sleep or the overnight run. No battery savings claimed.

make test-policy replays the DAC bitstream, timing and command order and
checks trial gating and VRAM fault recovery. Run sh tests/w22_boot.sh to
test one-shot selection. make test-sleep-shutdown models W22 wake telemetry
on spitz. TEST_STR_VERSION=21 selects W21. Physical rail transitions and
cold boot still require an SL-C860.

### W23 · CF batch runner

Build C860_W100 and desktop32 on the case-sensitive volume. Use
`python3 scripts/w23_card.py "/Volumes/ZAURUS 1" --arm day` on an existing
W21 or W22 card with no pending updates. Without --arm the command only
summarizes logs/w23.log. See [plans and operating instructions](fat/W23.txt).
The helper preserves W21, replaces the experimental netbsd.w23 slot,
archives completed reports on re-arm and refuses an incomplete report.
It stages four matching applications even if an older W23 left w23.used.
Eject the CF after verification.

w23.plan selects quick, day, full, night, sweep, matrix or survey. First boot consumes w23.once
into w23.retry. The desktop consumes w23.start before launching Power Lab.
The program waits up to 180 s for three clear power samples. It retains
kernel checks on each request. B, P and S in logs/w23.log mean stage
started, passed and skipped. Each attempt has a synced BEGIN and an END
with ADC, RTC, CF, controller and PLL readings. Audio tests verify stream
progress only. A controlled failure stops the series. If power is lost,
one cold restart with the checkpoint can skip an unfinished stage and its
dependents. A corrupt or mismatched journal stops recovery. A hang still
requires a physical restart. Normal completion disarms recovery and uses
the W21 fallback at the next boot.

Quick runs three 10 s cycles each of Deep, VRAM, PLL and LCD, then
a panel + VRAM + PLL cycle (12), combined qualification (13) and a
120 s combined check. Trial 13 adds W20 PXA gating to trial 12 with
30000 + seconds. Day adds twenty 10 s combined cycles (460 s asleep in
total). Full adds two 600 s intervals per mode in combined then Deep.
Night adds up to 32 combined intervals of 900 s each after Day. ADC_drop
sums the within-cycle sample differences. It does not measure current.
The W23 tests are experimental and do not change everyday lid sleep.

Validation: make test-policy, sh tests/w23_boot.sh and
LAB_BATCH=pass, resume, fault or full with python3 -m tests.power_lab.
Spitz models power and register telemetry. Validate the display, audio,
actual timing and shutdown separately on the SL-C860.

### W23.1 · Board comparison

Use --arm survey for a single card trip, sweep for short functional checks,
or matrix to skip display experiments. All use the same experimental kernel.
No boot chaining between different kernels is required. See [Sharp notes](SHARP_SLEEP.md).
Deep and CF Auto are required. Trials 14 through 16 use (40 + trial) * 1000
plus seconds. Only 10 and 600 are allowed. Each long sample follows a fresh
10 s check. Standalone matrix starts with three Deep and six board checks.
The eight long samples run in order 0,14,15,16,16,15,14,0. Survey adds
230 seconds of display tests after the initial Deep checks. Keep the lid
open, disconnect AC and leave the remote unplugged throughout.

Run scripts/w23_card.py with just the volume path to inspect the log.
Only complete paired RTC samples from a passing run enter the comparison.
Positive values mean falling ADC codes. The sum excludes short cycles and
awake time. Reverse order reduces systematic bias from battery level but
cannot correct voltage recovery, quantization or temperature drift.
Small differences need repetition or a current measurement.

### W24 · CF isolation on md0

Build with `STR_SRC=/path/to/src bash scripts/build_w24.sh C860_W100`.
The private RAM24 build embeds 1 MiB of FFS including a static /sbin/init
and three device nodes. The console runs PID 1. No shell, desktop, swap or
wd0a mount. The Sharp one-shot marker is consumed before xboot. W21 stays
the next normal boot, including after a reset. Preserve a backup of the CF.
Use `python3 tests/w24_loader.py` then `python3 scripts/w24_card.py /path/to/CF`.
The latter checks the C860 binary and previous boot files before arming.
The user should charge first, unplug AC, leave lid open and avoid input
until automatic powerdown. Power during sleep aborts the series. Do not
remove the CF while the screen is dark between tests.

| Order | Mode | PCFR | CF |
|---|---|---|---|
| 1 | Deep | 7 | powered |
| 2 | Standby | 7 | ATA STANDBY IMMEDIATE |
| 3 | Sharp-bus | 1 | powered |
| 4 | CF-off | 7 | clear CPR 0x83 |
| 5 | CF-off+bus | 1 | clear CPR 0x83 |

Each 600 s measurement needs its own successful 10 s RTC cycle. The
ten sleeps total 3050 s. Unsupported ATA PM is recorded as a skipped
case. Any other error stops the run. Check logs/w24.log. A final BEGIN
means no durable result for that cycle. A missing log does not establish
that any suspend was attempted. Compare raw ADC changes only within this
RAM build. A single sample per condition cannot establish current draw.

Between checkpoints, only the read-only raw wd0d descriptor remains
open. PID 1 compares sector zero to its original RAM copy, mounts wd0e
to append the record, fsyncs and unmounts before requesting STR. The
kernel checks md root, wd open masks and a frozen ATA queue. The two
socket experiments restore the original CPR, wait for power, pulse reset
and poll READY before the existing COR repair and ATA IDENTIFY check.
Blockers 33–36 indicate socket/PCFR preconditions, CPR readback,
READY timeout and root/open-mask guard respectively. Readback confirms
a controller request only. Electrical isolation requires measurement.

Build the separate QEMU simulation with the same script argument QEMU,
then run `python3 -m tests.w24_boot`. Only the QEMU ramdisk simulates
sleep and ADC. It exercises boot, real snapshot I/O and FAT unmount.

### W25 · SD reference without CF

Boot the C860 into the original Sharp Linux without a CF. Insert the FAT16
SD, disconnect AC and keep the lid open. In Terminal run `su`, then
`sh /mnt/card/w25.sh`. No installer is required. The existing Sharp S07
autoboot checks CF only. W25 uses zboot's explicit kernel path on SD.
The launcher copies the loader and module into /tmp and makes no permanent
change to Sharp Linux. Power off normally before changing cards.

The kernel mounts the embedded md0a image. It requires ld0, powered SD,
card detect and no wd0. A refusal here is blocker 37. No power cycling of
the SD slot is attempted. The SD remains powered for the Deep reference.
Only the diagnostic builds enable MBR wedge discovery and use PIO for SD.
The QEMU overlay additionally inverts SD detect on GPIO9 to match spitz.
A FAT dk0 on ld0, unchanged volume boot sector and data/w25/id.txt signature
are required for journal writes. Each append is synced and unmounted before
sleep. Look for a 10 s qualification and two 600 s samples in data/w25/test.log.
If STOP appears, photograph the screen. A final BEGIN without PASS may
mean that SD access failed after wake. No ADC result can be inferred then.

Build on the case-sensitive volume with
`STR_SRC=/path/to/src bash scripts/build_w25.sh C860_W100`.
The staging helper `python3 scripts/w25_card.py "/Volumes/NO NAME"` expects
the verified Sharp zboot and patched zbsdmod.o from build/fat. It adds files
without repartitioning. Run again with --verify to compare the files.
For tests build the QEMU variant and run `python3 -m tests.w25_boot`.
The test uses a generated SD snapshot, no CF, simulated STR and real
NetBSD partition discovery, FAT checks and writes.

Use `python3 scripts/w25_compare.py path/to/w24.log path/to/test.log`
for complete runs. Compare against W24 Deep only, with similar initial
charge, temperature and no peripherals. One CF observation and two SD
observations can screen for a large difference. Repeat to confirm a small
effect. This comparison covers sleep with an installed card. It cannot
predict desktop speed or certify safe resume with a mounted SD root.

### W25.1 · Bootstrap via CF, then remove CF

The stock Sharp ROM reported CMD18 FIFO timeouts on the 2 GB SD and
could not read sector zero. Boot the new RAM kernel from CF with the W25
SD already inserted. The first W24 card return still had w24.once and
no logs/w24.log. There is no W24 baseline measurement from that return.

Build W25 for C860 again and run tests/w25_loader.py. On a W24 CF with
space for the new kernel run `python3 scripts/w25_bridge.py CARD`, then
verify with --verify. Keep the W25 data directory on SD. The helper
moves a pending w24.once to w24.hold and arms w25.go. The Sharp launcher
consumes this marker once. W21 remains the next normal boot. To schedule
W24 separately later, remove the SD before the CF reference and restore
the held marker to w24.once while the card is on the host.

On an already running Sharp desktop use `su` then `sh /mnt/cf/go.sh`.
The launcher syncs before handing off to the RAM kernel. The private C860
build declines PCMCIA ATA attachment, so CF never becomes a NetBSD disk.
Remove only CF at the **REMOVE CF NOW** prompt within five minutes.
Keep the lid open and AC disconnected. The init waits for three consecutive
empty readings from SCOOP. Each STR request checks the slot again.
If the status is unknown, wait for shutdown. The SD report remains
data/w25/test.log. The emulator simulates switch bounce and timed sleep,
not the real C860 slot or the Sharp Linux stage.

### W26 paired RAM test

On C860 W25.1 read the FAT before sleep, then ld0 timed out after the
first successful RTC wake. W26 tests controller recovery independently
of the STR result. Build with `bash scripts/build_w26.sh C860_W100`.
With the previous W25.1 build still present, `python3 scripts/w26_card.py CF SD`
backs up the installed W25.1 bridge under build/w26, replaces that kernel
and arms one boot. Use the same command with `--verify` for readback.
W21 is the default afterwards. Leave W24 on hold.

Start with both cards, battery charged, AC disconnected, lid open.
On an already running Sharp desktop use `su` then `sh /mnt/cf/go.sh`.
Follow the prompts in order, pulling the entire SD adapter when prompted.

1. REMOVE CF NOW within 5 minutes. Keep CF out throughout.
2. REMOVE SD NOW within 15 minutes after the first series.
3. INSERT SD NOW within 15 minutes after the second series. Use the same SD.
   Take a photo of the table if saving fails. Wait for shutdown.

Each series runs 10, 600 and 600 seconds. Each has its own short RTC
qualification. The empty test requires SD detect clear, power off and
ld0/dk0 detached. Low battery, AC or unexpected wake can stop the run.
PID 1 unmounts FAT before sleep and card handling. It restores MMC host
registers, checks a raw sector and requests driver detach and rediscovery
on failure. The journal stays in RAM between checkpoints. Unsaved rows
are lost on power loss. Check data/w26/test.log for MMC errors even when
all sleeps pass. Compare raw ADC changes across the two long pairs.
Short samples include wake overhead and battery voltage relaxation.
They cannot establish current in mA or overnight autonomy.

Build the QEMU target with `bash scripts/build_w26.sh QEMU` then run
`python3 -m tests.w26_boot` and `python3 tests/w26_loader.py`.
The VM exercises md0 and a disposable FAT disk. It simulates slot changes,
MMC recovery, a failed checkpoint and STR. Real pin levels, hotplug and
current consumption require hardware validation.

### W27 diskless reference

W26 woke for its first 10 s interval but the first raw SD read timed out.
The subsequent re-enumeration failed during card removal. This does not
isolate a media defect. W27 keeps GPIO33 low at attach and skips the SD
bus. The RAM root has only a console device. PID 1 checks both physical
slots and the SD supply before sleep and after resume. Only empty-slot
requests are accepted. Power gating and RTC qualification still apply.

Build both targets with `bash scripts/build_w27.sh C860_W100` and
`bash scripts/build_w27.sh QEMU`. Test via `python3 -m tests.w27_boot`
and `python3 tests/w27_loader.py` with the prior W26 build available.
The simulator exercises diskless boot with mocked slot, power and RTC data.
Use `python3 scripts/w27_card.py CF` on a completed W26 card and append
`--verify` for readback. The installer archives W26 locally before replacing
it. The next invocation of zboot selects W27 once, then defaults to W21.

Start on battery with CF only and lid open. On an already running Sharp
desktop use `su` then `sh /mnt/cf/go.sh`. At REMOVE CF NOW pull the CF
within five minutes and leave both slots empty. A 10 s qualification
precedes three 600 s sleeps. Photograph the table within five minutes
before automatic poweroff, including any STOP result. There is no disk
log. The ADC delta spans the long samples including brief wakes. Compare
at similar starting charge and temperature before drawing conclusions.

### W28 diskless survey

W27 on C860 passed 4/4, with ADC 210 to 208 in 1800 seconds.
W28 uses the same diskless setup and a fixed sequence shared by PID 1
and the kernel. Build C860_W100 and QEMU via scripts/build_w28.sh.
Run make test-policy, python3 -m tests.w28_boot and python3 tests/w28_loader.py.
With the W27 build available, python3 scripts/w28_card.py CF backs up
the installed W27 and arms W28 once. Append --verify to check readback.

Boot with CF only, charged battery, AC and remote unplugged, lid open.
If Sharp is already running use su then sh /mnt/cf/go.sh. Pull CF within
five minutes of REMOVE CF NOW and leave both slots empty. Allow 4900 s
of sleep plus transition time. Photograph DONE or STOP within ten minutes.
No disk log survives shutdown. A hard hang can lose the entire run.

Eight 600 s samples bracket the interventions with Deep A and Deep B.
PXA gates UART, SSP and MMC clocks. GPIO combines keyboard strobes and
remote pull-up. Bus tests PCFR 1 with both slots empty. VRAM tests W100
memory sleep. +PLL adds PLL shutdown. Panel+PXA combines panel shutdown,
VRAM, PLL and peripheral gating. Ten 10 s checks include the required
panel qualification sequence. Each resume checks a 1 MiB SDRAM pattern
and MDREFR readback after restore. Refresh timings stay unchanged.
Blocks 38 and 39 indicate MDREFR and sequence or slot verification errors.
The RAM check tests retention only. ADC differences of one or two counts
can reflect rounding or drift. The survey screens for large effects.
QEMU simulates power telemetry and RTC events.

## W29 и W30. Восстановление W100 на SL-C860

Оба ядра работают только из md0. Запуск W30 включает W29, отдельный
запуск W29 нужен только для диагностики. Обычное ядро не получает доступ
к этим режимам. Регистры сверены с локальными исходниками Sharp и
Linux, см. [сравнение режимов](SHARP_SLEEP.md).

**На железе ещё не проверено.** Возможны чёрный экран и зависание.
Убрать SD, зарядить аппарат, отключить адаптер, оставить крышку открытой.
Извлечь CF только по строке RAM ready. REMOVE CF NOW. Не вставлять
карты во время опыта. Итог сфотографировать в течение 10 минут.
Записи журнала на диск нет. Если появился обычный Sharp Linux,
после установки пакета на CF можно из root запустить sh /mnt/cf/go.sh.

W29 проверяет известную конфигурацию VGA, останавливает 2D, сохраняет
0x160000 байт VRAM и параметры дисплея, выключает панель и выполняет
программный сброс. Адрес сброса равен 12 байтам от начала CFG, так как
Sharp и Linux считают смещение 6 в элементах u16. Восстанавливаются
интерфейс, GPIO, тактовые частоты с исходной калибровкой, SDRAM и
развёртка. Проверяются счётчик PLL, две цветные заливки за границей
экрана, все слова восстановленной VRAM и свежее кадровое прерывание.
Результат W29 не засчитывается как пробуждение по RTC. Один зелёный
импульс после проверки означает успех. При необратимой ошибке
восстановления вместо обращения к консоли ядро пытается подать сигнал
и выключиться. Число зелёных вспышек соответствует этапу отказа.

| Вспышки | Этап |
|---|---|
| 2 | Сброс или идентификатор чипа |
| 3 | PLL или тактовые частоты |
| 4 | Контроллер видеопамяти |
| 5 | Регистры дисплея |
| 6 | Аппаратная заливка |
| 7 | Сравнение видеопамяти |

Сигнал возможен только если процессор продолжает выполнять код.
Отсутствие изображения при исправных регистрах можно заметить только
визуально. Block 40 означает таймаут кадрового прерывания.

W30 после W29 проводит пять проб по 10 с. Последовательно проверяются
панель, панель с VRAM и PLL, контроль с отключением части часов PXA,
полный сон W100 по Sharp и вариант с дополнительным отключением линий
LCD и памяти по Linux. Длинная серия начинается только после всех проб.
Порядок замеров по 600 с — Control, Sharp, Linux, Linux, Sharp, Control.
Все три используют одинаковый режим PXA. Суммарное время сна 3650 с,
плюс загрузка и проверки. При раннем пробуждении или ошибке серия
прерывается. Сравнивать суммы двух падений ADC по каждому режиму,
включая отрицательные значения. Разница в один код требует повтора.
Это скрининг, для подтверждения использовать длинный A/B/B/A или амперметр.

Сборка и проверки из корня проекта с настроенным STR_SRC и тулчейном

```sh
for n in 29 30; do
    bash scripts/build_w$n.sh C860_W100
    bash scripts/build_w$n.sh QEMU
done
make test-policy
python3 -m tests.w28_boot 29 30
python3 -m tests.w30_loader
```

Для теста загрузчика требуется исходный артефакт W28 этой карты.
Установщик scripts/w30_card.py принимает путь к FAT завершённой W28,
по умолчанию выбирает W30, поддерживает --version 29 и --verify.
Создаёт проверенную копию W28 на Mac до замены, освобождает место
за счёт старого ядра только при нехватке места. Маркер одноразового
запуска расходуется перед xboot. Следующая загрузка возвращается к W21.
QEMU имитирует показания и проверяет сценарий PID 1. Модель регистров
проверяет последовательность и обработку отказов, электрические параметры
и фактическое потребление требуют C860.

### W30 CF AUTO с установленной картой

Отдельная сборка RETTYX_W30CF. В отличие от базового теста W30,
**оставить CF в слоте до выключения**. SD убрать до загрузки, адаптер
отключить, крышку оставить открытой. Проверить надпись KEEP CF INSERTED.
При возврате в Sharp Linux с уже запущенным рабочим столом выполнить
из root `sh /mnt/cf/go.sh`. Маркер w30.go расходуется до передачи
управления ядру. Следующий холодный запуск возвращает W21.

Корень в md0. При активном питании CF ядро проверяет отсутствие
смонтированных разделов wd0 перед каждым сбросом или сном. После сна
проверяется восстановление ATA. До и после каждого шага PID 1 сверяет
MBR, монтирует FAT для записи logs/w30cf.log, сбрасывает данные и
отмонтирует том. При отказе восстановления CF последняя запись BEGIN
помогает определить этап. Сумма интервалов сна 3650 секунд. После
успеха выключение через 15 секунд, при штатной остановке через 90 секунд.
Сравнивать профили внутри этой серии, так как карта остаётся под питанием.

Сборка через `bash scripts/build_w30cf.sh C860_W100` и аналогично QEMU.
Проверки `python3 -m tests.w30cf_boot` и `python3 -m tests.w30_loader`.
Установка поверх ожидающей запуска W30 через scripts/w30cf_card.py с путём
к FAT. Перед заменой сохраняются исходные файлы на хосте. Опция --verify
проверяет карту до первого запуска.

#### W30 CF AUTO r2

На C860 первый запуск остановился до сброса W100 на этапе 1 с кодом
27 и EINVAL. Счётчики PLL и число ошибок VRAM оставались равны −1,
то есть ещё не измерялись. Первая версия не записала причину несовпадения.
В r2 строка W100 veto показывает маску cold_config и имена регистров.
Биты 0–11 совпадают с W18.1, старшие биты 12–15 обозначают CFG_BASE,
CLK_PIN, POWER и PITCH. Значения до восстановления экрана сохраняются
в logs/w30cf.log. Пороговые значения и запрет сброса сохранены.

Для проверки отказа собрать scripts/build_w30cf.sh QEMU_VETO и выполнить
`python3 -m tests.w30cf_boot --veto`. Несовпадение CFG_BASE искусственное,
фактическая причина на C860 пока не определена.

#### W30 CF AUTO r3

На C860 r2 зарегистрировал только бит 12 (CFG_BASE). Три байта CFG
читались как нули при исправном доступе к банку регистров на +0x10000.
Причина нулевого чтения пока неизвестна. Для этого сочетания и только
при совпадении идентификатора, PIN, POWER, GRAPH, IO, PERF, BIST и
остальных проверок VGA r3 восстанавливает REG_BASE, INTF_CNTL и
CPU_DEFAULTS значениями 01, 11, 0e по w100_hw_init из Sharp Linux.
Выбор этого пути виден как defaults=1. Контроль reset_pitch берётся
после команды сброса, до восстановления параметров VGA. Если остался
шаг 1280 байт или прочитаны все единицы, программа восстанавливает
экран и останавливается с блокировкой 41. Изменение шага само по себе
не доказывает сброс всех блоков. Установка на завершённую r2 через
scripts/w30cf_card.py с ключом --retry-r2.

### W31 CF AUTO — два часа сна на NetBSD

Linux L2 на C860 прошёл 13/13, за 7200 секунд замера ADC остался
213 → 213. W31 проверяет совместный эффект отключения питания CF,
PCFR=1 и полного цикла W100 по схеме Linux из W30. Маска CKEN остаётся
от trial 13. Разделить вклад этих изменений по одному прогону нельзя.
ADC отражает напряжение под нагрузкой, точного расхода в мА·ч он не даёт.

Сборка и проверка из корня проекта при наличии тулчейна, исходников,
образа CF и сохранённых сборок Linux L1/L2

    bash scripts/build_w31.sh C860_W100
    bash scripts/build_w31.sh QEMU
    REUSE30CF=yes bash scripts/build_w31.sh QEMU_VETO
    REUSE30CF=yes bash scripts/build_w31.sh QEMU_LOST
    make test-policy
    python3 -m tests.w30cf_boot --w31
    python3 -m tests.w30cf_boot --w31 --veto
    python3 -m tests.w30cf_boot --w31 --lost
    python3 -m tests.w31_loader

QEMU имитирует показания STR и отказ CF. Запись на FAT и размонтирование
выполняет настоящий PID 1 в гостевой системе со снимком диска.

Установка на карту с завершённым L2 командой
`python3 scripts/w31_card.py "/Volumes/ZAURUS 1"`. Повторить с
`--verify` перед извлечением. При нехватке места установщик переносит
совпадающие с локальной сборкой linux.l1 и linux.l2 в build/w31/prior-*,
проверяя копии. Журналы и W21 остаются. Маркер w31.go расходуется до
xboot. Следующий холодный старт возвращает W21. Из рабочего стола Sharp
можно повторно запустить W31 под root через `sh /mnt/cf/go.sh`.

Использовать заряженный C860 без SD и зарядки. Оставить крышку открытой
и CF в слоте. Сначала идут сброс W100 без сна, затем три цикла по 10 с
для панели, холодного старта и комбинированного режима. Только после них
начинаются 12 интервалов по 600 с с пробуждением по RTC. Система работает
из md0. PID 1 сохраняет BEGIN и результат в logs/w31.log с fsync и
размонтированием. Ядро проверяет открытые разделы и останавливает очередь
ATA перед отключением питания слота. После возврата исходного CPR проверяет
READY и идентификацию диска. Перед новой записью PID 1 сверяет MBR.
При потере карты запись прекращается, в журнале может остаться только
BEGIN последнего шага. При STOP сфотографировать экран. Выключение через
15 с после успеха или 90 с после ошибки, если управление вернулось PID 1.
Для успешного прогона нужны SUMMARY PASS 16/16 и measured_s около 7200.

### W32 CF root — ночной тест с рабочим столом

W31 на C860 прошёл 16/16. За 7200 с ADC изменялся между 215 и 216,
крайние значения 215 → 215. Все 13 циклов отключения CF завершились
с восстановлением CPR 80c2 → 8040 → 80c2, без ошибок диска.
У Linux L2 за 7200 с было 213 → 213. По этим данным нельзя определить
ток или гарантировать такой же результат с работающим рабочим столом.

W32 загружает обычный корень wd0a и X11. Для одноразовой проверки
обновляются pda_home и power_lab. Они остаются на системе и после
возврата к W21. Скрипт установки рассчитан на завершённую W31 и
переносит проверенное ядро W31, копии старого загрузчика и журналов
в build/w32/prior-*. Это не резервная копия всей карты.

    bash scripts/build_w32.sh
    bash scripts/build_w32_apps.sh
    make test-policy
    python3 -m tests.w32_loader
    LAB_W32=full python3 -m tests.power_lab
    LAB_W32=fault python3 -m tests.power_lab
    python3 scripts/w32_card.py "/Volumes/ZAURUS 1"
    python3 scripts/w32_card.py "/Volumes/ZAURUS 1" --verify

На тестовой CF без незаменимых данных выполнить холодный старт без SD
и зарядного устройства. Крышку оставить открытой, CF не извлекать.
Загрузчик расходует w32.go и создаёт w32.start. Рабочий стол принимает
маркер только при hw.str.lab_version=32 и переименовывает его в w32.used
перед запуском Power Lab. Первый отсчёт 70 с даёт завершиться проверке
FAT при загрузке. Любая клавиша во время отсчёта отменяет запуск.

После сброса W100 без сна и трёх проверок по 10 секунд идут 48 циклов
по 600 секунд. На каждом шаге приложение синхронизирует BEGIN в
/exchange/logs/w32.log. Ядро требует открытыми только разделы a и e,
приостанавливает FFS, проверяет завершение операций wd и замораживает
очередь ATA. При отключении питания CF и невозможности вернуть READY,
настройку сокета или доступ к диску возможна аварийная остановка
системы до разморозки FFS. Последней записью может остаться BEGIN.
Риск потери данных при аппаратном сбое сохраняется.

После возврата Power Lab синхронизируется с X, проверяет файл в
/var/tmp и сохраняет измерения на FAT. Успех — SUMMARY PASS 52/52
и measured_s около 28800. После отчёта через 20 с запрашивается штатное
выключение. Следующий старт — W21. Для повседневного сна W32 не
предназначено. QEMU проверяет обновление, автозапуск, X и журналы
на копии образа с имитацией STR. Физическое восстановление корневой
карты и расход энергии проверяются только на C860.

### W33 Stable — повседневный сон на SL-C860

W32 прошёл на C860 52/52, включая 48 длинных циклов общей
продолжительностью 28 848 с. ADC 215 → 213. Все 49 отключений CF
сопровождались готовностью карты после пробуждения. Счётчики повторов
и потерь прерываний остались нулевыми. Это не измерение тока.

W33 использует последовательность W32 с обычными запросами сна.
Power Lab и ночная серия не запускаются. На батарее без SD при закрытии
крышки (обычно 3 с), коротком нажатии Power или простое (обычно 300 с)
pda_idle начинает сеанс. Пороговые значения из настроек сохраняются.
Первый цикл Deep длится до 10 с, после пробуждения от RTC каждый
следующий длится до 600 с. При автоматическом сне после обслуживания
RTC система снова засыпает. При открытии крышки для немедленного
пробуждения коротко нажать Power. Команда S в меню питания по-прежнему
выполняет отдельный сеанс по таймеру.

Power Center открывается клавишами C, затем 5. Клавиша T перебирает
15, 30, 60, 120 минут и отключение таймера. Файл /var/db/pda-w33-minutes
отсутствует по умолчанию, что отключает выключение по длительности сна.
При включённом таймере перед выключением сохраняется список приложений
и поддерживаемых документов. На W21 действует своя настройка. Защита
при низком заряде и выключение при бездействии вне сна сохраняются.

Для Deep нужны профиль C, штатный режим CF Auto, пустой SD-слот,
VGA и отсутствие ошибок диска. Сохраняются проверки очереди ATA,
остановка FFS, восстановление сокета, тест видеопамяти и проверка
контроллера W100. Работа с SD во сне не поддерживается. При невозможности
восстановить системный диск возможна аварийная остановка. Перед первым
испытанием сохранить документы. После сна проверить звук, ввод, работу
открытых приложений и запись файла. Диагностика — pda-power,
pda-power sleep и sysctl hw.str.

Сборка и проверка из рабочей копии с NetBSD 10.2 и предыдущими сборками

    bash scripts/build_w33.sh
    make test-policy
    python3 -m tests.w33_keys
    python3 -m tests.home_key --windows
    python3 -m tests.w33_loader
    TEST_STR_VERSION=33 python3 -m tests.auto_sleep
    TEST_STR_VERSION=33 python3 -m tests.sleep_shutdown
    python3 -m tests.str

Тесты spitz используют отдельное ядро QEMU и имитируют ввод C860 и RTC.
На железе W33 надо отдельно проверить раннее пробуждение по Power и
повторный сон после закрытия крышки.

Установка на карту после успешного W32

    python3 scripts/w33_card.py "/Volumes/ZAURUS 1"
    python3 scripts/w33_card.py "/Volumes/ZAURUS 1" --verify

В build/w33/prior-* сохраняются ядра W21 и W32, журнал W32 и скрипты
загрузки. На CF остаётся W21. При первом старте w33.go переименовывается
в w33.try. Обновление из inbox/update устанавливает рабочий стол, приложения,
службу питания и скрипт обмена с CF. После отрисовки рабочего стола pda_home на W33 переименует
w33.try в w33.ok для постоянной загрузки W33. Без подтверждения на
следующем холодном старте выбирается W21. Для ручного возврата к W21
создать на FAT пустой файл W33.OFF. После удаления файла подтверждённая
W33 снова будет выбираться по умолчанию. Для повтора неподтверждённой
загрузки выполнить sh /mnt/cf/go.sh из терминала Sharp под root.
