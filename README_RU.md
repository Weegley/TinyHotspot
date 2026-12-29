# TinyHotspot

[![Build and Release](https://github.com/Weegley/TinyHotspot/actions/workflows/WindowsRelease.yml/badge.svg)](https://github.com/Weegley/TinyHotspot/actions/workflows/WindowsRelease.yml)
[![Release](https://img.shields.io/github/v/release/Weegley/TinyHotspot)](https://github.com/Weegley/TinyHotspot/releases/latest)
[![MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

[English](README.md) · **Русский** · [Сайт](https://weegley.github.io/TinyHotspot/ru/)

**Всего 21 КБ.** Один EXE без установки включает раздачу Wi-Fi при входе в Windows и восстанавливает её, если система отключила хот-спот. Число подключённых устройств видно в трее. Работает в Windows 10 и 11 x64. Нужен адаптер Wi-Fi с поддержкой мобильного хот-спота.

**[Скачать TinyHotspot.exe](https://github.com/Weegley/TinyHotspot/releases/latest/download/TinyHotspot.exe)** · [История изменений](CHANGELOG.md) · [Все версии](https://github.com/Weegley/TinyHotspot/releases)

![Меню в трее с примером числа подключённых устройств](docs/screenshots/menu-ru.png)

## Как пользоваться

1. Задайте имя сети и пароль в разделе **Параметры → Сеть и Интернет → Мобильный хот-спот**.
2. Сохраните `TinyHotspot.exe` в личной папке, куда только вы можете записывать файлы и запустите. Раздача начнётся сразу. **Автозапуск** включён по умолчанию.
3. Нажмите значок в трее, чтобы увидеть число устройств и меню. **Выключить хот-спот** приостанавливает восстановление раздачи до ручного включения или перезапуска программы. **Выход** не меняет состояние хот-спота.

При запуске программа делает до 10 попыток с интервалом 30 секунд. После включения проверяет состояние каждые 15 секунд и при отключении делает до трёх попыток восстановления. В русской версии Windows меню на русском языке, в остальных случаях — на английском.

## Обновление и удаление

Программа проверяет GitHub Releases раз в неделю или по команде **Проверить обновления**. После подтверждения она скачивает EXE, проверяет SHA-256 и версию файла, сохраняет предыдущую копию рядом и перезапускается. Для ручной установки достаточно `TinyHotspot.exe`.

При временном сбое программа повторяет запрос один раз через секунду. В `HKCU\Software\TinyHotspot\LastUpdateError` сохраняются время последней ошибки передачи в UTC, тип файла, номер попытки и код ошибки.

Чтобы удалить программу, отключите **Автозапуск**, выберите **Выход** и удалите EXE и резервные копии.

## Сборка и выпуск

Запустите `build.cmd`. Нужны Visual Studio 2022 или новее, инструменты C++ для x64 и Windows SDK. Команда `build.cmd test` также запускает автономные тесты обновления. Программа использует Win32 и WinRT без CRT.

Для выпуска повысьте версию в [version.h](version.h) и добавьте двуязычный раздел в [CHANGELOG.md](CHANGELOG.md). При отправке кода в `main` [GitHub Actions](.github/workflows/WindowsRelease.yml) соберёт EXE, опубликует его вместе с манифестом обновления и добавит ссылку на релиз в историю изменений.

Идея взята из [AutoSpot](https://github.com/data-seek/AutoSpot).
