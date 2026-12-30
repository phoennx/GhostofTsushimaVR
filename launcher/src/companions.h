// Optional companions: OFXR Bridge (frame generation in GoTVRHost) and Cheeky Foveated DLSS (foveated DLSS SR in the game).
// Detection reads the installed files. Updates come only from the projects' official GitHub releases:
//   OFXR   https://github.com/tig3rmast3r/OFXR-Bridge          -> the runtime DLLs of the archive's ofxr folder go into GoTVR/OFXR
//   Cheeky https://github.com/ClarkCheekyKent/CheekyFoveatedDLSS -> the Standalone ZIP's CheekyFoveatedDLSS\ folder into the game folder
// Every download is checked against the SHA-256 digest GitHub publishes for the asset (and OFXR's own SHA256SUMS.txt).
// Replaced files are backed up first. Settings files (CheekyFoveatedDLSS.ini, ofxr_bridge.ini, profiles, gotvr.ini) are never overwritten.
#pragma once
#include "win.h"
#include "json.h"
#include "profile.h"
#include "ofxr_manual.h"
#include "ofxr_discovery.h"
#include "net.h"
#include "zip.h"
#include <shellapi.h>
#include <map>
#include <mutex>
#include <functional>

namespace comp {

// pin: the only release the launcher offers or installs. Cheeky is pinned to v0.6.3, the version GoTVR's AFW patch is built
// on; a newer Cheeky can change anything the patch relies on, so it is not offered until GoTVR is updated for it.
// pinSha: the SHA-256 of that release's Standalone ZIP as GitHub publishes it; a re-uploaded or changed file is refused.
struct Pkg { std::string id, name, repo, pin, pinSha; };
inline const std::vector<Pkg> &pkgs() {
    static const std::vector<Pkg> p = {{"ofxr", "OFXR Bridge", "tig3rmast3r/OFXR-Bridge", "", ""},
        {"cheeky", "Cheeky Foveated DLSS", "ClarkCheekyKent/CheekyFoveatedDLSS", "v0.6.3", "ac8b031f101e3f4043cf1b8a1a4d2dffb88d9c4ac04f096964343477d69d5752"}};
    return p;
}
inline constexpr char approvedOfxrTag[] = "0.3.3-nightly-v994";
inline const Pkg *find(const std::string &id) { for (auto &p : pkgs()) if (p.id == id) return &p; return nullptr; }

inline std::string lowerA(std::string s) { for (auto &c : s) c = (char)tolower((unsigned char)c); return s; }
inline bool fileContains(const std::wstring &p, const char *needle) { std::string d; return win::readFile(p, d) && d.find(needle) != std::string::npos; }

static const char *kOfxrFiles[] = {"XR_APILAYER_XRFrameBridge_diagnostic.dll", "nvngx_dlssg.dll", "nvngx.dll_dlssg.dll", "nvngx.dll_dlssnr.dll",
                                   "ofxr_amd_fidelityfx_framegeneration_dx12.dll", "PDAFWPlugin.dll", "OFXR_vulkan_queue_layer.dll"};
static const char *kOfxrSettings =
    "[ofxr]\r\nenabled=0\r\nbackend=fidelityfx\r\nframe_generation=dlss\r\nmotion_vectors=dlss\r\ndlssg_resolution=100\r\ndeep_pipeline=1\r\n"
    "triple_frame_gen=0\r\ncapture_at_end_frame=1\r\nafw_only=0\r\nsteamvr_separate_queue=1\r\npacing=auto\r\npacing_mode=1\r\n"
    "[diagnostics]\r\nlogging_enabled=0\r\nmax_file_mb=32\r\n[overlay]\r\nposition=off\r\n"; // as tools/install_render_candidate.py, except
    // OFXR's diagnostic log: off for a regular install (owner, 22 Nov 2026 - it wrote 2,400 records a second from the VR frame thread). The developer tool keeps it on.

// The autonomous profile reads numeric [ofxr] values. These match the
// effective defaults of earlier installs and keep the headset overlay off.
static const char *kOfxrProfileSettings =
    "[ofxr]\r\nenabled=0\r\nbackend=2\r\nframe_generation=0\r\nmotion_vectors=0\r\n"
    "triple_frame_gen=0\r\nafw_only=0\r\npacing_mode=1\r\ndiagnostics=0\r\noverlay_enabled=0\r\noverlay_position=0\r\n";

inline std::wstring ofxrDir(const std::wstring &game) { return win::join(game, L"GoTVR\\OFXR"); }
inline std::wstring cheekyDir(const std::wstring &game) { return win::join(game, L"CheekyFoveatedDLSS"); }

// SHA-256 of the runtime inside the pinned standalone archive, and of the
// v0.6.3 static GoTVR extension "afw3" built per cheeky-afw/BUILD.txt: the AFW
// extension plus native stereo (each evaluation's eye and projection place the fovea).
inline constexpr char kCheekyStockSha[] = "7333ca613afda6770c0433dbaf54de2c324016714ed585555548536ea762509d";
inline constexpr char kCheekyAfw2Sha[] = "29e3a9e733cde730290d3056bc05fd6fe21e53965cd75e81476ec2c9dcc9d39c";
inline constexpr char kCheekyPatchedSha[] = "2a6a84ba82054d49d172b496f81fc47d39e079768ca225d8f1b8b477fe196c22";
// Earlier GoTVR builds ("afw1": AFW only). The patch replaces them with afw3:
// the timestamp-free static build, and the first installed one (two PE timestamps differ).
inline constexpr char kCheekyAfw1Sha[] = "be8b15fa21f6473b1180adce3ecd7507ff6cf18243a3f5ff24e3465c588f6a60";
inline constexpr char kCheekyPriorPatchedSha[] = "b89811c43b03574cc11a878f45a0cc64b2a6ff8ef944e972729a6fbce57df4bc";
inline constexpr wchar_t kCheekyRuntimeRel[] = L"CheekyFoveatedDLSS\\CheekyFoveatedDLSSRuntime.dll";

// ---------------------------------------------------------------- detection
// Steam normally starts the game, so the launcher's own token is not enough.
inline bool steamAboveMedium() {
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return false;
    DWORD session=0;
    const bool haveSession=ProcessIdToSessionId(GetCurrentProcessId(),&session);
    bool high=false;
    PROCESSENTRY32W e{sizeof(e)};
    if(Process32FirstW(snapshot,&e))do {
        if(_wcsicmp(e.szExeFile,L"steam.exe"))continue;
        DWORD other=0;
        if(haveSession && ProcessIdToSessionId(e.th32ProcessID,&other) && session!=other)continue;
        HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID);
        if(proc){high=ofxr_discovery::restricted(ofxr_discovery::integrity(proc));CloseHandle(proc);}
        if(high)break;
    }while(Process32NextW(snapshot,&e));
    CloseHandle(snapshot);
    return high;
}
inline void ofxrJson(json::Writer &w, const std::wstring &game) {
    const std::wstring manifest = win::join(prof::dir(game), L"OFXR\\XR_APILAYER_OFXRBridge.json");
    const std::wstring d = prof::ofxrLayerDir(game);
    const auto local = ofxr_manual::inspect(manifest);
    const bool installed = ofxr_manual::readyIn(local,d);
    w.kv("steamAboveMedium",installed && steamAboveMedium())
     .kv("launcherAboveMedium",ofxr_discovery::restricted(ofxr_discovery::integrity()));
    const auto manual = installed ? ofxr_manual::Install{} : ofxr_manual::discover(game);
    w.kv("manualRegistered",manual.registered).kv("manualReady",manual.ready).kv("manualVersion",manual.version)
     .kv("manualReason",manual.reason).kv("manualDir",win::utf8(manual.directory));
    int present = 0; w.key("files").beginArray();
    for (auto f : kOfxrFiles) { bool ok = win::isFile(win::join(d, win::wide(f))); present += ok; w.beginObject().kv("name", f).kv("present", ok).endObject(); }
    w.endArray();
    w.kv("installed",installed).kv("version",local.version.empty() ? std::string() : "v"+local.version)
     .kv("manifest", win::isFile(manifest)).kvInt("filesPresent", present).kvInt("filesExpected", (long long)(sizeof kOfxrFiles / sizeof *kOfxrFiles))
     .kv("settings", win::isFile(win::join(d, L"ofxr_bridge.ini"))).kv("dir", win::utf8(d));
}

