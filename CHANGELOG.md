## v0.1.5

> [v0.1.5](https://github.com/Weegley/TinyHotspot/releases/tag/v0.1.5)

### What's new

- The portable EXE is about 26 KB (26112 bytes), including the updater.
- Starting with 0.1.5, TinyHotspot remembers the SHA-256 of the last build that triggered a rollback. Background checks skip it and manual checks show a warning. A fixed build with the same version number and a different SHA-256 is offered as usual.

### Что нового

- Один EXE со встроенным обновлением занимает около 26 КБ (26112 байт).
- Начиная с 0.1.5 TinyHotspot запоминает SHA-256 последней сборки, вызвавшей откат. Фоновая проверка пропускает её, а ручная показывает предупреждение. Исправленную сборку с тем же номером версии и другим SHA-256 программа предложит как обычно.

## v0.1.4

> [v0.1.4](https://github.com/Weegley/TinyHotspot/releases/tag/v0.1.4)

### What's new

- The portable EXE is about 25 KB (25088 bytes), including the updater.
- When updating **from 0.1.4 or later**, TinyHotspot waits for the new tray app to confirm startup. If it cannot start or exits with an error before confirmation, the updater restores and restarts the previous EXE under the same name. The sign-in preference is preserved.
- A normal exit does not cause a rollback. Monitoring stops after 90 seconds without terminating a running app. Earlier updaters, including 0.1.3, cannot monitor the first upgrade to 0.1.4.

### Что нового

- Один EXE со встроенным обновлением занимает около 25 КБ (25088 байт).
- При обновлении **с версии 0.1.4 и новее** TinyHotspot ждёт подтверждения запуска. Если новая программа не запустится или аварийно завершится до подтверждения, обновлятор вернёт и запустит предыдущий EXE под тем же именем. Настройка автозапуска сохранится.
- При штатном выходе отката нет. Через 90 секунд наблюдение заканчивается, работающая программа остаётся открытой. При переходе с 0.1.3 на 0.1.4 обновлением ещё управляет старая версия без этой защиты.

## v0.1.3

> [v0.1.3](https://github.com/Weegley/TinyHotspot/releases/tag/v0.1.3)

### What's new

- The portable EXE is about 23 KB (23040 bytes), including the updater.
- You can move or rename the EXE. Launch it from the new location to refresh its startup entry. If you disabled **Start at sign-in** in the tray, it stays off.
- After the first successful hotspot check, TinyHotspot removes old update backups for the running EXE, including earlier releases. Renamed copies in the same folder keep their own backup history until they run.

### Что нового

- Один EXE со встроенным обновлением занимает около 23 КБ (23040 байт).
- После переноса или переименования запустите EXE из новой папки. Путь в автозагрузке обновится. Если вы отключили **Автозапуск** в трее, он останется выключенным.
- После первой успешной проверки хот-спота TinyHotspot удаляет накопившиеся резервные копии всех предыдущих версий запущенного EXE. Копии программы с другим именем в той же папке очищают свою историю отдельно.

## v0.1.2

> [v0.1.2](https://github.com/Weegley/TinyHotspot/releases/tag/v0.1.2)

### What's new

- The portable EXE is about 22 KB (22016 bytes), including the updater.
- After an update, TinyHotspot removes the temporary backup after the first successful hotspot status check, normally 15 seconds after restart. If you exit earlier, the backup stays until a successful check.
- TinyHotspot also cleans up the old backup left by the update from 0.1.0 to 0.1.1. It checks the product name, original filename and version before deletion.

### Что нового

- Один EXE со встроенным обновлением занимает около 22 КБ (22016 байт).
- После обновления TinyHotspot удаляет временную копию при первой успешной проверке хот-спота, обычно через 15 секунд после перезапуска. Если закрыть программу раньше, копия останется до успешной проверки.
- Программа также убирает копию, оставшуюся от обновления с 0.1.0 до 0.1.1. Перед удалением проверяет название программы, исходное имя файла и версию.

## v0.1.1

> [v0.1.1](https://github.com/Weegley/TinyHotspot/releases/tag/v0.1.1)

### What's new

- The portable EXE is about 21 KB (20992 bytes), including the updater.
- If the update check or download times out, loses the connection, receives an incomplete response or encounters a temporary server error, TinyHotspot tries once more after one second.
- Manual checks now show the failed request and error code. The latest transfer error is saved locally, even if the retry succeeds.

### Что нового

- Один EXE со встроенным обновлением занимает около 21 КБ (20992 байт).
- При тайм-ауте, обрыве соединения, неполном ответе или временной ошибке сервера TinyHotspot через секунду повторяет проверку или загрузку один раз.
- При ручной проверке видны этап сбоя и код ошибки. Последняя ошибка передачи сохраняется на компьютере, даже если повторная попытка прошла успешно.

## v0.1.0

> [v0.1.0](https://github.com/Weegley/TinyHotspot/releases/tag/v0.1.0)

### What's new

- Start Windows Mobile Hotspot at sign-in. TinyHotspot waits for the network and restarts the hotspot if Windows turns it off.
- Use the tray menu to see the connected device count, stop or start sharing, and open Windows hotspot settings. The menu follows the Windows display language (English or Russian).
- Check GitHub Releases weekly or on demand. Updates require confirmation and are checked against the published SHA-256 and file version.

### Что нового

- TinyHotspot включает мобильный хот-спот при входе в Windows, ждёт готовности сети и восстанавливает раздачу, если Windows её отключила.
- В меню трея можно посмотреть число подключённых устройств, выключить или включить раздачу и открыть параметры хот-спота Windows. Язык меню зависит от языка интерфейса Windows (русский или английский).
- Проверка обновлений на GitHub выполняется раз в неделю или вручную. Перед установкой TinyHotspot запрашивает подтверждение и проверяет SHA-256 и версию файла.
