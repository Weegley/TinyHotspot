# TinyHotspot

[![Build and Release](https://github.com/Weegley/TinyHotspot/actions/workflows/WindowsRelease.yml/badge.svg)](https://github.com/Weegley/TinyHotspot/actions/workflows/WindowsRelease.yml)
[![Release](https://img.shields.io/github/v/release/Weegley/TinyHotspot)](https://github.com/Weegley/TinyHotspot/releases/latest)
[![MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

**English** · [Русский](README_RU.md) · [Website](https://weegley.github.io/TinyHotspot/)

Guides: [How to start Windows Mobile Hotspot automatically at sign-in](https://weegley.github.io/TinyHotspot/mobile-hotspot-autostart/).

**Just <!--tinyhotspot-size-->26<!--/tinyhotspot-size--> KB.** One portable EXE starts Windows Mobile Hotspot automatically at sign-in and restores sharing if Windows turns it off. Check the connected device count in the tray. Works on Windows 10 and 11 x64. Requires a Wi-Fi adapter that supports Mobile Hotspot.

**[Download TinyHotspot.exe](https://github.com/Weegley/TinyHotspot/releases/latest/download/TinyHotspot.exe)** · [Changelog](CHANGELOG.md) · [Releases](https://github.com/Weegley/TinyHotspot/releases)

![Tray menu with a sample device count](docs/screenshots/menu-en.png)

## Usage

1. Set the network name and password in **Settings → Network & internet → Mobile hotspot**.
2. Save `TinyHotspot.exe` in a personal folder only you can write to and run it. Sharing starts immediately. **Start at sign-in** is enabled by default.
3. Click the tray icon for the device count and controls. **Stop hotspot** pauses automatic restarts until you start sharing or relaunch the app. **Exit** leaves the hotspot in its current state.

TinyHotspot retries startup up to 10 times, 30 seconds apart. It checks the running hotspot every 15 seconds and makes up to three restart attempts. The menu uses Russian on Russian-language Windows and English otherwise.

If you move or rename the EXE, exit first and launch it from its new location. TinyHotspot updates the startup path only if **Start at sign-in** is enabled.

## Updates and removal

TinyHotspot checks GitHub Releases weekly or when you choose **Check for updates**. Confirm to download and restart. TinyHotspot checks the SHA-256 and file version. It replaces and restarts the EXE under its current name, even if you renamed it. The first successful hotspot check after restart (normally after 15 seconds) clears verified backups for that filename, including older releases. If the program exits early, the backup stays until a successful check. Names ending in `.before-<version>` are reserved for automatic backups. Only `TinyHotspot.exe` is needed for manual installation.

**Automatic rollback** applies to updates started by version 0.1.4 or later. The previous process waits up to 90 seconds for startup confirmation, normally about 15 seconds. If the new process fails to start or exits with an error before confirmation during that window, the old EXE is restored and restarted with the same name and sign-in setting. A normal exit or a slow response does not trigger rollback.

Starting with 0.1.5, TinyHotspot remembers the SHA-256 of the last build that triggered a rollback. Background checks skip it and manual checks show a warning. A fixed build with the same version number and a different SHA-256 is offered as usual.

If a transfer fails temporarily, TinyHotspot retries once after one second. The last transfer error is stored in `HKCU\Software\TinyHotspot\LastUpdateError` with the UTC time, file type, attempt and code.

To remove it, turn off **Start at sign-in**, exit and delete the EXE and any backups.

## Build and release

Run `build.cmd` with Visual Studio 2022 or later, the C++ x64 tools and Windows SDK installed. Run `build.cmd test` to include the offline updater tests. The build uses Win32 and WinRT without the CRT.

For a release, bump [version.h](version.h) and add a matching bilingual section to [CHANGELOG.md](CHANGELOG.md). On a code push to `main`, [GitHub Actions](.github/workflows/WindowsRelease.yml) builds the EXE, publishes it with the update manifest and links the release in the changelog.

Inspired by [AutoSpot](https://github.com/data-seek/AutoSpot).
