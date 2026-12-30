// Headset probe. The child side runs in "GoTVRLauncher.exe --probe-xr <GoTVR folder> <runtime manifest or ->" and prints JSON;
// the parent side starts it, waits (bounded) and returns what it printed. A runtime crash or hang cannot take the launcher down.
#pragma once
#include "win.h"
#include "json.h"
#define XR_NO_PROTOTYPES
#include <openxr/openxr.h>
#include "ofxr_discovery.h"
#include "../../mod/src/ofxr_startup.h"

namespace probe {

inline int child(const std::wstring &modDir, const std::wstring &manifest) {
    json::Writer w; w.beginObject();
    auto finish = [&](const char *error) {
        if (error) w.kv("error", error);
        w.endObject();
        DWORD n; HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (out && out != INVALID_HANDLE_VALUE) WriteFile(out, w.text().data(), (DWORD)w.text().size(), &n, nullptr);
        return error ? 1 : 0;
    };
    if (!manifest.empty() && manifest != L"-") SetEnvironmentVariableW(L"XR_RUNTIME_JSON", manifest.c_str());
    SetEnvironmentVariableW(L"XRFG_DISABLE_OFXR_BRIDGE", L"1"); // as GoTVRHost: OFXR's global tray layer stays out
    // Enumerate only. Do not enable frame generation during a headset probe.
    const bool checkOFXR=win::isFile(win::join(modDir,L"OFXR\\XR_APILAYER_OFXRBridge.json"));
    const bool pathOK=checkOFXR && ofxr_discovery::privatePath(modDir);
    SetDllDirectoryW(modDir.c_str());
    HMODULE loader = LoadLibraryExW(win::join(modDir, L"openxr_loader.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!loader) return finish("GoTVR\\openxr_loader.dll could not be loaded.");
    auto gipa = (PFN_xrGetInstanceProcAddr)(void *)GetProcAddress(loader, "xrGetInstanceProcAddr");
    if (!gipa) return finish("openxr_loader.dll has no xrGetInstanceProcAddr.");
    if (checkOFXR) {
        PFN_xrEnumerateApiLayerProperties list = nullptr;
        gipa(XR_NULL_HANDLE,"xrEnumerateApiLayerProperties",(PFN_xrVoidFunction *)&list);
        const auto layer=ofxr_startup::census(list,[](const XrApiLayerProperties &,uint32_t){});
        w.kv("ofxrDiscovery",ofxr_discovery::restricted(ofxr_discovery::integrity()) ? "restricted" :
             !pathOK ? "path" : layer==ofxr_startup::Status::present ? "listed" :
             layer==ofxr_startup::Status::absent ? "missing" : "unknown");
    }
    PFN_xrCreateInstance create = nullptr;
    gipa(XR_NULL_HANDLE, "xrCreateInstance", (PFN_xrVoidFunction *)&create);
    if (!create) return finish("The OpenXR loader is not usable.");
    XrInstanceCreateInfo ci = {XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy(ci.applicationInfo.applicationName, "GoTVR Launcher headset check");
    strcpy(ci.applicationInfo.engineName, "GoTVR");
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34);
    XrInstance inst = XR_NULL_HANDLE;
    XrResult r = create(&ci, &inst);
    if (XR_FAILED(r)) {
        char b[160]; snprintf(b, sizeof b, "The OpenXR runtime did not start (error %d). Is it installed and running?", (int)r);
        return finish(b);
    }
    PFN_xrGetInstanceProperties props = nullptr; PFN_xrGetSystem getSystem = nullptr; PFN_xrGetSystemProperties sysProps = nullptr;
    PFN_xrDestroyInstance destroy = nullptr;
    gipa(inst, "xrGetInstanceProperties", (PFN_xrVoidFunction *)&props);
    gipa(inst, "xrGetSystem", (PFN_xrVoidFunction *)&getSystem);
    gipa(inst, "xrGetSystemProperties", (PFN_xrVoidFunction *)&sysProps);
    gipa(inst, "xrDestroyInstance", (PFN_xrVoidFunction *)&destroy);
    XrInstanceProperties ip = {XR_TYPE_INSTANCE_PROPERTIES};
    if (props && XR_SUCCEEDED(props(inst, &ip))) {
        char v[32]; snprintf(v, sizeof v, "%u.%u.%u", XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion));
        w.kv("runtime", ip.runtimeName).kv("runtimeVersion", v);
    }
    XrSystemGetInfo gi = {XR_TYPE_SYSTEM_GET_INFO}; gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId sys = XR_NULL_SYSTEM_ID;
    // A headset that is asleep or not connected answers FORM_FACTOR_UNAVAILABLE; ask a few times.
    for (int i = 0; i < 6; ++i) { r = getSystem ? getSystem(inst, &gi, &sys) : XR_ERROR_FUNCTION_UNSUPPORTED; if (r != XR_ERROR_FORM_FACTOR_UNAVAILABLE) break; Sleep(500); }
    const char *err = nullptr;
    if (XR_SUCCEEDED(r)) {
        XrSystemProperties sp = {XR_TYPE_SYSTEM_PROPERTIES};
        if (sysProps && XR_SUCCEEDED(sysProps(inst, sys, &sp))) {
            w.kv("headset", sp.systemName).kvInt("vendorId", sp.vendorId)
             .kvInt("maxWidth", sp.graphicsProperties.maxSwapchainImageWidth).kvInt("maxHeight", sp.graphicsProperties.maxSwapchainImageHeight)
             .kv("positionTracking", sp.trackingProperties.positionTracking != XR_FALSE);
        }
    } else err = r == XR_ERROR_FORM_FACTOR_UNAVAILABLE ? "The runtime is running but no headset is connected or awake." : "The runtime did not report a headset.";
    if (destroy) destroy(inst);
    return finish(err);
}

// Parent: run the child with a timeout. Returns the child's JSON, or an error.
inline std::string run(const std::wstring &modDir, const std::wstring &manifest, std::string &error, DWORD timeoutMs = 45000) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { error = "Could not start the headset check."; return ""; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    wchar_t self[MAX_PATH * 2]; GetModuleFileNameW(nullptr, self, MAX_PATH * 2);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" --probe-xr \"" + modDir + L"\" \"" + (manifest.empty() ? L"-" : manifest) + L"\"";
    STARTUPINFOW si = {sizeof si}; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nullptr;
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end()); buf.push_back(0);
    BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, modDir.c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); error = "Could not start the headset check."; return ""; }
    std::string out; DWORD start = GetTickCount();
    for (;;) {
        DWORD avail = 0;
        while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
            char b[4096]; DWORD n = 0;
            if (!ReadFile(rd, b, std::min<DWORD>(avail, sizeof b), &n, nullptr) || !n) break;
            out.append(b, n);
        }
        if (WaitForSingleObject(pi.hProcess, 100) == WAIT_OBJECT_0) {
            DWORD n = 0; char b[4096];
            while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail && ReadFile(rd, b, std::min<DWORD>(avail, sizeof b), &n, nullptr) && n) out.append(b, n);
            break;
        }
        if (GetTickCount() - start > timeoutMs) { TerminateProcess(pi.hProcess, 1); error = "The headset check timed out. The runtime may be waiting for the headset."; break; }
    }
    CloseHandle(rd); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if (!error.empty()) return "";
    json::Value v;
    if (!json::parse(out, v)) { error = "The headset check ended without an answer (the runtime may have crashed)."; return ""; }
    return out;
}

} // namespace probe
