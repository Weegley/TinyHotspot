// Only copies of this test process are launched. The final overlay byte identifies
// the original executable ('O') and the candidate ('A' ready, 'F' failed, 'Z' exited).
#include <windows.h>
#include <winhttp.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

HINTERNET NoNetwork(...) { assert(false); return nullptr; }
LSTATUS SaveDigest(HKEY, PCWSTR, PCWSTR, DWORD, const void*, DWORD);
LSTATUS ReadDigest(HKEY, PCWSTR, PCWSTR, DWORD, DWORD*, void*, DWORD*);
#define WinHttpOpen NoNetwork
#define RegSetKeyValueW SaveDigest
#define RegGetValueW ReadDigest
int NoDialog(...) { return IDCANCEL; }
#define MessageBoxW NoDialog
#include "../updates.cpp"

using Path = std::wstring;
constexpr wchar_t candidate[] = L"build\\candidate.exe";
constexpr wchar_t fixture[] = L"проверка обновления.exe";

bool Exists(const Path& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
void WaitFor(const Path& path) {
    for (int i = 0; i < 250 && !Exists(path); ++i) Sleep(20);
    assert(Exists(path));
}
void Append(const Path& path, BYTE tag) {
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_ALWAYS, 0, nullptr);
    DWORD n;
    assert(f != INVALID_HANDLE_VALUE && WriteFile(f, &tag, 1, &n, nullptr) && n == 1);
    CloseHandle(f);
}
std::vector<BYTE> Load(const Path& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(f != INVALID_HANDLE_VALUE);
    DWORD size = GetFileSize(f, nullptr), n;
    assert(size && size <= updates::limit);
    std::vector<BYTE> data(size);
    assert(ReadFile(f, data.data(), size, &n, nullptr) && n == size);
    CloseHandle(f);
    return data;
}

// Each test installer is a fresh process. Never touch the user's registry.
BYTE saved[32];
DWORD savedSize;
LSTATUS SaveDigest(HKEY root, PCWSTR key, PCWSTR name, DWORD type, const void* data, DWORD size) {
    assert(root == HKEY_CURRENT_USER && !wcscmp(key, updates::key));
    assert(!wcscmp(name, L"LastFailedDigest") && type == REG_BINARY && size == sizeof(saved));
    assert(!savedSize && Load(updates::job.exe).back() == 'O');
    memcpy(saved, data, size);
    savedSize = size;
    return ERROR_SUCCESS;
}
LSTATUS ReadDigest(HKEY root, PCWSTR key, PCWSTR name, DWORD flags, DWORD* type, void* data, DWORD* size) {
    assert(root == HKEY_CURRENT_USER && !wcscmp(key, updates::key));
    assert(!wcscmp(name, L"LastFailedDigest") && (flags & RRF_RT_REG_BINARY));
    if (!savedSize) return ERROR_FILE_NOT_FOUND;
    assert(*size >= savedSize);
    if (type) *type = REG_BINARY;
    memcpy(data, saved, savedSize);
    *size = savedSize;
    return ERROR_SUCCESS;
}

// Run Install from the actual file being replaced, including on rollback.
int InstallFromCopy(const Path& exe, BYTE mode) {
    auto image = Load(candidate);
    image.push_back(mode);
    auto& j = updates::job;
    wcscpy_s(j.exe, exe.c_str());
    wcscpy_s(j.version, L"99.0.0");
    j.target = updates::FileVersion(candidate);
    assert(j.target == (99ULL << 48) && j.target != updates::FileVersion(j.exe));
    j.image = image.data();
    j.size = static_cast<DWORD>(image.size());
    auto hash = [&] {
        assert(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, j.image, j.size,
                          j.digest, sizeof(j.digest)) == 0);
    };
    hash();
    assert(!updates::FailedBuild());
    assert(updates::Install() == (mode != 'F'));
    if (mode != 'F') {
        assert(!savedSize);
        return 0;
    }
    assert(savedSize == sizeof(j.digest) && !memcmp(saved, j.digest, savedSize));
    assert(updates::FailedBuild());
    --savedSize;
    assert(!updates::FailedBuild());
    ++savedSize;
    j.digest[31] ^= 1;
    assert(!updates::FailedBuild());
    image.back() = 'A'; // Corrected candidate, still version 99.0.0.
    hash();
    assert(!updates::FailedBuild());
    return 0;
}

int Child(const Path& exe) {
    bool supervised = updates::BeginStartup();
    BYTE mode = Load(exe).back();
    if (mode == 'O') {
        if (supervised) return 1;
        Append(exe + L".restored", mode);
        return 0;
    }
    if (!supervised) return 2;
    Append(exe + L".started", mode);
    if (mode == 'F') return 7;
    if (mode == 'Z') return 0;
    assert(updates::AcknowledgeStartup());
    // The updater must accept readiness while this process is still alive.
    WaitFor(exe + L".release");
    Append(exe + L".ready", mode);
    return 0;
}

void Check(const Path& self, const Path& exe, BYTE mode) {
    assert(CopyFileW(self.c_str(), exe.c_str(), TRUE));
    Append(exe, 'O');
    auto old = Load(exe);
    Path command = L"\"" + exe + L"\" --install " + static_cast<wchar_t>(mode);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    assert(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    assert(WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0);
    DWORD code;
    assert(GetExitCodeProcess(pi.hProcess, &code) && !code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    assert(Load(exe + L".started").back() == mode && !Exists(exe + L".new"));
    Path backup = exe + L".before-99.0.0";
    if (mode == 'F') {
        WaitFor(exe + L".restored");
        assert(!Exists(backup) && Load(exe) == old);
    } else {
        assert(!Exists(exe + L".restored") && Load(backup) == old);
        auto expected = Load(candidate);
        expected.push_back(mode);
        assert(Load(exe) == expected);
        if (mode == 'A') {
            Append(exe + L".release", mode);
            WaitFor(exe + L".ready");
        }
    }
    for (auto& file : {backup, exe, exe + L".started", exe + L".restored", exe + L".release", exe + L".ready"}) {
        for (int i = 0; i < 250 && Exists(file) && !DeleteFileW(file.c_str()); ++i) Sleep(20);
        assert(!Exists(file));
    }
}

int wmain(int argc, wchar_t** argv) {
    wchar_t self[MAX_PATH], temp[MAX_PATH], dir[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, self, MAX_PATH);
    assert(n && n < MAX_PATH);
    if (Path(self).substr(Path(self).find_last_of(L'\\') + 1) == fixture) {
        if (argc == 3 && !wcscmp(argv[1], L"--install"))
            return InstallFromCopy(self, static_cast<BYTE>(argv[2][0]));
        return Child(self);
    }
    n = GetTempPathW(MAX_PATH, temp);
    assert(n && n < MAX_PATH && GetTempFileNameW(temp, L"ths", 0, dir));
    assert(DeleteFileW(dir) && CreateDirectoryW(dir, nullptr));
    for (BYTE mode : {'A', 'F', 'Z'}) Check(self, Path(dir) + L"\\" + fixture, mode);
    assert(RemoveDirectoryW(dir));
    puts("Offline startup and rollback tests passed.");
}
