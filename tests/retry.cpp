// Exercise the production retry loop with scripted WinHTTP results and a virtual clock.
#include <windows.h>
#include <winhttp.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <initializer_list>
#include <string>

namespace fake {
struct Response {
    DWORD status = 200;
    const char* body = "ok";
    DWORD length = 2; // MAXDWORD means no Content-Length.
    DWORD readError = 0; // Fail after the supplied prefix.
    DWORD elapsed = 0;
};
Response replies[2];
unsigned calls, offset, delay;
ULONGLONG now;

HINTERNET Open(...) {
    assert(calls < 2);
    offset = 0;
    now += replies[calls].elapsed;
    return &replies[calls++];
}
HINTERNET Handle(...) { return &replies[calls - 1]; }
BOOL Success(...) { return TRUE; }
// WinHTTP cleanup is allowed to destroy the error from the preceding call.
BOOL Close(...) { SetLastError(0); return TRUE; }
BOOL Headers(HINTERNET, DWORD query, LPCWSTR, void* buffer, DWORD* size, DWORD*) {
    const Response& r = replies[calls - 1];
    assert(*size >= sizeof(DWORD) && (query & WINHTTP_QUERY_FLAG_NUMBER));
    const bool status = (query & ~WINHTTP_QUERY_FLAG_NUMBER) == WINHTTP_QUERY_STATUS_CODE;
    if (!status && r.length == MAXDWORD) {
        SetLastError(ERROR_WINHTTP_HEADER_NOT_FOUND);
        return FALSE;
    }
    *static_cast<DWORD*>(buffer) = status ? r.status : r.length;
    *size = sizeof(DWORD);
    return TRUE;
}
BOOL Read(HINTERNET, void* buffer, DWORD count, DWORD* got) {
    const Response& r = replies[calls - 1];
    auto left = static_cast<DWORD>(strlen(r.body)) - offset;
    if (!left && r.readError) {
        SetLastError(r.readError);
        return FALSE;
    }
    *got = left < count ? left : count;
    memcpy(buffer, r.body + offset, *got);
    offset += *got;
    return TRUE;
}
void Wait(DWORD ms) { delay += ms; now += ms; }
wchar_t saved[128];
LSTATUS Record(HKEY, PCWSTR, PCWSTR name, DWORD type, const void* data, DWORD length) {
    assert(!wcscmp(name, L"LastUpdateError") && type == REG_SZ && length <= sizeof(saved));
    memcpy(saved, data, length);
    return ERROR_SUCCESS;
}
}

#define WinHttpOpen fake::Open
#define WinHttpConnect fake::Handle
#define WinHttpOpenRequest fake::Handle
#define WinHttpSendRequest fake::Success
#define WinHttpReceiveResponse fake::Success
#define WinHttpSetTimeouts fake::Success
#define WinHttpCloseHandle fake::Close
#define WinHttpQueryHeaders fake::Headers
#define WinHttpReadData fake::Read
#define RegSetKeyValueW fake::Record
#define Sleep fake::Wait
#define GetTickCount64() fake::now
#include "../updates.cpp"

void Check(fake::Response first, unsigned attempts, bool success,
           fake::Response second = {}, bool package = false) {
    fake::replies[0] = first;
    fake::replies[1] = second;
    fake::calls = fake::delay = 0;
    fake::now = 50;
    BYTE bytes[8] = {};
    auto n = updates::Fetch(L"/test", bytes, sizeof(bytes), package);
    assert(fake::calls == attempts && fake::delay == (attempts == 2 ? 1000u : 0u));
    assert(success ? n == 2 && !memcmp(bytes, "ok", 2) : n == 0);
}

void CheckBackupCleanup() {
    wchar_t path[MAX_PATH], temp[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, temp);
    assert(n && n < MAX_PATH && GetTempFileNameW(temp, L"ths", 0, path));
    // An unrelated file, even with a matching name, must survive.
    assert(updates::RemoveBackup(path, ~0ULL));
    assert(GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES);
    assert(CopyFileW(L"TinyHotspot.exe", path, FALSE));
    auto version = updates::FileVersion(path, true);
    assert(version && updates::RemoveBackup(path, version));
    assert(updates::RemoveBackup(path, version - 1));
    HANDLE lock = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, 0, nullptr);
    assert(lock != INVALID_HANDLE_VALUE);
    assert(!updates::RemoveBackup(path, version + 1));
    CloseHandle(lock);
    assert(updates::RemoveBackup(path, version + 1));
    assert(GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES);
    assert(updates::RemoveBackup(path, version + 1));
}

