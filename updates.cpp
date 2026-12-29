#include "updates.h"
#include "version.h"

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

bool MatchesString(void* data, PCWSTR field, PCWSTR expected) {
    void* value;
    UINT length;
    return VerQueryValueW(data, field, &value, &length) &&
           length == static_cast<UINT>(lstrlenW(expected) + 1) &&
           !lstrcmpW(static_cast<PCWSTR>(value), expected);
}

ULONGLONG FileVersion(const wchar_t* path, bool checkIdentity = false) {
    DWORD unused;
    const DWORD n = GetFileVersionInfoSizeW(path, &unused);
    if (!n || n > limit) return 0;
    void* data = HeapAlloc(GetProcessHeap(), 0, n);
    if (!data) return 0;
    UINT count;
    void* value;
    ULONGLONG version = 0;
    if (GetFileVersionInfoW(path, 0, n, data) &&
        VerQueryValueW(data, L"\\", &value, &count) && count >= sizeof(VS_FIXEDFILEINFO) &&
        (!checkIdentity ||
         (MatchesString(data, L"\\StringFileInfo\\040904b0\\ProductName", L"TinyHotspot") &&
          MatchesString(data, L"\\StringFileInfo\\040904b0\\OriginalFilename", L"TinyHotspot.exe")))) {
        auto* info = static_cast<VS_FIXEDFILEINFO*>(value);
        version = (ULONGLONG(info->dwFileVersionMS) << 32) | info->dwFileVersionLS;
    }
    HeapFree(GetProcessHeap(), 0, data);
    return version;
}

// Both the release tag and the backup suffix use canonical major.minor.patch.
template<class Char>
ULONGLONG ReadVersion(const Char* s, DWORD n, DWORD& i, Char terminator) {
    i = 0;
    ULONGLONG v = 0;
    for (unsigned part = 0; part < 3; ++part) {
        unsigned start = i, number = 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            if (i - start >= 5) return 0;
            number = number * 10 + s[i] - '0';
            ++i;
        }
        if (start == i || (i > start + 1 && s[start] == '0') || number > 65535 ||
            i >= n || s[i] != (part < 2 ? '.' : terminator)) return 0;
        v = (v << 16) | number;
        ++i;
    }
    return v << 16;
}

bool Parse(const BYTE* s, DWORD n) {
    DWORD i;
    job.target = ReadVersion(s, n, i, BYTE(' '));
    if (!job.target) return false;
    for (DWORD j = 0; j < i - 1; ++j) job.version[j] = s[j];
    job.version[i - 1] = 0;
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

struct InternetHandle {
    HINTERNET value;
    ~InternetHandle() { if (value) WinHttpCloseHandle(value); }
};

enum class Failure { None, Windows, Http, Incomplete, Invalid };
struct Transfer {
    Failure failure;
    DWORD code; // byte count on success
    PCWSTR stage;

    bool retryable() const {
        if (failure == Failure::Incomplete) return true;
        if (failure == Failure::Http)
            return code == 408 || code == 500 || code == 502 || code == 503 || code == 504;
        return failure == Failure::Windows &&
            (code == ERROR_WINHTTP_TIMEOUT || code == ERROR_WINHTTP_CANNOT_CONNECT ||
             code == ERROR_WINHTTP_CONNECTION_ERROR || code == ERROR_WINHTTP_RESEND_REQUEST ||
             code == ERROR_WINHTTP_NAME_NOT_RESOLVED);
    }
};

bool SetTimeouts(HINTERNET handle, ULONGLONG deadline) {
    auto now = GetTickCount64();
    if (now >= deadline) {
        SetLastError(ERROR_WINHTTP_TIMEOUT);
        return false;
    }
    int left = static_cast<int>(deadline - now);
    return WinHttpSetTimeouts(handle, left < 5000 ? left : 5000, left < 5000 ? left : 5000,
                              left < 10000 ? left : 10000, left < 15000 ? left : 15000) != FALSE;
}

// Capture the failing operation's code before any handle is closed.
Transfer FetchOnce(PCWSTR path, BYTE* bytes, DWORD capacity, ULONGLONG deadline) {
    InternetHandle session{WinHttpOpen(L"TinyHotspot", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                       nullptr, nullptr, 0)};
    if (!session.value || !SetTimeouts(session.value, deadline))
        return {Failure::Windows, GetLastError(), L"open"};
    InternetHandle connection{WinHttpConnect(session.value, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value) return {Failure::Windows, GetLastError(), L"connect"};
    InternetHandle request{WinHttpOpenRequest(connection.value, L"GET", path, nullptr,
                            nullptr, nullptr, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)};
    HINTERNET h = request.value;
    if (!h) return {Failure::Windows, GetLastError(), L"request"};
    if (!WinHttpSendRequest(h, nullptr, 0, nullptr, 0, 0, 0))
        return {Failure::Windows, GetLastError(), L"send"};
    if (!SetTimeouts(h, deadline) || !WinHttpReceiveResponse(h, nullptr))
        return {Failure::Windows, GetLastError(), L"receive"};

    DWORD status, size = sizeof(status);
    if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &size, nullptr))
        return {Failure::Windows, GetLastError(), L"status"};
    if (status != 200) return {Failure::Http, status, L"HTTP"};

    DWORD expected = 0;
    size = sizeof(expected);
    bool known = WinHttpQueryHeaders(h, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                     nullptr, &expected, &size, nullptr) != FALSE;
    if (!known) {
        DWORD error = GetLastError();
        if (error != ERROR_WINHTTP_HEADER_NOT_FOUND)
            return {Failure::Windows, error, L"length"};
    }
    // Callers reserve one extra byte to detect oversize chunked responses.
    if (known && expected >= capacity) return {Failure::Invalid, expected, L"size"};
    DWORD total = 0;
    while (total < capacity) {
        DWORD got;
        if (!SetTimeouts(h, deadline) || !WinHttpReadData(h, bytes + total, capacity - total, &got))
            return {Failure::Windows, GetLastError(), L"read"};
        if (!got) {
            if (!total || (known && total < expected))
                return {Failure::Incomplete, total, L"short"};
            if (known && total > expected) break;
            return {Failure::None, total, nullptr};
        }
        total += got;
    }
    return {Failure::Invalid, total, L"size"};
}

