#pragma once
#include <windows.h>

// Remove this definition for an offline build without update checks.
#define TINYHOTSPOT_REPOSITORY L"Weegley/TinyHotspot"
namespace updates {
#ifdef TINYHOTSPOT_REPOSITORY
inline constexpr bool Enabled = true;
void Check(HWND owner, bool russian, bool manual);
void InstallOnExit();
bool ConfirmStartup();
#else
inline constexpr bool Enabled = false;
inline void Check(HWND, bool, bool) {}
inline void InstallOnExit() {}
inline bool ConfirmStartup() { return true; }
#endif
}
