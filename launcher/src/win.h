// Small Win32 helpers shared by the launcher services.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <algorithm>
#ifndef RRF_SUBKEY_WOW6464KEY
#define RRF_SUBKEY_WOW6464KEY 0x00010000
#endif
#ifndef RRF_SUBKEY_WOW6432KEY
#define RRF_SUBKEY_WOW6432KEY 0x00020000
#endif

namespace win {

inline std::wstring wide(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
inline std::string utf8(const std::wstring &w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

inline bool isFile(const std::wstring &p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
inline bool isDir(const std::wstring &p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
inline std::wstring join(const std::wstring &a, const std::wstring &b) {
    if (a.empty()) return b;
    if (a.back() == L'\\' || a.back() == L'/') return a + b;
    return a + L"\\" + b;
}
inline std::wstring parent(const std::wstring &p) {
    size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"" : p.substr(0, k);
}
inline std::wstring fullPath(const std::wstring &p) {
    if (p.empty()) return L"";
    DWORD n = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
    if (!n) return L"";
    std::wstring r(n, L'\0');
    DWORD m = GetFullPathNameW(p.c_str(), n, &r[0], nullptr);
    r.resize(m);
    while (r.size() > 3 && (r.back() == L'\\' || r.back() == L'/')) r.pop_back();
    for (auto &c : r) if (c == L'/') c = L'\\';
    return r;
}
inline std::wstring exeDir() {
    wchar_t b[MAX_PATH * 2]; DWORD n = GetModuleFileNameW(nullptr, b, MAX_PATH * 2);
    return parent(std::wstring(b, n));
}
// Where the launcher's own files are (ui\, WebView2Loader.dll, payload\, cheeky-afw\): beside the exe in the folder package; in the
// single-file launcher the folder its embedded package was unpacked to (bundle.h sets the override before anything is read).
inline std::wstring &resDirOverride() { static std::wstring dir; return dir; }
inline std::wstring resDir() { return resDirOverride().empty() ? exeDir() : resDirOverride(); }
inline std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr; std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p))) r = p;
    if (p) CoTaskMemFree(p);
    return r;
}
inline bool makeDirs(const std::wstring &p) {
    if (p.empty() || isDir(p)) return true;
    if (!makeDirs(parent(p))) return false;
    return CreateDirectoryW(p.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

inline bool readFile(const std::wstring &p, std::string &out) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz; if (!GetFileSizeEx(h, &sz) || sz.QuadPart > (256LL << 20)) { CloseHandle(h); return false; }
    out.resize((size_t)sz.QuadPart);
    DWORD got = 0; size_t off = 0; bool ok = true;
    while (off < out.size()) {
        DWORD want = (DWORD)std::min<size_t>(out.size() - off, 1u << 24);
        if (!ReadFile(h, &out[off], want, &got, nullptr) || !got) { ok = false; break; }
        off += got;
    }
    CloseHandle(h);
    return ok;
}

inline std::wstring backupStamp();
// Write to a sibling temp file, flush, then atomically publish the target.
inline bool writeFileAtomic(const std::wstring &p, const std::string &data, std::wstring *err = nullptr, bool createOnly = false) {
    std::wstring tmp = p + (createOnly ? L".launcher-new-" + backupStamp() + L".tmp" : L".launcher.tmp");
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, createOnly ? CREATE_NEW : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"cannot create a temporary file beside it"; return false; }
    DWORD put = 0; bool ok = true; size_t off = 0;
    while (off < data.size()) {
        DWORD want = (DWORD)std::min<size_t>(data.size() - off, 1u << 24);
        if (!WriteFile(h, data.data() + off, want, &put, nullptr) || put != want) { ok = false; break; }
        off += put;
    }
    if (ok) ok = FlushFileBuffers(h) != 0;
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); if (err) *err = L"cannot write the temporary file (disk full?)"; return false; }
    if (!MoveFileExW(tmp.c_str(), p.c_str(), (createOnly ? 0 : MOVEFILE_REPLACE_EXISTING) | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str()); if (err) *err = L"cannot replace the file (is it open or read-only?)"; return false;
    }
    return true;
}

inline std::string sha256(const std::string &data) {
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    unsigned char out[32] = {};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return "";
    if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        size_t off = 0;
        while (off < data.size()) {
            ULONG n = (ULONG)std::min<size_t>(data.size() - off, 1u << 24);
            BCryptHashData(h, (PUCHAR)data.data() + off, n, 0); off += n;
        }
        BCryptFinishHash(h, out, 32, 0);
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    static const char *hx = "0123456789abcdef";
    std::string r; for (unsigned char c : out) { r += hx[c >> 4]; r += hx[c & 15]; }
    return r;
}
inline std::string sha256File(const std::wstring &p) { std::string d; return readFile(p, d) ? sha256(d) : ""; }