// Keep only the most recent failure, even if the retry succeeds. No URLs or payloads.
wchar_t diagnostic[128];
DWORD Fetch(PCWSTR path, BYTE* bytes, DWORD capacity, bool package = false) {
    const auto deadline = GetTickCount64() + (package ? 300000 : 30000);
    for (unsigned attempt = 1; ; ++attempt) {
        // A fresh session and offset zero prevent mixing two different responses.
        Transfer result = FetchOnce(path, bytes, capacity, deadline);
        if (result.failure == Failure::None) {
            diagnostic[0] = 0;
            return result.code;
        }
        SYSTEMTIME utc;
        GetSystemTime(&utc);
        // All fields have fixed bounds. Only internal stage names are formatted.
        int chars = wsprintfW(diagnostic, L"%04u-%02u-%02u %02u:%02u:%02u UTC | %s #%u | %s%s %u",
            utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond,
            package ? L"EXE" : L"TXT", attempt, result.failure == Failure::Windows ? L"WinHTTP " : L"",
            result.stage, result.code);
        RegSetKeyValueW(HKEY_CURRENT_USER, key, L"LastUpdateError", REG_SZ, diagnostic,
                        (chars + 1) * sizeof(wchar_t));
        if (attempt == 2 || !result.retryable() || GetTickCount64() + 2000 >= deadline) return 0;
        Sleep(1000);
        if (GetTickCount64() >= deadline) return 0;
    }
}

bool MatchesDigest(const BYTE* hash) {
    for (unsigned i = 0; i < sizeof(job.digest); ++i) if (hash[i] != job.digest[i]) return false;
    return true;
}

bool Verified() {
    BYTE hash[sizeof(job.digest)];
    if (!job.size || BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, job.image,
                                 job.size, hash, sizeof(hash)) != 0) return false;
    return MatchesDigest(hash);
}

constexpr wchar_t failedDigest[] = L"LastFailedDigest";

bool FailedBuild() {
    BYTE hash[sizeof(job.digest)];
    DWORD size = sizeof(hash);
    return RegGetValueW(HKEY_CURRENT_USER, key, failedDigest, RRF_RT_REG_BINARY,
                        nullptr, hash, &size) == ERROR_SUCCESS &&
           size == sizeof(hash) && MatchesDigest(hash);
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
    // The asset name is fixed on GitHub. Install and restart using the user's
    // actual executable path, including a custom name, spaces and Unicode.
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
    if (FailedBuild()) {
        if (job.manual) Prompt(L"Эта сборка уже вызвала откат. Дождитесь исправленной сборки.",
                               L"This build caused a rollback. Please wait for a fixed build.",
                               MB_OK | MB_ICONWARNING);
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
    job.size = Fetch(path, job.image, limit + 1, true);
    if (!Verified()) return false;
    InterlockedExchange(&pending, 1);
    if (PostMessageW(job.owner, WM_CLOSE, 0, 0)) return true;
    // Another close may already have claimed this image.
    return InterlockedCompareExchange(&pending, 0, 1) == 2;
}

DWORD WINAPI Worker(void*) {
    if (!Run() && job.manual) {
        wchar_t message[216];
        lstrcpyW(message, job.ru ? L"Не удалось получить или проверить обновление."
                                 : L"Couldn't retrieve or verify the update.");
        if (*diagnostic) {
            lstrcatW(message, L"\n\n");
            lstrcatW(message, diagnostic);
        }
        MessageBoxW(job.owner, message, L"TinyHotspot", MB_ICONERROR);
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
// The lock prevents file replacement while Windows reads the version by path.
// Delete through that same handle, never by a wildcard or a caller-supplied path.
// False means a temporary lock or a failed deletion; retry on a later poll.
bool RemoveBackup(PCWSTR path, ULONGLONG target) {
    HANDLE file = CreateFileW(path, GENERIC_READ | DELETE, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    bool done = true;
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileInformationByHandle(file, &info) && info.nNumberOfLinks == 1 &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) &&
        !info.nFileSizeHigh && info.nFileSizeLow <= limit) {
        auto previous = FileVersion(path, true);
        if (previous && previous < target) {
            FILE_DISPOSITION_INFO disposition{TRUE};
            done = SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition)) != FALSE;
        }
    }
    CloseHandle(file);
    return done;
}

