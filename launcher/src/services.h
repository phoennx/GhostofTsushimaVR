// Launcher services: installation detection/install, configuration read/save, launch.
// Every action returns JSON (json::Writer text) for the UI. Errors carry a code and a player-readable message.
#pragma once
#include "win.h"
#include "json.h"
#include "ini.h"
#include "profile.h"
#include "../../mod/src/game_builds.h"
#include <shobjidl.h>
#include <shellapi.h>
#include <set>
#include <dxgi.h>

namespace svc {

static const wchar_t *kGameExe = L"GhostOfTsushima.exe";
static const wchar_t *kHostExe = L"GoTVRHost.exe";
static const wchar_t *kSteamAppId = L"2215430";
static const char *kOwnerDefaultsSha = "4e517a3b8265dd26ee5f3d9b2388e4a4305db8d04a6c0f78f373fded91ddbe63";

struct Error { std::string code, message; };

// ---------------------------------------------------------------- launcher-owned state (not the game INI)
// %LOCALAPPDATA%\GoTVR\Launcher\launcher.json  -> {"gameDir": "..."}
inline std::wstring stateDir() {
#ifdef GOTVR_TEST_STATE
    return win::join(win::exeDir(), L"test-launcher-state");
#else
    return win::join(win::knownFolder(FOLDERID_LocalAppData), L"GoTVR\\Launcher");
#endif
}
inline std::wstring statePath() { return win::join(stateDir(), L"launcher.json"); }
inline std::wstring savedGameDir() {
    std::string t; json::Value v;
    if (!win::readFile(statePath(), t) || !json::parse(t, v)) return L"";
    return win::wide(v.str("gameDir"));
}
inline void saveGameDir(const std::wstring &dir) {
    win::makeDirs(stateDir());
    json::Writer w; w.beginObject().kv("gameDir", win::utf8(dir)).endObject();
    win::writeFileAtomic(statePath(), w.text());
}

// ---------------------------------------------------------------- paths
// The settings folder of the mod that is in the game folder: GoTVR, or GoTVR-vr-test for a test build (profile.h).
inline std::wstring modDir(const std::wstring &game) { return prof::dir(game); }
inline std::wstring iniPath(const std::wstring &game) { return win::join(modDir(game), L"gotvr.ini"); }
inline bool isGameDir(const std::wstring &d) { return !d.empty() && win::isFile(win::join(d, kGameExe)); }
inline bool modInstalled(const std::wstring &d) {
    return win::isFile(win::join(d, L"xinput1_4.dll")) && (win::isFile(win::join(modDir(d), kHostExe)) || win::isFile(win::join(win::join(d, prof::kRelease), kHostExe)));
}
inline bool gameRunning() { return win::processRunning(kGameExe) || win::processRunning(kHostExe); }

// The mod payload that ships with the launcher: <launcher>\payload\ mirrors the game folder
// (xinput1_4.dll at the root, GoTVR\GoTVRHost.exe, GoTVR\openxr_loader.dll, GoTVR\fonts\...).
inline std::wstring payloadDir() { return win::join(win::resDir(), L"payload"); }
inline std::vector<std::wstring> payloadFiles() {
    std::vector<std::wstring> all, keep; win::listFiles(payloadDir(), L"", all);
    for (auto &f : all) {
        std::wstring lf = f; for (auto &c : lf) c = towlower(c);
        if (lf == L"gotvr\\gotvr.ini" || lf.find(L"..") != std::wstring::npos) continue; // settings are never part of the payload
        keep.push_back(f);
    }
    return keep;
}
inline bool payloadComplete() {
    std::wstring p = payloadDir();
    return win::isFile(win::join(p, L"xinput1_4.dll")) && win::isFile(win::join(p, L"GoTVR\\GoTVRHost.exe"));
}
inline std::wstring ownerDefaultsPath() { return win::join(win::resDir(), L"ui\\launcher\\defaults\\owner-defaults.ini"); }

// ---------------------------------------------------------------- Steam discovery
inline std::vector<std::wstring> vdfValues(const std::string &t, const std::string &key) {
    std::vector<std::wstring> out; std::string q = "\"" + key + "\"";
    size_t p = 0;
    while ((p = t.find(q, p)) != std::string::npos) {
        p += q.size();
        size_t a = t.find('"', p); if (a == std::string::npos) break;
        size_t b = a + 1; std::string v;
        while (b < t.size() && t[b] != '"') { if (t[b] == '\\' && b + 1 < t.size()) { v += t[b + 1]; b += 2; } else v += t[b++]; }
        out.push_back(win::wide(v)); p = b + 1;
    }
    return out;
}
struct Candidate { std::wstring dir; std::string source; };
inline std::vector<Candidate> candidates() {
    std::vector<Candidate> c; std::set<std::wstring> seen;
    auto add = [&](const std::wstring &d, const char *src) {
        std::wstring f = win::fullPath(d); if (f.empty()) return;
        std::wstring k = f; for (auto &ch : k) ch = towlower(ch);
        if (seen.count(k) || !isGameDir(f)) return;
        seen.insert(k); c.push_back({f, src});
    };
    add(savedGameDir(), "saved");
    std::vector<std::wstring> steamRoots = {
        win::regString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"),
        win::regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"),
        win::regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"),
    };
    std::vector<std::wstring> libs;
    for (auto &r : steamRoots) {
        if (r.empty()) continue;
        libs.push_back(r);
        std::string t;
        if (win::readFile(win::join(r, L"steamapps\\libraryfolders.vdf"), t)) for (auto &l : vdfValues(t, "path")) libs.push_back(l);
    }
    for (auto &l : libs) {
        std::string acf;
        std::wstring manifest = win::join(l, std::wstring(L"steamapps\\appmanifest_") + kSteamAppId + L".acf");
        if (win::readFile(manifest, acf)) for (auto &dir : vdfValues(acf, "installdir")) add(win::join(win::join(l, L"steamapps\\common"), dir), "steam");
        add(win::join(l, L"steamapps\\common\\Ghost of Tsushima DIRECTOR'S CUT"), "steam");
    }
    add(win::regString(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App ") + kSteamAppId).c_str(), L"InstallLocation"), "registry");
    return c;
}

// the link time of the game exe in this folder (0 = could not be read)
inline unsigned gameStamp(const std::wstring &dir) {
    HANDLE h = CreateFileW(win::join(dir, kGameExe).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    unsigned char b[4096]; DWORD got = 0; const bool ok = ReadFile(h, b, sizeof b, &got, nullptr) != 0; CloseHandle(h);
    if (!ok || got < 0x40 || b[0] != 'M' || b[1] != 'Z') return 0;
    unsigned e = 0; memcpy(&e, b + 0x3C, 4); if (e > got || got - e < 12 || memcmp(b + e, "PE\0\0", 4)) return 0;
    unsigned ts = 0; memcpy(&ts, b + e + 8, 4); return ts;
}
// "supported" = the build this mod hooks, "other" = another game version (the mod stays off), "unknown" = the exe could not be read
inline const char *gameBuild(const std::wstring &dir) { const unsigned s = gameStamp(dir); return !s ? "unknown" : game_builds::find(s) ? "supported" : "other"; }

// The graphics cards Windows presents (DXGI), for the launcher's "DLSS needs an NVIDIA RTX card" notice. dlss = an NVIDIA adapter whose name carries RTX
// (DLSS and DLSS frame generation do not run on GTX, AMD or Intel cards). Read once: the adapters do not change while the launcher is open.
inline std::string gpuJson() {
    static std::string cached; if (!cached.empty()) return cached;
    json::Writer w; w.beginObject(); bool any = false, dlss = false; w.key("adapters").beginArray();
    IDXGIFactory1 *f = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&f)) && f) {
        for (UINT i = 0; i < 16; ++i) {
            IDXGIAdapter1 *a = nullptr; if (FAILED(f->EnumAdapters1(i, &a)) || !a) break;
            DXGI_ADAPTER_DESC1 d{};
            if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                const std::string n = win::utf8(d.Description); any = true; if (d.VendorId == 0x10DE && n.find("RTX") != std::string::npos) dlss = true;
                LARGE_INTEGER driver{};
                const HRESULT driverResult = a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
                char version[64] = {};
                if (SUCCEEDED(driverResult)) snprintf(version, sizeof version, "%u.%u.%u.%u",
                    HIWORD(driver.HighPart), LOWORD(driver.HighPart), HIWORD(driver.LowPart), LOWORD(driver.LowPart));
                w.beginObject().kv("name", n).kvInt("vendor", (long long)d.VendorId)
                    .kvInt("device", (long long)d.DeviceId).kvInt("memoryMb", (long long)(d.DedicatedVideoMemory >> 20))
                    .kv("driverVersion", version).kv("driverVersionKnown", SUCCEEDED(driverResult)).endObject();
            }
            a->Release();
        }
        f->Release();
    }
    w.endArray(); w.kv("known", any).kv("dlss", dlss); w.endObject(); cached = w.text(); return cached;
}