inline void cheekyJson(json::Writer &w, const std::wstring &game) {
    std::wstring d = cheekyDir(game);
    std::wstring hostDll = win::join(d, L"CheekyFoveatedDLSSHost.dll"), runtimeDll = win::join(d, L"CheekyFoveatedDLSSRuntime.dll");
    bool installed = win::isFile(hostDll) && win::isFile(runtimeDll);
    std::string version, status;
    std::string t; json::Value v;
    if (win::readFile(win::join(prof::dir(game), L"cheeky-status.json"), t) && json::parse(t, v)) { version = v.str("version"); status = "from the last game session"; }
    std::string runtimeBytes;
    if (installed) win::readFile(runtimeDll, runtimeBytes);
    const auto hash = runtimeBytes.empty() ? std::string() : win::sha256(runtimeBytes);
    const bool pinnedBuild = hash == kCheekyStockSha || hash == kCheekyPatchedSha ||
                             hash == kCheekyAfw2Sha || hash == kCheekyAfw1Sha || hash == kCheekyPriorPatchedSha;
    const bool currentPatch = hash == kCheekyPatchedSha;
    const bool gotvrBuild = runtimeBytes.find("CheekyRuntime_BeginHostAfwV1") != std::string::npos;
    const bool gotvrNative = gotvrBuild && runtimeBytes.find("host_afw_native_begins") != std::string::npos;
    if (pinnedBuild) { version = "v0.6.3"; status = "from the installed runtime"; }
    std::string loader;
    for (const wchar_t *l : {L"dxgi.dll", L"version.dll"}) { std::wstring p = win::join(game, l); if (win::isFile(p) && fileContains(p, "Cheeky")) loader = win::utf8(l); }
    win::FileInfo ri = win::info(runtimeDll);
    w.kv("installed", installed).kv("version", version).kv("versionSource", status).kv("gotvrAfwBuild", gotvrBuild).kv("gotvrNativeBuild", gotvrNative)
     .kv("installedTag", pinnedBuild ? "v0.6.3" : "").kv("currentPatch", currentPatch)
     .kv("loader", loader).kv("settings", win::isFile(win::join(d, L"CheekyFoveatedDLSS.ini"))).kv("runtimeModified", ri.modified).kv("dir", win::utf8(d));
}