void CheckRenamedHistory() {
    wchar_t temp[MAX_PATH], dir[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, temp);
    assert(n && n < MAX_PATH && GetTempFileNameW(temp, L"ths", 0, dir));
    assert(DeleteFileW(dir) && CreateDirectoryW(dir, nullptr));
    const std::wstring exe = std::wstring(dir) + L"\\супер прога для сетки.exe";
    const auto prefix = exe + L".before-";
    const auto locked = prefix + L"65535.0.0";
    const auto next = prefix + L"65535.0.1";
    const auto current = prefix + L"65535.0.2";
    const auto keep = {exe, exe + L".new", prefix + L"65535.0.3", prefix + L"065535.0.1",
                       prefix + L"65535.0.1.bak", prefix + L"65535.0.65536", prefix + L"65535.0",
                       std::wstring(dir) + L"\\TinyHotspot.exe.before-65535.0.1"};
    for (const auto& path : keep) assert(CopyFileW(L"TinyHotspot.exe", path.c_str(), TRUE));
    for (const auto& path : {locked, next, current}) assert(CopyFileW(exe.c_str(), path.c_str(), TRUE));
    HANDLE handle = CreateFileW(locked.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                OPEN_EXISTING, 0, nullptr);
    assert(handle != INVALID_HANDLE_VALUE);
    constexpr ULONGLONG target = (65535ULL << 48) | (2ULL << 16);
    assert(!updates::CleanupBackups(exe.c_str(), target));
    assert(GetFileAttributesW(locked.c_str()) != INVALID_FILE_ATTRIBUTES);
    assert(GetFileAttributesW(next.c_str()) == INVALID_FILE_ATTRIBUTES);
    assert(GetFileAttributesW(current.c_str()) == INVALID_FILE_ATTRIBUTES);
    CloseHandle(handle);
    assert(updates::CleanupBackups(exe.c_str(), target));
    assert(GetFileAttributesW(locked.c_str()) == INVALID_FILE_ATTRIBUTES);
    for (const auto& path : keep) assert(DeleteFileW(path.c_str()));
    assert(RemoveDirectoryW(dir));
}

int main() {
    CheckRenamedHistory();
    CheckBackupCleanup();
    Check({}, 1, true);
    Check({200, "ok", MAXDWORD}, 1, true);
    for (DWORD code : {408, 500, 502, 503, 504}) Check({code}, 2, true);
    for (DWORD code : {403, 404, 429}) Check({code}, 1, false);
    for (DWORD e : {ERROR_WINHTTP_TIMEOUT, ERROR_WINHTTP_CANNOT_CONNECT,
                    ERROR_WINHTTP_CONNECTION_ERROR, ERROR_WINHTTP_RESEND_REQUEST,
                    ERROR_WINHTTP_NAME_NOT_RESOLVED})
        Check({200, "stale", 6, e}, 2, true, {}, true);
    Check({200, "x", 2, ERROR_WINHTTP_TIMEOUT}, 2, true, {}, true);
    assert(wcsstr(fake::saved, L"EXE #1 | WinHTTP read 12002") && !updates::diagnostic[0]);
    Check({503}, 2, false, {503});
    assert(wcsstr(fake::saved, L"TXT #2 | HTTP 503") && !wcscmp(fake::saved, updates::diagnostic));
    Check({200, "", 0}, 2, true);
    Check({200, "short", 6}, 2, true);
    Check({200, "", 2, ERROR_WINHTTP_SECURE_FAILURE}, 1, false);
    Check({200, "12345678", 8}, 1, false);
    Check({200, "12345678", MAXDWORD}, 1, false);
    Check({503, "", 0, 0, 28000}, 1, false);

    BYTE image[8];
    updates::job.image = image;
    fake::calls = 0;
    fake::replies[0] = {};
    updates::job.size = updates::Fetch(L"/package", image, sizeof(image), true);
    assert(updates::job.size == 2 && !updates::Verified() && fake::calls == 1);
    puts("Offline updater tests passed.");
}
