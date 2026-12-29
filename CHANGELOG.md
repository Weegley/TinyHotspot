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