struct FileInfo { bool present = false; unsigned long long size = 0; std::string modified; long long ageSec = -1;   /* seconds since the last write; -1 unknown */
    long long ageSeconds() const { return ageSec; } };
inline FileInfo info(const std::wstring &p) {
    FileInfo f; WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return f;
    f.present = true; f.size = ((unsigned long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    { FILETIME now; GetSystemTimeAsFileTime(&now); ULARGE_INTEGER a, b; a.LowPart = now.dwLowDateTime; a.HighPart = now.dwHighDateTime; b.LowPart = d.ftLastWriteTime.dwLowDateTime; b.HighPart = d.ftLastWriteTime.dwHighDateTime;
      f.ageSec = a.QuadPart >= b.QuadPart ? (long long)((a.QuadPart - b.QuadPart) / 10000000ull) : 0; }
    FILETIME lt; SYSTEMTIME st;
    if (FileTimeToLocalFileTime(&d.ftLastWriteTime, &lt) && FileTimeToSystemTime(&lt, &st)) {
        char b[32]; snprintf(b, sizeof b, "%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute); f.modified = b;
    }
    return f;
}

inline std::wstring stamp() {
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t b[32]; swprintf(b, 32, L"%04u%02u%02u-%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}

// Several explicit saves can happen in one second (or one timer tick). Keep
// every backup: a timestamp alone either rejects the later save or overwrites
// the earlier registry receipt. This suffix is unique within and across processes.
inline std::wstring backupStamp() {
    static volatile LONG serial = 0;
    return stamp() + L"-" + std::to_wstring(GetCurrentProcessId()) + L"-"
        + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(InterlockedIncrement(&serial));
}

inline bool processRunning(const wchar_t *exeName, DWORD *matchedPid = nullptr) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W e; e.dwSize = sizeof e; bool found = false;
    if (Process32FirstW(s, &e)) do { if (!_wcsicmp(e.szExeFile, exeName)) {
        if (matchedPid) *matchedPid = e.th32ProcessID;
        found = true; break;
    } } while (Process32NextW(s, &e));
    CloseHandle(s);
    return found;
}

// Used only for the launcher's read-only settings indicator on its UI thread.
// Never cache a negative result. Save/install/launch still check live processes.
class ProcessWatch {
    const wchar_t *first, *second;
    HANDLE process = nullptr;
public:
    ProcessWatch(const wchar_t *a, const wchar_t *b) : first(a), second(b) {}
    ProcessWatch(const ProcessWatch&) = delete;
    ProcessWatch& operator=(const ProcessWatch&) = delete;
    ~ProcessWatch() { if (process) CloseHandle(process); }
    bool running() {
        if (process) {
            if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) return true;
            CloseHandle(process); process = nullptr;
        }
        DWORD pid = 0;
        if (!processRunning(first, &pid) && !processRunning(second, &pid)) return false;
        // A process can exit and its PID can be reused between enumeration and open.
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (h) {
            wchar_t path[MAX_PATH]; DWORD n = MAX_PATH;
            if (QueryFullProcessImageNameW(h, 0, path, &n)) {
                const auto leaf = wcsrchr(path, L'\\');
                if (leaf && (!_wcsicmp(leaf + 1, first) || !_wcsicmp(leaf + 1, second))) process = h;
            }
            if (!process) CloseHandle(h);
        }
        return true;
    }
};

inline std::wstring regString(HKEY root, const wchar_t *sub, const wchar_t *name) {
    wchar_t buf[2048]; DWORD sz = sizeof buf;
    for (REGSAM view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
        sz = sizeof buf;
        if (RegGetValueW(root, sub, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | (view == KEY_WOW64_64KEY ? RRF_SUBKEY_WOW6464KEY : RRF_SUBKEY_WOW6432KEY), nullptr, buf, &sz) == ERROR_SUCCESS)
            return buf;
    }
    return L"";
}

// Files under a folder, relative paths, recursive.
inline void listFiles(const std::wstring &root, const std::wstring &rel, std::vector<std::wstring> &out, int depth = 0) {
    if (depth > 8) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(join(join(root, rel), L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; // never follow links out of the package
        std::wstring r = rel.empty() ? n : rel + L"\\" + n;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) listFiles(root, r, out, depth + 1);
        else out.push_back(r);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

} // namespace win