// ---------------------------------------------------------------- JSON fragments
inline void fileJson(json::Writer &w, const std::string &name, const std::wstring &path, bool hash) {
    win::FileInfo f = win::info(path);
    w.key(name).beginObject().kv("path", win::utf8(path)).kv("present", f.present);
    if (f.present) {
        w.kvInt("size", (long long)f.size).kv("modified", f.modified);
        if (hash) w.kv("sha256", win::sha256File(path));
    }
    w.endObject();
}

inline bool sameBytes(const std::wstring &a, const std::wstring &b);
// Is every mod file of this launcher's package in the game folder, byte for byte? (After a launcher update it is not: Setup offers them.)
inline bool matchesPackage(const std::wstring &dir) {
    if (!payloadComplete() || !modInstalled(dir)) return false;
    for (auto &f : payloadFiles()) if (!sameBytes(win::join(payloadDir(), f), win::join(dir, f))) return false;
    return true;
}

inline void installationJson(json::Writer &w, const std::wstring &dir, const std::string &source) {
    w.beginObject();
    w.kv("dir", win::utf8(dir)).kv("source", source).kv("gameFound", isGameDir(dir)).kv("modInstalled", modInstalled(dir)).kv("matchesPackage", matchesPackage(dir))
     .kv("profile", win::utf8(prof::name(dir))).kv("testBuild", prof::isTest(dir)).kv("gameBuild", std::string(gameBuild(dir)));
    fileJson(w, "dll", win::join(dir, L"xinput1_4.dll"), true);
    fileJson(w, "host", win::join(modDir(dir), kHostExe), true);
    {   // does the installed GoTVRHost carry the 2026-11-08 controller layout (Steam Frame profile, Index menu on the left trackpad)?
        std::string hb; bool has = win::readFile(win::join(modDir(dir), kHostExe), hb) && hb.find("frame_controller_valve") != std::string::npos;
        w.kv("hostFrameLayout", has); }
    fileJson(w, "loader", win::join(modDir(dir), L"openxr_loader.dll"), false);
    fileJson(w, "ini", iniPath(dir), false);
    fileJson(w, "log", win::join(modDir(dir), L"gotvr.log"), false);
    fileJson(w, "hostLog", win::join(modDir(dir), L"host.log"), false);
    w.endObject();
}