inline std::string inspect(const std::wstring &game) {
    json::Writer w; w.beginObject();
    w.key("ofxr").beginObject(); ofxrJson(w, game); w.endObject();
    w.key("cheeky").beginObject(); cheekyJson(w, game); w.endObject();
    w.endObject();
    return w.text();
}

// ---------------------------------------------------------------- releases
struct Asset { std::string tag, name, url, digest; unsigned long long size = 0; };
inline std::mutex &cacheLock() { static std::mutex m; return m; }
inline std::map<std::string, std::vector<Asset>> &cache() { static std::map<std::string, std::vector<Asset>> c; return c; }

inline bool assetMatches(const std::string &id, const std::string &name) {
    std::string n = lowerA(name);
    if (n.size() < 4 || n.compare(n.size() - 4, 4, ".zip")) return false;
    if (id == "cheeky") return n.find("standalone") != std::string::npos && n.find("optiscaler") == std::string::npos && n.find("uevr") == std::string::npos;
    if (n.find("ofxr") == std::string::npos) return false;
    for (const char *extra : {"assetto", "source", "symbol", "pdb", "rife", "optiscaler", "standalone-runtime"})
        if (n.find(extra) != std::string::npos) return false;
    return true;
}

inline const json::Value *standalone(const json::Value &release, const std::string &id) {
    const auto *assets = release.get("assets");
    if (!assets || assets->type != json::Value::Array) return nullptr;
    for (const auto &a : assets->a) if (assetMatches(id, a.str("name"))) return &a;
    return nullptr;
}

inline std::string ofxrBuild(const std::string &name) {
    auto lower = lowerA(name);
    auto end = lower.rfind(".zip");
    const auto marker = lower.rfind("-v");
    if (end == std::string::npos || end + 4 != lower.size() ||
        marker == std::string::npos || marker + 2 >= end) return {};
    auto build = lower.substr(marker + 2, end - marker - 2);
    return build.find_first_not_of("0123456789") == std::string::npos ? build : std::string();
}

// GitHub's stable-only "latest" endpoint excludes OFXR's published prereleases.
inline const json::Value *latestStandalone(const json::Value &list, const std::string &id) {
    const json::Value *latest = nullptr;
    for (const auto &item : list.a) {
        if (item.boolean("draft") || item.str("tag_name").empty() || !standalone(item, id)) continue;
        if (!latest || item.str("published_at") > latest->str("published_at")) latest = &item;
    }
    return latest;
}

inline bool releaseInfo(const Pkg &p, const std::wstring &path, json::Value &value, std::string &error) {
    auto reply = net::get(L"https://api.github.com/repos/" + win::wide(p.repo) + L"/releases" + path, L"", 8u << 20);
    if (!reply.ok) { error = reply.error; return false; }
    if (!json::parse(reply.body, value)) { error = "GitHub returned an unreadable release list."; return false; }
    return true;
}

inline std::string releases(const std::string &id, std::string &err) {
    const Pkg *p = find(id); if (!p) { err = "Unknown companion."; return ""; }
    const std::string approved = id == "ofxr" ? approvedOfxrTag : p->pin;
    json::Value recent, approvedRelease;
    const json::Value *latest = nullptr, *checked = nullptr;
    std::string warning;
    if (id == "ofxr") {
        if (releaseInfo(*p, L"?per_page=15", recent, warning) && recent.type == json::Value::Array) {
            latest = latestStandalone(recent, id);
            for (const auto &item : recent.a)
                if (!item.boolean("draft") && item.str("tag_name") == approved) { checked = &item; break; }
        }
        if (!latest && warning.empty()) warning = "No recent standalone OFXR download was found.";
    }
    if (!checked) {
        std::string checkedError;
        if (releaseInfo(*p, L"/tags/" + win::wide(approved), approvedRelease, checkedError) &&
            !approvedRelease.boolean("draft") && approvedRelease.str("tag_name") == approved && standalone(approvedRelease, id)) {
            checked = &approvedRelease;
        } else {
            if (checkedError.empty()) checkedError = "GitHub did not return the approved standalone release " + approved + ".";
            warning += warning.empty() ? checkedError : " " + checkedError;
        }
    }
    std::vector<const json::Value *> choices;
    if (checked && standalone(*checked, id)) choices.push_back(checked);
    if (latest && (choices.empty() || latest->str("tag_name") != approved)) choices.push_back(latest);
    if (choices.empty()) { err = warning.empty() ? "No compatible downloads are available." : warning; return ""; }
    std::vector<Asset> found;
    json::Writer w; w.beginObject().kv("id", id).kv("repo", p->repo).kv("pinned", p->pin)
        .kv("warning", warning).kv("page", "https://github.com/" + p->repo + "/releases").key("releases").beginArray();
    for (const auto *choice : choices) {
        const auto &rel = *choice;
        const auto *pick = standalone(rel, id);
        if (!p->pinSha.empty() && lowerA(pick->str("digest")) != "sha256:" + p->pinSha) {   // not the file GoTVR was set up with
            err = p->name + " " + rel.str("tag_name") + ": GitHub's Standalone ZIP (" + pick->str("name") + ") is not the file GoTVR is pinned to (SHA-256 " + p->pinSha.substr(0, 12) + "...). It may have been re-uploaded or changed, so the launcher will not offer it.";
            return "";
        }
        Asset as; as.tag = rel.str("tag_name"); as.name = pick->str("name"); as.url = pick->str("browser_download_url"); as.digest = pick->str("digest");
        const json::Value *sz = pick->get("size"); as.size = sz && sz->type == json::Value::Number ? (unsigned long long)sz->n : 0;
        found.push_back(as);
        std::string notes = rel.str("body"); if (notes.size() > 6000) notes = notes.substr(0, 6000) + "\n...";
        w.beginObject().kv("tag", as.tag).kv("title", rel.str("name")).kv("published", rel.str("published_at")).kv("prerelease", rel.boolean("prerelease"))
         .kv("approved", as.tag == approved).kv("latest", latest && latest->str("tag_name") == as.tag)
         .kv("build", id == "ofxr" ? ofxrBuild(as.name) : std::string()).kv("notes", notes).kv("page", rel.str("html_url")).key("asset").beginObject().kv("name", as.name).kvInt("size", (long long)as.size)
         .kv("sha256", as.digest.rfind("sha256:", 0) == 0 ? as.digest.substr(7) : std::string()).endObject().endObject();
    }
    w.endArray().endObject();
    { std::lock_guard<std::mutex> g(cacheLock()); cache()[id] = found; }
    return w.text();
}