// Only enumerate the running EXE's own siblings. Check the long name too:
// FindFirstFile can also match a short alias.
bool CleanupBackups(PCWSTR exe, ULONGLONG current) {
    static wchar_t path[pathSize];
    DWORD n = lstrlenW(exe);
    if (!n || n > pathSize - 32) return true;
    lstrcpyW(path, exe);
    lstrcatW(path, L".before-");
    DWORD prefix = lstrlenW(path);
    DWORD base = n;
    while (base && path[base - 1] != L'\\') --base;
    if (!base || base == n) return true;
    lstrcpyW(path + prefix, L"*");
    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW(path, &entry);
    if (search == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    bool done = true;
    do {
        DWORD count = lstrlenW(entry.cFileName);
        DWORD stem = prefix - base;
        if (count <= stem || (entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            CompareStringOrdinal(entry.cFileName, stem, path + base, stem, FALSE) != CSTR_EQUAL) continue;
        PCWSTR suffix = entry.cFileName + stem;
        DWORD used;
        auto target = ReadVersion(suffix, count - stem + 1, used, L'\0');
        if (!target || target > current) continue;
        // Three validated 16-bit components occupy at most 17 characters.
        lstrcpyW(path + prefix, suffix);
        if (!RemoveBackup(path, target)) done = false;
    } while (FindNextFileW(search, &entry));
    if (GetLastError() != ERROR_NO_MORE_FILES) done = false;
    FindClose(search);
    return done;
}

// Keep the old image mapped until the replacement proves it can service
// messages. Start suspended so even an immediate loader failure is observable.
HANDLE startupEvent;
bool restored, relaunched;
void EventName(wchar_t* name, DWORD pid) {
    wsprintfW(name, L"Local\\TinyHotspot.Ready.%lu", pid);
}

bool WaitForStartup(const PROCESS_INFORMATION& pi) {
    wchar_t name[64];
    EventName(name, pi.dwProcessId);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, name);
    if (!ready || GetLastError() == ERROR_ALREADY_EXISTS || ResumeThread(pi.hThread) == DWORD(-1)) {
        // Only the never-started process we just created may be terminated.
        if (ready) CloseHandle(ready);
        TerminateProcess(pi.hProcess, ERROR_PROCESS_ABORTED);
        return WaitForSingleObject(pi.hProcess, 5000) != WAIT_OBJECT_0;
    }
    HANDLE events[] = {ready, pi.hProcess};
    DWORD wait = WaitForMultipleObjects(2, events, FALSE, 90000);
    CloseHandle(ready);
    // A slow or hung live process must never have its executable replaced.
    // A normal exit (e.g. Exit from the tray) must not relaunch the app.
    if (wait != WAIT_OBJECT_0 + 1) return true;
    DWORD code;
    return !GetExitCodeProcess(pi.hProcess, &code) || code == 0;
}

bool Restart(bool monitor) {
    static STARTUPINFOW si;
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(job.exe, nullptr, nullptr, nullptr, FALSE,
                        monitor ? CREATE_SUSPENDED : 0, nullptr, nullptr, &si, &pi))
        return false;
    bool keep = !monitor || WaitForStartup(pi);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return keep;
}

// Short file locks are common while Windows finishes unloading a failed image.
bool MoveForRollback(PCWSTR from, PCWSTR to) {
    for (unsigned pass = 0; ; ++pass) {
        if (MoveFileExW(from, to, MOVEFILE_WRITE_THROUGH)) return true;
        DWORD error = GetLastError();
        if (pass == 10 || (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED))
            return false;
        Sleep(100);
    }
}