inline std::string validateJson(const std::wstring &raw) {
    json::Writer w; w.beginObject();
    std::wstring d = win::fullPath(raw);
    // Accept the common folder as a convenience: steamapps\common -> its Ghost of Tsushima folder.
    if (!isGameDir(d) && isGameDir(win::join(d, L"Ghost of Tsushima DIRECTOR'S CUT"))) d = win::join(d, L"Ghost of Tsushima DIRECTOR'S CUT");
    bool ok = isGameDir(d);
    w.kv("dir", win::utf8(d)).kv("valid", ok);
    if (!ok) w.kv("reason", d.empty() ? "No folder was chosen." : "GhostOfTsushima.exe is not in this folder. Choose the folder that contains it.");
    else w.kv("modInstalled", modInstalled(d)).kv("iniPresent", win::isFile(iniPath(d)));
    w.endObject();
    return w.text();
}

inline std::string payloadJson() {
    json::Writer w; w.beginObject().kv("dir", win::utf8(payloadDir())).kv("complete", payloadComplete());
    w.key("files").beginArray();
    for (auto &f : payloadFiles()) {
        win::FileInfo i = win::info(win::join(payloadDir(), f));
        w.beginObject().kv("path", win::utf8(f)).kvInt("size", (long long)i.size).endObject();
    }
    w.endArray();
    w.kv("ownerDefaults", win::isFile(ownerDefaultsPath()));
    w.endObject();
    return w.text();
}

// ---------------------------------------------------------------- actions
inline std::string inspect() {
    auto cs = candidates();
    int pick = -1;
    for (size_t i = 0; i < cs.size(); ++i) if (modInstalled(cs[i].dir)) { pick = (int)i; break; }
    if (pick < 0 && !cs.empty()) pick = 0;
    json::Writer w; w.beginObject();
    w.kv("gameRunning", gameRunning());
    w.key("installation");
    if (pick >= 0) installationJson(w, cs[pick].dir, cs[pick].source); else w.null();
    w.key("candidates").beginArray();
    for (auto &c : cs) w.beginObject().kv("dir", win::utf8(c.dir)).kv("source", c.source).kv("modInstalled", modInstalled(c.dir)).endObject();
    w.endArray();
    w.key("payload").raw(payloadJson());
    w.key("gpu").raw(gpuJson());
    w.endObject();
    return w.text();
}