inline std::wstring cheekyPatchPayload() {
    return win::join(win::resDir(), L"cheeky-afw\\CheekyFoveatedDLSSRuntime.dll");
}
inline std::string patchCheeky(const std::wstring &game, std::string &err, std::string &code);

// ---------------------------------------------------------------- install
using Progress = std::function<void(const std::string &phase, unsigned long long got, unsigned long long total)>;

struct Copier {
    std::wstring backupRoot; std::vector<std::string> written, kept, backedUp; std::string err;
    bool put(const std::wstring &src, const std::wstring &dst, const std::wstring &backupRel) {
        std::string a;
        if (!win::readFile(src, a)) { err = "Cannot read " + win::utf8(src) + "."; return false; }
        return putBytes(a, dst, backupRel);
    }
    bool putBytes(const std::string &a, const std::wstring &dst, const std::wstring &backupRel,
                  const std::string *expected = nullptr) {
        std::string b;
        const bool read = win::readFile(dst, b);
        if (expected && (!read || b != *expected)) {
            err = "The installed file changed during verification. Retry after closing other installers.";
            return false;
        }
        if (read && a == b) { kept.push_back(win::utf8(backupRel)); return true; }
        if (win::isFile(dst)) {
            std::wstring bk = win::join(backupRoot, backupRel);
            if (!win::makeDirs(win::parent(bk)) || !CopyFileW(dst.c_str(), bk.c_str(), FALSE)) { err = "Could not back up " + win::utf8(dst) + "; stopped before changing it."; return false; }
            backedUp.push_back(win::utf8(backupRel));
        }
        std::wstring e;
        if (!win::makeDirs(win::parent(dst)) || !win::writeFileAtomic(dst, a, &e)) { err = "Could not write " + win::utf8(dst) + ": " + win::utf8(e) + "."; return false; }
        std::string c; if (!win::readFile(dst, c) || c != a) { err = "The copy of " + win::utf8(dst) + " did not verify."; return false; }
        written.push_back(win::utf8(backupRel));
        return true;
    }
};

// Commit the private manifest after the runtime files and settings exist.
// Isolated and release profiles share the DLLs with separate settings.
inline bool finishOfxr(const std::wstring &game, const std::string &version, const std::string &label, Copier &cp) {
    std::vector<std::wstring> profiles={L"GoTVR"};
    if (prof::isTest(game)) profiles.push_back(prof::name(game));
    const std::wstring embedded=L"GoTVR\\OFXR\\ofxr_bridge.ini";
    if (!win::isFile(win::join(game,embedded)) &&
        !cp.putBytes(kOfxrSettings,win::join(game,embedded),embedded)) return false;
    for (const auto &profile : profiles) {
        const std::wstring folder=profile+L"\\OFXR\\", config=folder+L"profiles\\ofxr-bridge.ini";
        if (!win::isFile(win::join(game,config)) &&
            !cp.putBytes(kOfxrProfileSettings,win::join(game,config),config)) return false;
        const char *library=profile==L"GoTVR" ? ".\\XR_APILAYER_XRFrameBridge_diagnostic.dll" :
            "..\\..\\GoTVR\\OFXR\\XR_APILAYER_XRFrameBridge_diagnostic.dll";
        json::Writer manifest;
        manifest.beginObject().kv("file_format_version","1.0.0").key("api_layer").beginObject()
            .kv("name","XR_APILAYER_OFXRBridge").kv("library_path",library).kv("api_version","1.0")
            .kv("implementation_version",version).kv("description","GoTVR private explicit OFXR Bridge ("+label+")").endObject().endObject();
        const std::wstring path=folder+L"XR_APILAYER_OFXRBridge.json";
        if (!cp.putBytes(manifest.text(),win::join(game,path),path)) return false;
    }
    return true;
}
inline std::string useManualOfxr(const std::wstring &game, const ofxr_manual::Install &manual, std::string &err) {
    if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) { err="Close Ghost of Tsushima before installing."; return ""; }
    if (!manual.ready || !ofxr_manual::complete(manual.directory)) { err="No compatible 64-bit manual OFXR installation was found."; return ""; }
    const std::wstring base=L"GoTVR\\OFXR\\";
    std::string provider;
    if (!win::readFile(win::join(manual.directory,ofxr_manual::layerFile),provider) ||
        !ofxr_manual::hasProvider(provider)) { err="The detected OFXR DLL changed or has incompatible exports."; return ""; }
    std::vector<std::wstring> names;
    for (auto name : ofxr_manual::support) names.push_back(name);
    for (auto name : ofxr_manual::optional) if (win::isFile(win::join(manual.directory,name))) names.push_back(name);
    // Publish the provider last. Global registration and settings belong to OFXR.
    Copier cp; cp.backupRoot=win::join(game,L"GoTVR\\backups\\ofxr-"+win::stamp());
    for (const auto &name : names) {
        const std::wstring rel=base+name;
        if (!cp.put(win::join(manual.directory,name),win::join(game,rel),rel)) { err=cp.err; return ""; }
    }
    const auto providerRel=base+ofxr_manual::layerFile;
    if (!cp.putBytes(provider,win::join(game,providerRel),providerRel)) { err=cp.err; return ""; }
    if (!finishOfxr(game,manual.version,"manual installation",cp)) { err=cp.err; return ""; }
    json::Writer out; out.beginObject(); ofxrJson(out,game); out.endObject();
    return out.text();
}