// Version APIs can return the parent's mapped resources for its original path.
// Verify bytes on disk and rename through the same locked file handle.
bool QuarantineCandidate(PCWSTR stage) {
    HANDLE file;
    for (unsigned pass = 0; ; ++pass) {
        file = CreateFileW(job.exe, GENERIC_READ | DELETE, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file != INVALID_HANDLE_VALUE) break;
        DWORD error = GetLastError();
        if (pass == 10 || (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED))
            return false;
        Sleep(100);
    }

    BY_HANDLE_FILE_INFORMATION info;
    bool match = GetFileInformationByHandle(file, &info) && info.nNumberOfLinks == 1 &&
                 !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) &&
                 !info.nFileSizeHigh && info.nFileSizeLow == job.size;
    alignas(FILE_RENAME_INFO) BYTE buffer[sizeof(FILE_RENAME_INFO) + pathSize * sizeof(wchar_t)];
    for (DWORD offset = 0; match && offset < job.size; ) {
        DWORD got;
        if (!ReadFile(file, buffer, sizeof(buffer), &got, nullptr) || !got || got > job.size - offset) {
            match = false;
            break;
        }
        for (DWORD i = 0; i < got; ++i) {
            if (buffer[i] != job.image[offset + i]) { match = false; break; }
        }
        offset += got;
    }
    if (match) {
        auto* rename = reinterpret_cast<FILE_RENAME_INFO*>(buffer);
        rename->Flags = 0; // never replace a file that appeared during probation
        rename->RootDirectory = nullptr;
        rename->FileNameLength = lstrlenW(stage) * sizeof(wchar_t);
        lstrcpyW(rename->FileName, stage);
        match = SetFileInformationByHandle(file, FileRenameInfo, rename,
                                           sizeof(FILE_RENAME_INFO) + rename->FileNameLength) != FALSE;
    }
    CloseHandle(file);
    return match;
}

bool Install(HANDLE singleton = nullptr) {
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
    const bool installed = MoveFileExW(stage, job.exe, MOVEFILE_WRITE_THROUGH) != FALSE;
    if (installed) {
        if (Restart(true)) return true;
        if (!QuarantineCandidate(stage)) {
            MessageBoxW(nullptr, backup, job.ru ? L"Путь к резервной копии" : L"Backup location", MB_ICONERROR);
            return false;
        }
    }
    if (MoveForRollback(backup, job.exe)) {
        DeleteFileW(stage);
        // A failed file move says nothing about the candidate's ability to start.
        if (installed) RegSetKeyValueW(HKEY_CURRENT_USER, key, failedDigest, REG_BINARY,
                                       job.digest, sizeof(job.digest));
        // A restored copy starts normally. Never supervise a second restart.
        if (singleton) CloseHandle(singleton);
        restored = true;
        relaunched = Restart(false);
    } else {
        MessageBoxW(nullptr, backup, job.ru ? L"Путь к резервной копии" : L"Backup location",
                    MB_ICONERROR);
    }
    return false;
}
}

bool BeginStartup() {
    wchar_t name[64];
    EventName(name, GetCurrentProcessId());
    startupEvent = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    return startupEvent != nullptr;
}

bool AcknowledgeStartup() {
    if (!startupEvent) return true;
    if (!SetEvent(startupEvent)) return false;
    CloseHandle(startupEvent);
    startupEvent = nullptr;
    return true;
}

bool ConfirmStartup() {
    static wchar_t path[pathSize];
    constexpr ULONGLONG current = (ULONGLONG(TINY_MAJOR) << 48) |
                                  (ULONGLONG(TINY_MINOR) << 32) |
                                  (ULONGLONG(TINY_PATCH) << 16);
    DWORD n = GetModuleFileNameW(nullptr, path, pathSize);
    return !n || n >= pathSize || CleanupBackups(path, current);
}

void InstallOnExit(HANDLE singleton) {
    if (InterlockedCompareExchange(&pending, 2, 1) != 1) return;
    if (Install(singleton)) return;
    if (restored && !relaunched) {
        MessageBoxW(nullptr, job.ru ? L"Предыдущая версия восстановлена. Запустите её вручную."
                                   : L"The previous version was restored. Please start it manually.",
                    L"TinyHotspot", MB_ICONWARNING);
        return;
    }
    if (restored) {
        MessageBoxW(nullptr, job.ru ? L"Не удалось запустить обновление. Восстановлена предыдущая версия."
                                   : L"The update could not start. The previous version was restored.",
                    L"TinyHotspot", MB_ICONWARNING);
        return;
    }
    MessageBoxW(nullptr, job.ru ? L"Не удалось установить обновление."
                                : L"Couldn't install the update.",
                L"TinyHotspot", MB_ICONERROR);
}
}
#endif