inline std::string inspectDir(const std::wstring &dir) {
    json::Writer w; w.beginObject().kv("gameRunning", gameRunning()).key("installation");
    installationJson(w, win::fullPath(dir), "chosen");
    w.key("payload").raw(payloadJson()).key("gpu").raw(gpuJson()).endObject();
    return w.text();
}

inline std::string pickFolder(HWND owner, const std::wstring &start, Error &err) {
    IFileOpenDialog *dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) { err = {"unavailable", "The Windows folder picker could not be opened."}; return ""; }
    DWORD opt = 0; dlg->GetOptions(&opt);
    dlg->SetOptions(opt | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetTitle(L"Choose your Ghost of Tsushima DIRECTOR'S CUT folder");
    dlg->SetOkButtonLabel(L"Use this folder");
    if (!start.empty() && win::isDir(start)) {
        IShellItem *si = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&si)))) { dlg->SetFolder(si); si->Release(); }
    }
    std::string out;
    HRESULT hr = dlg->Show(owner);
    if (SUCCEEDED(hr)) {
        IShellItem *res = nullptr; PWSTR p = nullptr;
        if (SUCCEEDED(dlg->GetResult(&res)) && SUCCEEDED(res->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
            out = validateJson(p); CoTaskMemFree(p);
        }
        if (res) res->Release();
    }
    dlg->Release();
    if (out.empty()) { json::Writer w; w.beginObject().kv("cancelled", true).endObject(); return w.text(); }
    return out;
}

inline bool sameBytes(const std::wstring &a, const std::wstring &b) {
    std::string x, y; return win::readFile(a, x) && win::readFile(b, y) && x == y;
}

inline std::string install(const std::wstring &rawDir, Error &err) {
    std::wstring dir = win::fullPath(rawDir);
    if (!isGameDir(dir)) { err = {"invalid", "GhostOfTsushima.exe is not in that folder."}; return ""; }
    if (gameRunning()) { err = {"running", "Close Ghost of Tsushima (and GoTVRHost) before installing."}; return ""; }
    if (!payloadComplete()) { err = {"nopayload", "This launcher package does not contain the mod files (its payload folder is missing or incomplete), so nothing was installed."}; return ""; }

    std::wstring backup = win::join(modDir(dir), L"backups\\launcher-" + win::stamp());
    std::vector<std::wstring> files = payloadFiles();
    struct Done { std::wstring rel; bool backedUp; bool unchanged; };
    std::vector<Done> done;
    for (auto &rel : files) {
        std::wstring src = win::join(payloadDir(), rel), dst = win::join(dir, rel);
        if (win::isFile(dst) && sameBytes(src, dst)) { done.push_back({rel, false, true}); continue; }
        bool backed = false;
        if (win::isFile(dst)) {
            std::wstring b = win::join(backup, rel);
            if (!win::makeDirs(win::parent(b)) || !CopyFileW(dst.c_str(), b.c_str(), FALSE)) { err = {"io", "Could not back up " + win::utf8(dst) + ". Nothing further was changed."}; return ""; }
            backed = true;
        }
        if (!win::makeDirs(win::parent(dst))) { err = {"io", "Could not create " + win::utf8(win::parent(dst)) + "."}; return ""; }
        std::wstring tmp = dst + L".launcher.tmp";
        if (!CopyFileW(src.c_str(), tmp.c_str(), FALSE) || !MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmp.c_str());
            err = {"io", "Could not write " + win::utf8(dst) + (backed ? ". The previous file is in " + win::utf8(backup) + "." : ".")}; return "";
        }
        if (!sameBytes(src, dst)) { err = {"verify", "The copy of " + win::utf8(rel) + " did not verify. Check the disk and try again."}; return ""; }
        done.push_back({rel, backed, false});
    }

    // Settings: an existing gotvr.ini is never touched. A missing one gets the owner's captured profile, byte for byte.
    std::string iniAction = "kept";
    std::wstring ini = iniPath(dir);
    if (!win::isFile(ini)) {
        std::string defaults;
        if (!win::readFile(ownerDefaultsPath(), defaults) || win::sha256(defaults) != kOwnerDefaultsSha) {
            err = {"defaults", "The mod files were installed, but the owner settings profile in this launcher package is missing or altered, so no gotvr.ini was written."}; return "";
        }
        std::wstring e;
        if (!win::writeFileAtomic(ini, defaults, &e)) { err = {"io", "The mod files were installed, but gotvr.ini could not be written: " + win::utf8(e) + "."}; return ""; }
        iniAction = "created";
    }
    saveGameDir(dir);

    json::Writer w; w.beginObject().kv("dir", win::utf8(dir)).kv("ini", iniAction);
    w.kv("backupDir", win::isDir(backup) ? win::utf8(backup) : std::string());
    w.key("files").beginArray();
    for (auto &d : done) w.beginObject().kv("path", win::utf8(d.rel)).kv("backedUp", d.backedUp).kv("unchanged", d.unchanged).endObject();
    w.endArray().endObject();
    return w.text();
}