inline std::wstring findPrefix(const std::vector<std::wstring> &files, const std::wstring &suffix) {
    std::wstring ls = suffix; for (auto &c : ls) c = towlower(c);
    for (auto &f : files) {
        std::wstring lf = f; for (auto &c : lf) c = towlower(c);
        if (lf.size() >= ls.size() && lf.compare(lf.size() - ls.size(), ls.size(), ls) == 0 && (lf.size() == ls.size() || lf[lf.size() - ls.size() - 1] == L'\\'))
            return f.substr(0, f.size() - ls.size());
    }
    return L"?";
}

// Hash of OpenXR/CheekyOpenXRSetup.exe in the pinned, verified upstream ZIP.
inline constexpr char kCheekySetupSha[] = "c9c654d75c7d50f3db790b3b770ed3dec967bd4a65f595700f88e20c0cbf5d6e";
inline std::wstring setupCachePath() {
    return win::join(win::knownFolder(FOLDERID_LocalAppData), L"GoTVR\\Launcher\\Cheeky-v0.6.3\\CheekyOpenXRSetup.exe");
}
inline bool cacheSetup(const std::wstring &source, const std::wstring &dest) {
    std::string bytes;
    if (!win::readFile(source, bytes) || win::sha256(bytes) != kCheekySetupSha) return false;
    if (win::sha256File(dest) == kCheekySetupSha) return true;
    return win::makeDirs(win::parent(dest)) && win::writeFileAtomic(dest, bytes);
}
static std::wstring g_cheekySetup;
inline std::string installArchive(const std::string &id, const std::string &tag, const std::string &assetName, const std::string &sha,
                                  const std::wstring &zipPath, const std::wstring &workDir, const std::wstring &game, const Progress &progress, std::string &err); // verified CheekyOpenXRSetup.exe from the last installed release (run only on the player's click)

inline std::string install(const std::string &id, const std::string &tag, const std::wstring &game, bool confirmGotvrBuild, const Progress &progress, std::string &err, std::string &code) {
    const Pkg *p = find(id); if (!p) { err = "Unknown companion."; return ""; }
    Asset as; bool have = false;
    { std::lock_guard<std::mutex> g(cacheLock()); for (auto &a : cache()[id]) if (a.tag == tag) { as = a; have = true; } }
    if (!have) { err = "Check for releases first."; return ""; }
    if (!p->pinSha.empty() && lowerA(as.digest) != "sha256:" + p->pinSha) { err = p->name + " " + tag + " is not the file GoTVR is pinned to; nothing was installed."; return ""; }
    if (!p->pin.empty() && tag != p->pin) { err = p->name + " is pinned to " + p->pin + " for GoTVR; " + tag + " is not installed by this launcher."; return ""; }
    if (as.digest.rfind("sha256:", 0) != 0 || as.digest.size() != 71) { err = "GitHub does not publish a SHA-256 checksum for " + as.name + ", so the launcher will not install it."; return ""; }
    if (id == "cheeky" && !confirmGotvrBuild) {
        std::wstring rtDll = win::join(cheekyDir(game), L"CheekyFoveatedDLSSRuntime.dll");
        if (win::isFile(rtDll) && fileContains(rtDll, "CheekyRuntime_BeginHostAfwV1")) {
            code = "confirm"; err = "Your installed Cheeky runtime is the GoTVR build (the eye's projection for AFW and native stereo). The GitHub release does not include that extension."; return "";
        }
    }
    std::wstring safeName; for (wchar_t c : win::wide(as.name)) safeName += (iswalnum(c) || c == L'.' || c == L'-' || c == L'_') ? c : L'_';
    std::wstring downloads = win::join(win::join(win::knownFolder(FOLDERID_LocalAppData), L"GoTVR\\Launcher"), L"downloads");
    std::wstring zipPath = win::join(downloads, safeName);
    progress("download", 0, as.size);
    net::Result r = net::get(win::wide(as.url), zipPath, 1024ull << 20, [&](unsigned long long g, unsigned long long t) { progress("download", g, t ? t : as.size); });
    if (!r.ok) { err = r.error; return ""; }
    progress("verify", 0, 0);
    if (win::sha256File(zipPath) != as.digest.substr(7)) { DeleteFileW(zipPath.c_str()); err = "The download does not match GitHub's published SHA-256 checksum. Nothing was installed."; return ""; }
    return installArchive(id, tag, as.name, as.digest.substr(7), zipPath, downloads, game, progress, err);
}

