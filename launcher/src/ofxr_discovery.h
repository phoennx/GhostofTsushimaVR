#pragma once
// Shared by the out-of-process headset check and host. Keep layer settings
// process-local. The Khronos Windows loader ignores the private search path
// above medium integrity, even if SetEnvironmentVariableW succeeded.
#include <windows.h>
#include <string>
namespace ofxr_discovery {
inline DWORD integrity(HANDLE process = GetCurrentProcess()) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return 0;
    alignas(TOKEN_MANDATORY_LABEL) BYTE data[sizeof(TOKEN_MANDATORY_LABEL)+SECURITY_MAX_SID_SIZE]{};
    DWORD length = 0, rid = 0;
    if (GetTokenInformation(token, TokenIntegrityLevel, data, sizeof(data), &length)) {
        PSID sid = reinterpret_cast<TOKEN_MANDATORY_LABEL *>(data)->Label.Sid;
        if (sid && IsValidSid(sid)) {
            const unsigned n = *GetSidSubAuthorityCount(sid);
            if (n) rid = *GetSidSubAuthority(sid, n-1);
        }
    }
    CloseHandle(token);
    return rid;
}
inline bool restricted(DWORD rid) { return rid > SECURITY_MANDATORY_MEDIUM_RID; }
inline bool privatePath(const std::wstring &dir) {
    constexpr auto key = L"XR_API_LAYER_PATH";
    if (dir.empty() || dir.find(L';') != std::wstring::npos) return false;
    std::wstring path = dir + L"\\OFXR";
    const DWORD n = GetEnvironmentVariableW(key, nullptr, 0);
    if (n) {
        std::wstring inherited(n, L'\0');
        const DWORD used = GetEnvironmentVariableW(key, &inherited[0], n);
        if (used >= n) return false;
        inherited.resize(used);
        for (size_t start = 0; start < used;) {
            const size_t end = inherited.find(L';',start);
            const auto part = inherited.substr(start,end-start);
            if (!part.empty() && _wcsicmp(part.c_str(), (dir+L"\\OFXR").c_str()))
                path += L";"+part;
            if (end == std::wstring::npos) break;
            start = end+1;
        }
    }
    if (path.size() >= 32767 || !SetEnvironmentVariableW(key,path.c_str())) return false;
    std::wstring value(path.size()+1,L'\0');
    return GetEnvironmentVariableW(key,&value[0],DWORD(value.size())) == path.size() &&
           value.compare(0,path.size(),path) == 0;
}
} // namespace ofxr_discovery