inline std::string configJson(const std::wstring &dir) {
    json::Writer w; w.beginObject();
    std::wstring p = iniPath(dir);
    std::string t;
    w.kv("path", win::utf8(p));
    if (!win::readFile(p, t)) { w.kv("exists", false).endObject(); return w.text(); }
    ini::Section s = ini::read(t);
    w.kv("exists", true).kv("revision", win::sha256(t)).kv("hasSection", s.found);
    w.key("values").beginObject();
    for (auto &k : s.order) w.kv(s.spelling[k], s.keys[k][0].value);
    w.endObject();
    w.key("duplicates").beginArray();
    for (auto &k : s.order) if (s.keys[k].size() > 1) w.str(s.spelling[k]);
    w.endArray().endObject();
    return w.text();
}

inline std::string saveConfig(const std::wstring &dir, const json::Value &patch, const std::string &revision, Error &err) {
    if (gameRunning()) { err = {"running", "Close the game before saving. The mod reads and writes gotvr.ini while it runs."}; return ""; }
    std::wstring p = iniPath(dir);
    std::string t;
    if (!win::readFile(p, t)) { err = {"missing", "gotvr.ini was not found at " + win::utf8(p) + "."}; return ""; }
    if (win::sha256(t) != revision) { err = {"changed", "gotvr.ini changed outside the launcher since it was loaded. Nothing was saved."}; return ""; }
    if (patch.type != json::Value::Object || patch.o.empty()) { err = {"empty", "There are no changes to save."}; return ""; }
    std::vector<std::pair<std::string, std::string>> edits;
    for (auto &kv : patch.o) {
        if (kv.second.type != json::Value::String) { err = {"invalid", "Invalid value for " + kv.first + "."}; return ""; }
        edits.push_back({kv.first, kv.second.s});
    }
    ini::PatchResult r = ini::patch(t, edits);
    if (!r.ok) { err = {r.code, r.error}; return ""; }
    if (r.text != t) {
        std::wstring backup = p + L".launcher-" + win::stamp() + L".bak";
        if (!CopyFileW(p.c_str(), backup.c_str(), TRUE)) { err = {"io", "Could not back up gotvr.ini, so nothing was saved."}; return ""; }
        std::wstring e;
        if (!win::writeFileAtomic(p, r.text, &e)) { err = {"io", "gotvr.ini was not saved: " + win::utf8(e) + ". Your file is unchanged."}; return ""; }
        std::string back;
        if (!win::readFile(p, back) || back != r.text) {
            CopyFileW(backup.c_str(), p.c_str(), FALSE); // roll back to the backup
            err = {"verify", "gotvr.ini did not read back correctly; the previous file was restored."}; return "";
        }
    }
    json::Writer w; w.beginObject();
    w.key("config").raw(configJson(dir));
    w.key("changed").beginArray(); for (auto &k : r.changed) w.str(k); w.endArray();
    w.key("appended").beginArray(); for (auto &k : r.appended) w.str(k); w.endArray();
    w.endObject();
    return w.text();
}

inline std::string launch(const std::wstring &dir, Error &err) {
    if (!modInstalled(dir)) { err = {"notinstalled", "GoTVR is not installed in the game folder."}; return ""; }
    if (gameRunning()) { err = {"running", "Ghost of Tsushima (or GoTVRHost) is already running."}; return ""; }
    std::wstring url = std::wstring(L"steam://rungameid/") + kSteamAppId;
    HINSTANCE h = ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)h <= 32) { err = {"steam", "Steam did not accept the launch request. Is Steam installed?"}; return ""; }
    json::Writer w; w.beginObject().kv("requested", true).kv("via", "steam").endObject();
    return w.text();
}

inline std::string openFolder(const std::wstring &dir, const std::string &which, Error &err) {
    std::wstring target = which == "mod" ? modDir(dir) : dir;
    if (!win::isDir(target)) { err = {"missing", "That folder does not exist."}; return ""; }
    ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    json::Writer w; w.beginObject().kv("opened", true).endObject();
    return w.text();
}

} // namespace svc