// Unpack a verified release archive and install it (separate from the download so it is testable offline).
inline std::string installArchive(const std::string &id, const std::string &tag, const std::string &assetName, const std::string &sha,
                                  const std::wstring &zipPath, const std::wstring &workDir, const std::wstring &game, const Progress &progress, std::string &err) {
    Asset as; as.name = assetName;
    std::wstring stage = win::join(workDir, win::wide(id) + L"-" + win::wide(tag) + L"-" + win::stamp());
    std::vector<std::wstring> files;
    progress("unpack", 0, 0);
    if (!zip::extract(zipPath, stage, files, err)) return "";

    if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) { err = "Close Ghost of Tsushima before installing."; return ""; }
    Copier cp; cp.backupRoot = win::join(game, L"GoTVR\\backups\\" + win::wide(id) + L"-" + win::stamp());
    std::vector<std::string> notes;
    progress("install", 0, 0);

    if (id == "ofxr") {
        std::wstring pre = findPrefix(files, L"ofxr\\XR_APILAYER_XRFrameBridge_diagnostic.dll");
        if (pre == L"?") { err = "This release has no ofxr\\XR_APILAYER_XRFrameBridge_diagnostic.dll; its layout is not one the launcher knows. Nothing was installed."; return ""; }
        // OFXR ships SHA256SUMS.txt: check every listed file that was unpacked.
        std::string sums;
        if (win::readFile(win::join(stage, pre + L"SHA256SUMS.txt"), sums)) {
            size_t pos = 0; int checked = 0;
            while (pos < sums.size()) {
                size_t e = sums.find('\n', pos); if (e == std::string::npos) e = sums.size();
                std::string line = sums.substr(pos, e - pos); pos = e + 1;
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.size() < 66) continue;
                std::string h = lowerA(line.substr(0, 64)), f = line.substr(64);
                while (!f.empty() && (f[0] == ' ' || f[0] == '*')) f.erase(0, 1);
                if (!zip::safeName(f)) continue;
                std::wstring wf = win::wide(f); for (auto &c : wf) if (c == L'/') c = L'\\';
                std::wstring full = win::join(stage, pre + wf);
                if (!win::isFile(full)) continue;
                if (win::sha256File(full) != h) { err = "OFXR's own checksum list does not match " + f + ". Nothing was installed."; return ""; }
                ++checked;
            }
            notes.push_back("OFXR SHA256SUMS.txt: " + std::to_string(checked) + " files checked");
        }
        std::wstring src = win::join(stage, pre + L"ofxr"), dst = ofxrDir(game);
        // Refuse an incomplete release before replacing any working runtime file.
        for (const char *name : kOfxrFiles) if (!win::isFile(win::join(src, win::wide(name)))) {
            err = std::string("This OFXR archive is missing ") + name + ". Nothing was installed."; return "";
        }
        std::vector<std::wstring> ofxrFiles; win::listFiles(src, L"", ofxrFiles);
        for (auto &f : ofxrFiles) {
            if (f.find(L'\\') != std::wstring::npos) continue; // the runtime folder is flat
            std::wstring lf = f; for (auto &c : lf) c = towlower(c);
            if (lf.size() < 4 || lf.compare(lf.size() - 4, 4, L".dll")) continue; // runtime DLLs only; never settings or logs
            if (!cp.put(win::join(src, f), win::join(dst, f), L"GoTVR\\OFXR\\" + f)) { err = cp.err; return ""; }
        }
        std::string ver = tag; size_t vp = lowerA(as.name).rfind("-v");
        if (vp != std::string::npos) { std::string n; for (size_t i = vp + 2; i < as.name.size() && isdigit((unsigned char)as.name[i]); ++i) n += as.name[i]; if (!n.empty()) ver = n; }
        if (!finishOfxr(game,ver,as.name,cp)) { err=cp.err; return ""; }
    } else {
        std::wstring pre = findPrefix(files, L"CheekyFoveatedDLSS\\CheekyFoveatedDLSSHost.dll");
        if (pre == L"?") { err = "This release has no CheekyFoveatedDLSS\\CheekyFoveatedDLSSHost.dll; its layout is not one the launcher knows. Nothing was installed."; return ""; }
        std::wstring src = win::join(stage, pre + L"CheekyFoveatedDLSS"), dst = cheekyDir(game);
        std::vector<std::wstring> cf; win::listFiles(src, L"", cf);
        for (auto &f : cf) {
            std::wstring lf = f; for (auto &c : lf) c = towlower(c);
            std::wstring d = win::join(dst, f);
            if (lf == L"cheekyfoveateddlss.ini" && win::isFile(d)) { notes.push_back("CheekyFoveatedDLSS.ini kept as it is"); continue; }
            if (lf.rfind(L"vulkan\\", 0) == 0 && win::isFile(d)) { notes.push_back("Vulkan\\" + win::utf8(f.substr(7)) + " kept (Cheeky: preserve CheekyFoveatedDLSS\\Vulkan)"); continue; }
            if (lf.size() > 4 && (!lf.compare(lf.size() - 4, 4, L".log"))) continue;
            if (!cp.put(win::join(src, f), d, L"CheekyFoveatedDLSS\\" + f)) { err = cp.err; return ""; }
        }
        // Loaders: GoTVR starts Cheeky through its host API, so none is added. An existing Cheeky loader is updated; another mod's is never touched.
        for (const wchar_t *l : {L"dxgi.dll", L"version.dll", L"CheekyVulkanLayer.dll"}) {
            std::wstring s = win::join(stage, pre + l), d = win::join(game, l);
            if (!win::isFile(s)) continue;
            if (!win::isFile(d)) continue;
            if (!fileContains(d, "Cheeky")) { notes.push_back(win::utf8(l) + " in the game folder belongs to another mod; left alone"); continue; }
            if (!cp.put(s, d, l)) { err = cp.err; return ""; }
        }
        std::wstring setup = win::join(stage, pre + L"OpenXR\\CheekyOpenXRSetup.exe");
        g_cheekySetup.clear();
        if (win::isFile(setup)) {
            g_cheekySetup = setup;
            if (tag == find("cheeky")->pin && sha == find("cheeky")->pinSha && cacheSetup(setup, setupCachePath()))
                g_cheekySetup = setupCachePath();
            notes.push_back("Cheeky's OpenXR layer installer is available under Setup and files.");
        }
    }
    std::string patchBackup;
    if (id == "cheeky" && tag == find("cheeky")->pin && sha == find("cheeky")->pinSha
        && win::isFile(cheekyPatchPayload())) {
        std::string patchError, patchCode;
        auto result = patchCheeky(game, patchError, patchCode);
        if (result.empty()) notes.push_back(patchError);
        else {
            json::Value receipt;
            if (json::parse(result, receipt)) patchBackup = receipt.str("backupDir");
            notes.push_back("The verified GoTVR runtime (AFW and native stereo) was installed.");
        }
    }
    json::Writer w; w.beginObject().kv("id", id).kv("tag", tag).kv("asset", as.name).kv("sha256", sha)
        .kv("backupDir", cp.backedUp.empty() ? std::string() : win::utf8(cp.backupRoot)).kv("patchBackupDir", patchBackup).kv("cheekySetupReady", id == "cheeky" && !g_cheekySetup.empty());
    w.key("written").beginArray(); for (auto &s : cp.written) w.str(s); w.endArray();
    w.key("unchanged").beginArray(); for (auto &s : cp.kept) w.str(s); w.endArray();
    w.key("backedUp").beginArray(); for (auto &s : cp.backedUp) w.str(s); w.endArray();
    w.key("notes").beginArray(); for (auto &s : notes) w.str(s); w.endArray();
    w.key("state").beginObject(); if (id == "ofxr") ofxrJson(w, game); else cheekyJson(w, game); w.endObject();
    w.endObject();
    return w.text();
}

