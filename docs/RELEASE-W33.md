## 1.0.1 · Terminal

Run `rettyfetch` to see the device, memory usage including cache, battery and uptime. Output uses plain text when redirected. The W33, W21 and recovery kernels now omit the build account, hostname, directory and timestamp from `uname -a`.

Команда `rettyfetch` показывает модель КПК, занятую память с учётом кеша, заряд батареи и время работы. При записи в файл цвет отключается. На W33, W21 и резервном ядре `uname -a` больше не показывает имя пользователя, компьютер, каталог и время сборки.

## Desktop 3.2 · W33

**Close the lid on battery power, then press Power to pick up where you left off.** W33 is now the default kernel for the Sharp Zaurus SL-C860. Leave SD out and keep CF inserted. The default lid delay is three seconds. Use **C → 5** to review the power profile, timers and last wake event.

- The bottom bar now switches between Home, Personal, Favorites, Tools and Running. Open **Pen** with **P → 7** or **D**, and **Books** with **P → 8** or **L**.
- Use **−** to minimize and **×** to close. **C → 3** opens Session Manager. Save the app list with **S** and reopen individual apps from **R** after reboot. Save documents and game progress separately.
- Terminal has tabs and shell completion. **Ctrl+T** opens a tab, **Ctrl+N/P** switches tabs and **Tab** completes a command.
- The public image includes Freedoom and a diagnostic NES ROM. Bring your own game data for Fallout and NES games.

### First boot and recovery

Back up the entire CF card before writing the image. The first boot can power off after expanding the filesystem. Power on again. A successful desktop launch creates `w33.ok` on FAT. After two unconfirmed attempts the launcher selects W21. Create `W33.OFF` for W21 or `W21.OFF` for the standard kernel. To retry W33, remove both flags and run `sh /mnt/cf/go.sh` as root in Sharp Linux.

W33 sleep and wake were tested on an SL-C860 using an upgraded card. The new menu and fresh public image were tested in QEMU, which emulates a different Zaurus. A clean install on hardware remains to be checked. If the screen stays white after a rapid lid cycle, press Home.

## Что нового в reTTYx Z860 1.0

**Сон с сохранением сеанса в памяти теперь доступен в публичном образе.** На батарее закройте крышку на три секунды. Чтобы разбудить КПК, откройте крышку и нажмите Power. Для сна оставьте слот SD пустым. CF можно извлекать только после выключения.

- В нижней панели пять разделов. В «Личном» появились «Перо» (**P → 7** или **D**) и «Книги» (**P → 8** или **L**).
- **−** сворачивает окно, **×** закрывает. В менеджере приложений (**C → 3**) нажмите **S**, чтобы запомнить список программ. После перезагрузки нажмите **R** в менеджере и выберите приложение. Документы и игровой прогресс сохраняйте отдельно.
- **C → 5** открывает профили питания, таймеры и сведения о последнем пробуждении. В терминале **Ctrl+T** создаёт вкладку, **Ctrl+N/P** переключает вкладки, **Tab** дополняет команду.
- В комплекте есть Freedoom и диагностический ROM для NES. Игровые данные Fallout и собственные ROM добавляются отдельно.

### Установка и восстановление

Перед записью сохраните копию CF. При первом запуске система может выключиться после расширения раздела. Включите КПК ещё раз. Успешный старт рабочего стола создаёт файл `w33.ok` на FAT. После двух неподтверждённых попыток загрузчик выберет W21. Для ручного отката создайте на FAT файл `W33.OFF` для W21 или `W21.OFF` для обычного ядра. Чтобы снова запустить W33, удалите оба файла и выполните `sh /mnt/cf/go.sh` от root в штатном Linux.

Сон и пробуждение W33 проверены на SL-C860 с обновлённой картой. Новое меню и чистый образ проверены в QEMU. Чистую установку на самом КПК ещё предстоит проверить. Если после быстрого открытия крышки появится белый экран, нажмите Home.
