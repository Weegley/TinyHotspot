#include "updates.h"

#ifdef TINYHOTSPOT_REPOSITORY
#include <winhttp.h>
#include <bcrypt.h>

// Publish TinyHotspot.txt with each stable release, in ASCII:
// 0.1.1 <64 hexadecimal digits of SHA-256 for TinyHotspot.exe>
// The executable is fetched from the matching v0.1.1 tag, never "latest".
// HTTPS and the release account are the trust boundary. The digest detects
// corruption and mismatched uploads, not compromise of that account.
namespace updates {
namespace {
constexpr wchar_t repo[] = L"/" TINYHOTSPOT_REPOSITORY L"/releases/";
constexpr wchar_t key[] = L"Software\\TinyHotspot";
constexpr DWORD limit = 1024 * 1024;
constexpr ULONGLONG week = 7ULL * 86400 * 10000000;
constexpr DWORD pathSize = 1024;

struct Job {
    HWND owner;
    bool ru, manual;
    wchar_t exe[pathSize], version[20];
    BYTE digest[32];
    BYTE* image;
    DWORD size;
    ULONGLONG target;
};
Job job;
LONG busy, pending;

ULONGLONG FileVersion(const wchar_t* path) {
    DWORD unused;
    const DWORD n = GetFileVersionInfoSizeW(path, &unused);
    if (!n || n > limit) return 0;
    void* data = HeapAlloc(GetProcessHeap(), 0, n);
    if (!data) return 0;
    UINT count;
    void* value;
    ULONGLONG version = 0;
    if (GetFileVersionInfoW(path, 0, n, data) &&
        VerQueryValueW(data, L"\\", &value, &count) && count >= sizeof(VS_FIXEDFILEINFO)) {
        auto* info = static_cast<VS_FIXEDFILEINFO*>(value);
        version = (ULONGLONG(info->dwFileVersionMS) << 32) | info->dwFileVersionLS;
    }
    HeapFree(GetProcessHeap(), 0, data);
    return version;
}

bool Parse(const BYTE* s, DWORD n) {
    DWORD i = 0;
    ULONGLONG v = 0;
    for (unsigned part = 0; part < 3; ++part) {
        unsigned start = i, number = 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            if (i - start >= 5) return false;
            number = number * 10 + s[i] - '0';
            ++i;
        }
        if (start == i || number > 65535 || i >= n || s[i] != (part < 2 ? '.' : ' ')) return false;
        v = (v << 16) | number;
        ++i;
    }
    for (DWORD j = 0; j < i - 1; ++j) job.version[j] = s[j];
    job.version[i - 1] = 0;
    job.target = v << 16;
    if (n - i < 64) return false;
    for (DWORD j = 0; j < 64; ++j) {
        BYTE c = s[i++];
        if (c >= '0' && c <= '9') c -= '0';
        else if ((c | 32) >= 'a' && (c | 32) <= 'f') c = BYTE((c | 32) - 'a' + 10);
        else return false;
        if (j & 1) job.digest[j / 2] |= c;
        else job.digest[j / 2] = BYTE(c << 4);
    }
    if (i < n && s[i] == '\r') ++i;
    if (i < n && s[i] == '\n') ++i;
    return i == n;
}

// Reserve one extra byte so that oversized or truncated responses fail closed.
DWORD Fetch(const wchar_t* path, BYTE* bytes, DWORD capacity) {
    auto session = WinHttpOpen(L"TinyHotspot", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              nullptr, nullptr, 0);
    if (!session) return 0;
    WinHttpSetTimeouts(session, 5000, 5000, 10000, 15000);
    auto connection = WinHttpConnect(session, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    auto request = connection ? WinHttpOpenRequest(connection, L"GET", path, nullptr,
                          nullptr, nullptr, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH) : nullptr;
    DWORD total = 0, code = 0, length = sizeof(code);
    if (request && WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            nullptr, &code, &length, nullptr) && code == 200) {
        for (;;) {
            DWORD got;
            if (total == capacity ||
                !WinHttpReadData(request, bytes + total, capacity - total, &got)) {
                total = 0;
                break;
            }
            if (!got) break;
            total += got;
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return total;
}

bool Verified() {
    BYTE hash[32];
    if (!job.size || BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, job.image,
                                 job.size, hash, sizeof(hash)) != 0) return false;
    for (unsigned i = 0; i < sizeof(hash); ++i) if (hash[i] != job.digest[i]) return false;
    return true;
}

int Prompt(const wchar_t* ru, const wchar_t* en, UINT flags) {
    return MessageBoxW(job.owner, job.ru ? ru : en, L"TinyHotspot", flags);
}

bool Run() {
    static_assert(ARRAYSIZE(repo) < 320);
    wchar_t path[400];
    lstrcpyW(path, repo);
    lstrcatW(path, L"latest/download/TinyHotspot.txt");
    BYTE manifest[128];
    DWORD n = Fetch(path, manifest, sizeof(manifest));
    if (!Parse(manifest, n)) return false;
    DWORD length = GetModuleFileNameW(nullptr, job.exe, pathSize);
    if (!length || length >= pathSize - 32) return false;
    auto current = FileVersion(job.exe);
    if (!current) return false;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    RegSetKeyValueW(HKEY_CURRENT_USER, key, L"LastUpdateCheck", REG_QWORD, &now, sizeof(now));
    if (job.target <= current) {
        if (job.manual) Prompt(L"Установлена последняя версия.", L"You're up to date.", MB_OK);
        return true;
    }
    wchar_t prompt[160];
    lstrcpyW(prompt, job.ru ? L"Скачать TinyHotspot " : L"Download TinyHotspot ");
    lstrcatW(prompt, job.version);
    lstrcatW(prompt, job.ru ? L" и перезапустить программу?" : L" and restart the app?");
    if (MessageBoxW(job.owner, prompt, L"TinyHotspot",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return true;
    job.manual = true;
    lstrcpyW(path, repo);
    lstrcatW(path, L"download/v");
    lstrcatW(path, job.version);
    lstrcatW(path, L"/TinyHotspot.exe");
    job.image = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), 0, limit + 1));
    if (!job.image) return false;
    job.size = Fetch(path, job.image, limit + 1);
    if (!Verified()) return false;
    InterlockedExchange(&pending, 1);
    if (PostMessageW(job.owner, WM_CLOSE, 0, 0)) return true;
    // Another close may already have claimed this image.
    return InterlockedCompareExchange(&pending, 0, 1) == 2;
}

DWORD WINAPI Worker(void*) {
    if (!Run() && job.manual) {
        Prompt(L"Не удалось получить или проверить обновление.",
               L"Couldn't retrieve or verify the update.", MB_ICONERROR);
    }
    if (!InterlockedCompareExchange(&pending, 0, 0)) {
        if (job.image) HeapFree(GetProcessHeap(), 0, job.image);
        job.image = nullptr;
        InterlockedExchange(&busy, 0);
    }
    return 0;
}
}