// Restore the most recent backup set of a companion (files that were replaced by the launcher).
inline std::string restore(const std::string &id, const std::wstring &game, std::string &err) {
    if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) { err = "Close Ghost of Tsushima before restoring."; return ""; }
    std::wstring root = win::join(game, L"GoTVR\\backups");
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(win::join(root, win::wide(id) + L"-*").c_str(), &fd);
    std::wstring latest;
    if (h != INVALID_HANDLE_VALUE) { do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && std::wstring(fd.cFileName) > latest) latest = fd.cFileName; } while (FindNextFileW(h, &fd)); FindClose(h); }
    if (latest.empty()) { err = "There is no launcher backup of this companion to restore."; return ""; }
    std::wstring dir = win::join(root, latest);
    std::vector<std::wstring> files; win::listFiles(dir, L"", files);
    Copier cp; cp.backupRoot = win::join(root, L"undo-restore-" + win::wide(id) + L"-" + win::stamp());
    for (auto &f : files) if (!cp.put(win::join(dir, f), win::join(game, f), f)) { err = cp.err; return ""; }
    json::Writer w; w.beginObject().kv("restoredFrom", win::utf8(dir));
    w.key("written").beginArray(); for (auto &s : cp.written) w.str(s); w.endArray();
    w.key("state").beginObject(); if (id == "ofxr") ofxrJson(w, game); else cheekyJson(w, game); w.endObject();
    w.endObject();
    return w.text();
}

// ---------------------------------------------------------------- Cheeky AFW patch
inline std::string patchCheekyFrom(const std::wstring &game, const std::wstring &payload,
                                   std::string &err, std::string &code, bool updateAfw2Only=false) {
    if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) {
        code = "running"; err = "Close Ghost of Tsushima before patching Cheeky."; return "";
    }
    const auto dest = win::join(game, kCheekyRuntimeRel);
    std::string original;
    if (!win::readFile(dest, original)) {
        code = "missing"; err = "Install the pinned Cheeky v0.6.3 package first."; return "";
    }
    const auto hash = win::sha256(original);
    // Automatic upgrades only apply to the exact previous GoTVR build.
    // Stock, manually modified and already current files are left alone.
    if (updateAfw2Only && hash != kCheekyAfw2Sha) return "";
    Copier cp;
    if (hash != kCheekyPatchedSha) {
        if (hash != kCheekyAfw2Sha && hash != kCheekyStockSha && hash != kCheekyAfw1Sha && hash != kCheekyPriorPatchedSha) {
            code = "version"; err = "This Cheeky runtime does not match the pinned v0.6.3 package."; return "";
        }
        std::string patched;
        if (!win::readFile(payload, patched) || win::sha256(patched) != kCheekyPatchedSha) {
            code = "payload"; err = "The verified GoTVR Cheeky runtime (AFW and native stereo) is missing or damaged."; return "";
        }
        if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) {
            code = "running"; err = "Close Ghost of Tsushima before patching Cheeky."; return "";
        }
        cp.backupRoot = win::join(game, L"GoTVR\\backups\\cheeky-" + win::stamp()
                                  + L"-afw-" + std::to_wstring(GetTickCount64()));
        if (!cp.putBytes(patched, dest, kCheekyRuntimeRel, &original)) {
            code = "write"; err = cp.err;
            if (!cp.backedUp.empty()) err += " Original backup: " + win::utf8(cp.backupRoot);
            return "";
        }
    }
    json::Writer w;
    w.beginObject().kv("backupDir", cp.backedUp.empty() ? std::string() : win::utf8(cp.backupRoot));
    w.key("written").beginArray(); for (auto &file : cp.written) w.str(file); w.endArray();
    w.key("state").beginObject(); cheekyJson(w, game); w.endObject();
    w.endObject();
    return w.text();
}

inline bool updateCenterMotion(const std::wstring &game,const std::wstring &ini,const std::wstring &payload,std::string &error) {
    wchar_t mode[32]{};
    GetPrivateProfileStringW(L"gotvr",L"play_mode",L"vr",mode,_countof(mode),ini.c_str());
    if (!_wcsicmp(mode,L"flat") || !GetPrivateProfileIntW(L"gotvr",L"foveated_dlss",0,ini.c_str()) ||
        !GetPrivateProfileIntW(L"gotvr",L"foveated_dlss_auto_motion",1,ini.c_str()) ||
        !win::isFile(win::join(game,kCheekyRuntimeRel))) return false;
    std::string code;
    return !patchCheekyFrom(game,payload,error,code,true).empty();
}

inline std::string patchCheeky(const std::wstring &game, std::string &err, std::string &code) {
    return patchCheekyFrom(game, cheekyPatchPayload(), err, code);
}

// Also supports manual Cheeky installs and a launcher restart between install and setup.
inline bool prepareCheekySetup(std::wstring &setup, std::string &err) {
    setup = setupCachePath();
    if (win::sha256File(setup) == kCheekySetupSha || (!g_cheekySetup.empty() && cacheSetup(g_cheekySetup, setup))) return true;
    const auto &p = *find("cheeky");
    const auto downloads = win::join(win::knownFolder(FOLDERID_LocalAppData), L"GoTVR\\Launcher\\downloads");
    const auto archive = win::join(downloads, L"CheekyFoveatedDLSS-0.6.3-Standalone-TEST-SIGNED.zip");
    std::string bytes;
    if (!win::readFile(archive, bytes) || win::sha256(bytes) != p.pinSha) {
        json::Value release;
        if (!releaseInfo(p, L"/tags/" + win::wide(p.pin), release, err)) return false;
        auto *asset = standalone(release, "cheeky");
        if (release.str("tag_name") != p.pin || !asset || lowerA(asset->str("digest")) != "sha256:" + p.pinSha) {
            err = "GitHub did not return the verified Cheeky v0.6.3 download."; return false;
        }
        auto result = net::get(win::wide(asset->str("browser_download_url")), L"", 32u << 20);
        if (!result.ok) { err = result.error; return false; }
        bytes = std::move(result.body);
        if (win::sha256(bytes) != p.pinSha) { err = "The Cheeky download did not match its checksum."; return false; }
    }
    if (!win::makeDirs(downloads)) { err = "The launcher could not create its download folder."; return false; }
    const auto stage = win::join(downloads, L"cheeky-setup-" + win::stamp() + L"-" + std::to_wstring(GetTickCount64()));
    std::vector<std::wstring> files;
    if (!zip::extractData(bytes, stage, files, err, 64u << 20)) return false;
    const auto prefix = findPrefix(files, L"OpenXR\\CheekyOpenXRSetup.exe");
    if (prefix == L"?" || !cacheSetup(win::join(stage, prefix + L"OpenXR\\CheekyOpenXRSetup.exe"), setup)) {
        err = "The OpenXR installer could not be verified or saved."; return false;
    }
    return true;
}
inline std::string runCheekySetup(std::string &err) {
    std::wstring setup;
    if (!prepareCheekySetup(setup, err)) return "";
    HINSTANCE r = ShellExecuteW(nullptr, L"open", setup.c_str(), nullptr, win::parent(setup).c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) { err = "Windows did not start the Cheeky OpenXR installer."; return ""; }
    json::Writer w; w.beginObject().kv("started", true).endObject(); return w.text();
}

} // namespace comp