void Check(HWND owner, bool russian, bool manual) {
    if (!manual) {
        ULARGE_INTEGER last, now;
        FILETIME time;
        GetSystemTimeAsFileTime(&time);
        now.LowPart = time.dwLowDateTime;
        now.HighPart = time.dwHighDateTime;
        DWORD size = sizeof(last);
        if (RegGetValueW(HKEY_CURRENT_USER, key, L"LastUpdateCheck", RRF_RT_REG_QWORD,
                         nullptr, &last, &size) == ERROR_SUCCESS &&
            last.QuadPart <= now.QuadPart && now.QuadPart - last.QuadPart < week) return;
    }
    if (InterlockedCompareExchange(&busy, 1, 0)) return;
    job.owner = owner;
    job.ru = russian;
    job.manual = manual;
    HANDLE thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (thread) CloseHandle(thread);
    else InterlockedExchange(&busy, 0);
}

namespace {
bool Restart() {
    static STARTUPINFOW si;
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(job.exe, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool Install() {
    static wchar_t stage[pathSize], backup[pathSize];
    lstrcpyW(stage, job.exe);
    lstrcatW(stage, L".new");
    lstrcpyW(backup, job.exe);
    lstrcatW(backup, L".before-");
    lstrcatW(backup, job.version);
    HANDLE file = CreateFileW(stage, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written;
    bool ok = WriteFile(file, job.image, job.size, &written, nullptr) &&
              written == job.size && FlushFileBuffers(file);
    CloseHandle(file);
    // No elevation, no cross-volume copy, never overwrite existing backups.
    if (!ok || FileVersion(stage) != job.target ||
        !MoveFileExW(job.exe, backup, MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(stage);
        return false;
    }
    if (MoveFileExW(stage, job.exe, MOVEFILE_WRITE_THROUGH)) {
        if (Restart()) return true;
        if (!MoveFileExW(job.exe, stage, MOVEFILE_WRITE_THROUGH)) return false;
    }
    if (MoveFileExW(backup, job.exe, MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(stage);
        Restart();
    } else {
        MessageBoxW(nullptr, backup, job.ru ? L"Путь к резервной копии" : L"Backup location",
                    MB_ICONERROR);
    }
    return false;
}
}

void InstallOnExit() {
    if (InterlockedCompareExchange(&pending, 2, 1) != 1) return;
    if (!Install()) MessageBoxW(nullptr, job.ru ? L"Не удалось установить обновление."
                                                 : L"Couldn't install the update.",
                                 L"TinyHotspot", MB_ICONERROR);
}
}
#endif
