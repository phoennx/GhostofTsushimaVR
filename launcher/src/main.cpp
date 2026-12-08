// GoTVR Launcher - native Win32 shell hosting the launcher UI in WebView2.
//
// The UI (ui\launcher\index.html) is served from the launcher folder through a virtual host (https://gotvr.local/),
// and talks to this process only through window.chrome.webview.postMessage({id, action, args}).
// Every file / process operation happens here, behind an allowlisted action table (see dispatch()).
#include "services.h"
#include "runtime.h"
#include "probe.h"
#include "companions.h"
#include "inifiles.h"
#include "detect.h"
#include "gamegfx.h"
#include "bundle.h"
#include "update.h"
#include "report.h"
#include "startup_trace.h"
#include "webview_setup.h"
#include "uninstall.h"
#include "dlss_override.h"
#include <thread>
#include <atomic>
#include <objbase.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <functional>
#include "WebView2.h"

// ---- IIDs used for QueryInterface (WebView2Guid.lib is MSVC-only, so they are defined here from WebView2.h)
static const IID kIID_ICoreWebView2_3 = {0xA0D6DF20, 0x3B92, 0x416D, {0xAA, 0x0C, 0x43, 0x7A, 0x9C, 0x72, 0x78, 0x57}};
static const IID kIID_ICoreWebView2Controller2 = {0xc979903e, 0xd4ca, 0x4228, {0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab}};
// Handler interfaces we implement (QueryInterface answers only these and IUnknown).
static const IID kIID_EnvCompleted = {0x4e8a3389, 0xc9d8, 0x4bd2, {0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d}};
static const IID kIID_ControllerCompleted = {0x6c4819f3, 0xc9b7, 0x4260, {0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c}};
static const IID kIID_WebMessageReceived = {0x57213f19, 0x00e6, 0x49fa, {0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2}};
static const IID kIID_NavigationStarting = {0x9adbe429, 0xf36d, 0x432b, {0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3}};
static const IID kIID_NewWindowRequested = {0xd4c185fe, 0xc81c, 0x4989, {0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51}};
template <class I> struct IidOf;
template <> struct IidOf<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> { static const IID &get() { return kIID_EnvCompleted; } };
template <> struct IidOf<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> { static const IID &get() { return kIID_ControllerCompleted; } };
template <> struct IidOf<ICoreWebView2WebMessageReceivedEventHandler> { static const IID &get() { return kIID_WebMessageReceived; } };
template <> struct IidOf<ICoreWebView2NavigationStartingEventHandler> { static const IID &get() { return kIID_NavigationStarting; } };
template <> struct IidOf<ICoreWebView2NewWindowRequestedEventHandler> { static const IID &get() { return kIID_NewWindowRequested; } };

static const wchar_t *kHost = L"gotvr.local";
static const wchar_t *kStartUrl = L"https://gotvr.local/launcher/index.html";
static const wchar_t *kOrigin = L"https://gotvr.local/";
static const wchar_t *kClass = L"GoTVRLauncherWindow";
static const wchar_t *kTitle = L"GoTVR Launcher";

static HWND g_hwnd = nullptr;
static ICoreWebView2Controller *g_controller = nullptr;
static ICoreWebView2 *g_webview = nullptr;
static std::wstring g_gameDir; // the installation the launcher is working with (set by inspect / useFolder / install)

// ---- a tiny COM handler wrapper (no WRL under MinGW)
template <class I, class... A>
class Handler : public I {
public:
    explicit Handler(std::function<HRESULT(A...)> f) : f_(std::move(f)) {}
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = InterlockedDecrement(&ref_); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
        if (!p) return E_POINTER;
        if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, IidOf<I>::get())) { *p = static_cast<I *>(this); AddRef(); return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return f_(a...); }
private:
    virtual ~Handler() = default;
    std::function<HRESULT(A...)> f_;
    LONG ref_ = 1;
};
template <class I, class... A, class F> I *make(F f) { return new Handler<I, A...>(std::function<HRESULT(A...)>(std::move(f))); }

// ---- bridge
static const UINT WM_APP_POST = WM_APP + 1; // lParam = new std::string (JSON) to post to the UI from any thread
static const UINT WM_APP_RESTART = WM_APP + 2; // an update took this exe's place: start it and close
static const UINT WM_APP_CRASH = WM_APP + 3;   // GoTVRHost saw the game end badly and started the launcher again ("--crash-report"): show the Report page
static const UINT WM_APP_WEBVIEW_PHASE = WM_APP + 4;
static const UINT WM_APP_WEBVIEW_READY = WM_APP + 5;
static bool g_startOnReport = false;           // this instance was started that way
static std::wstring g_lastReport;              // the report ZIP this launcher wrote last (the only path "revealReport" opens)

static void postJson(const std::string &j) {
    if (GetCurrentThreadId() == GetWindowThreadProcessId(g_hwnd, nullptr)) { if (g_webview) g_webview->PostWebMessageAsJson(win::wide(j).c_str()); return; }
    std::string *copy = new std::string(j);
    if (!PostMessageW(g_hwnd, WM_APP_POST, 0, (LPARAM)copy)) delete copy;
}
static std::string replyText(double id, bool ok, const std::string &resultJson, const svc::Error &err) {
    json::Writer w; w.beginObject().key("id").num(id).kv("ok", ok);
    if (ok) w.key("result").raw(resultJson.empty() ? "null" : resultJson);
    else w.key("error").beginObject().kv("code", err.code).kv("message", err.message).endObject();
    w.endObject();
    return w.text();
}
static void reply(double id, bool ok, const std::string &resultJson, const svc::Error &err) { postJson(replyText(id, ok, resultJson, err)); }

static void setGameDir(const std::wstring &d) { g_gameDir = d; }

// Values from the live gotvr.ini that the native side needs itself (never taken from the UI).
static std::string liveIni(const std::wstring &game, const char *key) {
    std::string t; if (!win::readFile(svc::iniPath(game), t)) return "";
    ini::Section s = ini::read(t); auto it = s.keys.find(key);
    return it == s.keys.end() ? "" : it->second[0].value;
}

static std::atomic<bool> g_companionBusy{false};
static std::atomic<bool> g_launchBusy{false};   // SteamVR is being started for a launch
static std::wstring dlssProfile(const std::wstring& game) {
    // Keep the backup with its original profile across release/test switches.
    for(const auto sub:{L"GoTVR",L"GoTVR-vr-test"}){
        auto root=win::join(game,sub);
        if(win::isFile(win::join(root,L"DLSS\\managed.txt")))return root;
    }
    return svc::modDir(game);
}
static std::atomic<bool> g_updateBusy{false};
static HANDLE g_single = nullptr;   // the single-instance lock
static uninstall::Plan g_uninstallPlan;

// Long actions run on a worker thread and answer later; the UI keeps working meanwhile.
static std::string launchGame(const std::wstring &game, svc::Error &err) {
    if (!svc::modInstalled(game) || svc::gameRunning()) return svc::launch(game, err);
    // Update only our known prior companion. A failed optional upgrade
    // leaves normal launch and the projection-only compatibility path intact.
    std::string companionError;
    comp::updateCenterMotion(game,svc::iniPath(game),comp::cheekyPatchPayload(),companionError);
    if (!companionError.empty()) OutputDebugStringA(("GoTVR Cheeky update: "+companionError+"\n").c_str());
    gamegfx::LaunchGraphics graphics;
    std::string error;
    if (!graphics.prepare(svc::iniPath(game), win::join(svc::stateDir(), L"backups"), error)) {
        err = {"graphics", error}; return "";
    }
    const bool flat=liveIni(game,"play_mode")=="flat";
    const int runtimeMode=flat?0:GetPrivateProfileIntW(L"gotvr",L"dlss_latest_override",1,svc::iniPath(game).c_str());
    dlss_override::Change change;
    std::string notice;
    if(!dlss_override::prepare(game,dlssProfile(game),win::resDir(),runtimeMode,svc::gameRunning,change,error,notice)){
        err={"dlss",error};return "";
    }
    auto nativeLog=win::join(report::nativeGameLogDir(),L"Ghost of Tsushima DIRECTOR'S CUT.log");
    if(startup_trace::previousLoss(nativeLog)){
        wchar_t mode[16]{};
        GetPrivateProfileStringW(L"gotvr",L"play_mode",L"vr",mode,_countof(mode),svc::iniPath(game).c_str());
        startup_trace::launchWatcher(game,svc::modDir(game),!_wcsicmp(mode,L"flat"));
    }
    auto result = svc::launch(game, err);
    if (!result.empty()) {
        graphics.commit();
        if(!notice.empty() && result.back()=='}')
            result=result.substr(0,result.size()-1)+",\"dlssNotice\":"+json::quote(notice)+"}";
    } else if(!change.undo(svc::gameRunning)){
        err.message+=" The DLSS file could not be rolled back. The original backup is intact.";
    }
    return result;
}

static bool dispatchAsync(double id, const std::string &action, const json::Value &args) {
    std::wstring game = g_gameDir;
    if (action == "probeHeadset") {
        std::string choice = args.str("runtime", liveIni(game, "vr_runtime"));
        if (choice.empty()) choice = "auto";
        if (choice != "auto" && choice != "steamvr" && choice != "virtualdesktop" && choice != "oculus" && choice != "custom") choice = "auto";
        std::wstring manifest = rt::hostManifest(choice, svc::modDir(game), win::wide(liveIni(game, "xr_runtime_json")));
        const bool wireless = args.boolean("wireless");
        if (wireless && choice == "auto") manifest = rt::activeRuntime();
        std::thread([id, game, choice, manifest, wireless]() {
            svc::Error err;
            if (svc::gameRunning()) { reply(id, false, "", {"running", "The game is running; its headset session is already open. Check after closing it."}); return; }
            if (choice != "auto" && (manifest.empty() || !win::isFile(manifest))) { reply(id, false, "", {"noruntime", "The runtime selected for GoTVR (" + choice + ") is not installed at " + win::utf8(manifest) + "."}); return; }
            if (wireless && rt::steamvrRunning()) { reply(id, false, "", {"runtime", "SteamVR is already running."}); return; }
            if (wireless && !rt::isVdxrManifest(manifest)) { reply(id, false, "", {"runtime", "The selected runtime is no longer Virtual Desktop."}); return; }
            std::string e; std::string r = probe::run(svc::modDir(game), manifest, e, wireless ? 6500 : 45000);
            if (!e.empty()) reply(id, false, "", {"probe", e}); else reply(id, true, r, err);
        }).detach();
        return true;
    }
    if (action == "launch") {   // Keep the DLL integrity checks off the UI thread.
        if (g_launchBusy.exchange(true)) { reply(id, false, "", {"busy", "A game launch is already in progress."}); return true; }
        std::thread([id, game]() {
            const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            const bool start=liveIni(game,"play_mode")!="flat" &&
                rt::steamvrNeeded(liveIni(game,"vr_runtime"),rt::steamvrRunning());
            const std::string sv = start?rt::startSteamVR():"";
            svc::Error err; std::string r = launchGame(game,err);
            if (err.code.empty() && !r.empty() && r.back() == '}') r = r.substr(0, r.size() - 1) + ",\"steamvr\":\"" + sv + "\"}";
            reply(id, err.code.empty(), r, err);
            if (SUCCEEDED(co)) CoUninitialize();
            g_launchBusy = false;
        }).detach();
        return true;
    }
    if (action == "runCheekySetup") {
        if (g_companionBusy.exchange(true)) { reply(id,false,"",{"busy","Another add-on setup is running."}); return true; }
        std::thread([id]() {
            std::string error;
            auto result = comp::runCheekySetup(error);
            g_companionBusy = false;
            reply(id,error.empty(),result,{"setup",error});
        }).detach();
        return true;
    }
    if (action == "companionReleases") {
        std::string pkg = args.str("id");
        std::thread([id, pkg]() { std::string e; std::string r = comp::releases(pkg, e); reply(id, e.empty(), r, {"network", e}); }).detach();
        return true;
    }
    if (action == "useManualOfxr") {
        if (g_companionBusy.exchange(true)) { reply(id,false,"",{"busy","Another companion install is running."}); return true; }
        std::thread([id,game]() {
            std::string e;
            const auto result=comp::useManualOfxr(game,ofxr_manual::discover(game),e);
            g_companionBusy=false;
            reply(id,e.empty(),result,{"install",e});
        }).detach();
        return true;
    }
    if (action == "installCompanion") {
        std::string pkg = args.str("id"), tag = args.str("tag"); bool confirm = args.boolean("confirmReplaceGotvrBuild");
        if (g_companionBusy.exchange(true)) { reply(id, false, "", {"busy", "Another companion install is running."}); return true; }
        std::thread([id, pkg, tag, confirm, game]() {
            std::string e, code;
            std::string r = comp::install(pkg, tag, game, confirm, [id, pkg](const std::string &phase, unsigned long long got, unsigned long long total) {
                static DWORD last = 0; DWORD now = GetTickCount();
                if (phase == "download" && got && got != total && now - last < 150) return;
                last = now;
                json::Writer w; w.beginObject().kv("event", "progress").key("id").num(id).kv("package", pkg).kv("phase", phase).kvInt("got", (long long)got).kvInt("total", (long long)total).endObject();
                postJson(w.text());
            }, e, code);
            g_companionBusy = false;
            reply(id, e.empty(), r, {code.empty() ? "install" : code, e});
        }).detach();
        return true;
    }
    if (action == "checkUpdate") {   // the newest GoTVR release on GitHub against this exe
        std::thread([id]() { std::string e; std::string r = update::check(e); reply(id, e.empty(), r, {"network", e}); }).detach();
        return true;
    }
    if (action == "applyUpdate") {   // download it, verify it, take its place, start it
        if (g_updateBusy.exchange(true)) { reply(id, false, "", {"busy", "The update is already downloading."}); return true; }
        std::thread([id]() {
            std::string e, code;
            std::string r = update::apply([id](const std::string &phase, unsigned long long got, unsigned long long total) {
                static DWORD last = 0; DWORD now = GetTickCount();
                if (phase == "download" && got && got != total && now - last < 150) return;
                last = now;
                json::Writer w; w.beginObject().kv("event", "update-progress").key("id").num(id).kv("phase", phase).kvInt("got", (long long)got).kvInt("total", (long long)total).endObject();
                postJson(w.text());
            }, e, code);
            if (!e.empty()) { g_updateBusy = false; reply(id, false, "", {code.empty() ? "update" : code, e}); return; }
            reply(id, true, r, {});
            PostMessageW(g_hwnd, WM_APP_RESTART, 0, 0);   // the window thread lets go of the single-instance lock, starts the new exe and closes
        }).detach();
        return true;
    }
    return false;
}

static std::string dispatch(const std::string &action, const json::Value &args, svc::Error &err) {
    if (action == "inspect") {
        std::string r = svc::inspect();
        json::Value v;
        if (json::parse(r, v)) { const json::Value *in = v.get("installation"); setGameDir(in && in->type == json::Value::Object ? win::wide(in->str("dir")) : L""); }
        return r;
    }
    if (action == "pickFolder") {
        std::string r = svc::pickFolder(g_hwnd, g_gameDir.empty() ? win::wide(args.str("start")) : g_gameDir, err);
        return r;
    }
    if (action == "useFolder") { // the player chose a folder (picker result or a detected candidate)
        std::wstring d = win::fullPath(win::wide(args.str("dir")));
        std::string v = svc::validateJson(d);
        json::Value pv; json::parse(v, pv);
        if (!pv.boolean("valid")) { err = {"invalid", pv.str("reason", "That is not a Ghost of Tsushima folder.")}; return ""; }
        d = win::wide(pv.str("dir"));
        setGameDir(d);
        if (svc::modInstalled(d)) svc::saveGameDir(d);
        return svc::inspectDir(d);
    }
    if (action == "install") {
        if (g_gameDir.empty()) { err = {"nogame", "Choose your game folder first."}; return ""; }
        return svc::install(g_gameDir, err);
    }
    if (g_gameDir.empty() || !svc::isGameDir(g_gameDir)) { err = {"nogame", "No Ghost of Tsushima folder is selected."}; return ""; }
    if(action=="previewUninstall"||action=="uninstall"){
        if(g_companionBusy.load()||g_launchBusy.load()||g_updateBusy.load()){
            err={"busy","Wait for the current install, update or launch to finish."};return "";
        }
        if(action=="previewUninstall"){
            if(!uninstall::prepare(g_gameDir,update::exePath(),svc::stateDir(),
                win::join(win::knownFolder(FOLDERID_LocalAppData),L"GoTVR Uninstall Backups"),g_uninstallPlan,err))return "";
            return uninstall::preview(g_uninstallPlan);
        }
        if(g_uninstallPlan.revision.empty()||args.str("revision")!=g_uninstallPlan.revision||
           g_uninstallPlan.game!=win::fullPath(g_gameDir)){
            err={"changed","Review the uninstall list before confirming."};return "";
        }
        dlss_override::Change restore;std::string error,notice;
        if(!dlss_override::prepare(g_gameDir,dlssProfile(g_gameDir),win::resDir(),false,svc::gameRunning,restore,error,notice)){
            err={"dlss",error};return "";
        }
        if(!uninstall::start(g_uninstallPlan,err))return "";
        PostMessageW(g_hwnd,WM_CLOSE,0,0);
        return "{\"started\":true}";
    }
    if (action == "readConfig") return svc::configJson(g_gameDir);
    if (action == "settingsSnapshot") {
        json::Writer w;w.beginObject().kv("gameRunning",svc::gameRunning()).kv("profile",win::utf8(prof::name(g_gameDir))).key("files").beginObject();
        for(const auto& f:inifiles::all()){std::string e;auto result=inifiles::read(g_gameDir,f.id,e);if(!e.empty()){err={"read",e};return "";}w.key(f.id).raw(result);}
        w.key("game").raw(gamegfx::read()).endObject().endObject();return w.text();
    }
    if (action == "saveConfig") {
        const json::Value *patch = args.get("patch");
        if (!patch) { err = {"invalid", "No changes were sent."}; return ""; }
        return svc::saveConfig(g_gameDir, *patch, args.str("revision"), err);
    }
    if (action == "launch") {
        if (g_launchBusy.load()) { err = {"busy", "A game launch is already in progress."}; return ""; }
        return launchGame(g_gameDir,err);
    }
    if (action == "openFolder") return svc::openFolder(g_gameDir, args.str("which"), err);
    if (action == "reportSession") return report::session(g_gameDir);   // what a problem report would hold, and the crash note if there is one
    if (action == "createReport") {   // the player pressed "Create report ZIP": ask where, build it, write it. Nothing is uploaded.
        const json::Value *inc = args.get("includeSettings");
        const std::wstring target = report::askWhere(g_hwnd);
        std::string e, code; std::string r = report::create(g_gameDir, args.str("description"), inc && inc->type == json::Value::Bool && inc->b, target, e, code);
        if (!e.empty()) { err = {code.empty() ? "report" : code, e}; return ""; }
        g_lastReport = target; return r;
    }
    if (action == "revealReport") { if (g_lastReport.empty() || !report::reveal(g_lastReport)) { err = {"missing", "The report file is no longer where it was saved."}; return ""; } return "{\"opened\":true}"; }
    if (action == "openIssues") { if (!report::openIssues()) { err = {"browser", "The browser could not be opened. The address is https://github.com/" + std::string(update::kRepo) + "/issues/new"}; return ""; } return "{\"opened\":true}"; }
    if (action == "scanRuntime") {
        std::string choice = liveIni(g_gameDir, "vr_runtime"); if (choice.empty()) choice = "auto";
        json::Writer w; w.beginObject().key("runtime").raw(rt::scan(svc::modDir(g_gameDir), choice, win::wide(liveIni(g_gameDir, "xr_runtime_json"))))
            .key("lastSession").raw(rt::lastSession(svc::modDir(g_gameDir))).endObject();
        return w.text();
    }
    if (action == "companions") return comp::inspect(g_gameDir);
    if (action == "detectHeadset") return detect::headset(svc::modDir(g_gameDir));
    if ((action == "restoreCompanion" || action == "patchCheeky") && g_companionBusy.load()) {
        err = {"busy", "Another companion install is running."}; return "";
    }
    if (action == "restoreCompanion") { std::string e; std::string r = comp::restore(args.str("id"), g_gameDir, e); if (!e.empty()) err = {"restore", e}; return r; }
    if (action == "patchCheeky") { std::string e, code; std::string r = comp::patchCheeky(g_gameDir, e, code); if (!e.empty()) err = {code.empty() ? "patch" : code, e}; return r; }
    if (action == "listIni") return inifiles::list(g_gameDir);
    if (action == "readIni" && args.str("id") == "game") return gamegfx::read();   // the game's own graphics settings (registry)
    if (action == "readIni") { std::string e; std::string r = inifiles::read(g_gameDir, args.str("id"), e); if (!e.empty()) err = {"invalid", e}; return r; }
    if (action == "saveIni") {
        const json::Value *ch = args.get("changes"); static const json::Value none;
        if (args.str("id") == "game") {
            std::string e, code; std::string r = gamegfx::save(ch ? *ch : none, args.str("revision"), e, code);
            if (!e.empty()) err = {code.empty() ? "invalid" : code, e};
            return r;
        }
        std::string e, code;gamegfx::LaunchGraphics graphics;
        bool syncGraphics=false;
        if(args.str("id")=="gotvr" && ch && ch->type==json::Value::Array)for(const auto& c:ch->a){
            const auto k=c.str("key");if(!_stricmp(c.str("section").c_str(),"gotvr") &&
                (!_stricmp(k.c_str(),"vr_aa")||!_stricmp(k.c_str(),"dlss_quality")||!_stricmp(k.c_str(),"fsr_quality")||!_stricmp(k.c_str(),"xr")||!_stricmp(k.c_str(),"play_mode")))syncGraphics=true;
        }
        inifiles::BeforeCommit prepare;
        if(syncGraphics)prepare=[&](const std::string& proposed,std::string& error,std::string& errorCode){
            const auto expected=args.str("graphicsRevision");
            if(!expected.empty()) {
                std::map<std::string,DWORD> current;std::wstring path;
                if(!gamegfx::readAll(current,&path)||gamegfx::revisionOf(current,path)!=expected) {
                    error="The game's graphics settings changed before saving. Reload the current choices.";
                    errorCode="changed";return false;
                }
            }
            if(graphics.prepareText(proposed,win::join(svc::stateDir(),L"backups"),error))return true;
            errorCode="graphics";return false;
        };
        std::string r = inifiles::save(g_gameDir, args.str("id"), ch ? *ch : none, args.str("revision"), e, code,prepare);
        if(e.empty()&&!r.empty())graphics.commit(); // Otherwise the registry edits roll back with the failed INI save.
        if (!e.empty()) err = {code.empty() ? "invalid" : code, e};
        return r;
    }
    err = {"unknown", "Unknown launcher action."};
    return "";
}

static void onMessage(const std::wstring &text) {
    json::Value msg;
    if (!json::parse(win::utf8(text), msg) || msg.type != json::Value::Object) return;
    const json::Value *id = msg.get("id");
    if (!id || id->type != json::Value::Number) return;
    svc::Error err;
    static const json::Value empty;
    const json::Value *args = msg.get("args");
    const json::Value &a = args && args->type == json::Value::Object ? *args : empty;
    std::string action = msg.str("action");
    if (action == "checkUpdate" || action == "applyUpdate") { dispatchAsync(id->n, action, a); return; }   // need no game folder
    if (action == "probeHeadset" || action == "companionReleases" || action == "installCompanion" || action == "useManualOfxr" || action == "runCheekySetup") {
        if (g_gameDir.empty() || !svc::isGameDir(g_gameDir)) { reply(id->n, false, "", {"nogame", "No Ghost of Tsushima folder is selected."}); return; }
        dispatchAsync(id->n, action, a);
        return;
    }
    if (action=="launch" && !g_gameDir.empty() && svc::isGameDir(g_gameDir) && svc::modInstalled(g_gameDir) &&
        !svc::gameRunning()) { dispatchAsync(id->n,action,a);return; }
    std::string r = dispatch(action, a, err);
    reply(id->n, err.code.empty(), r, err);
}

// ---- WebView2 setup
typedef HRESULT(STDAPICALLTYPE *CreateEnvFn)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);

static void fail(const wchar_t *what, HRESULT hr) {
    wchar_t b[1024];
    swprintf(b, 1024,
             L"%ls (0x%08lX).\n\nTry reopening the launcher. If this continues, repair Microsoft Edge WebView2 Runtime in Windows Settings.",
             what, (unsigned long)hr);
    MessageBoxW(g_hwnd, b, kTitle, MB_ICONERROR);
}

static void resize() {
    if (!g_controller) return;
    RECT r; GetClientRect(g_hwnd, &r);
    g_controller->put_Bounds(r);
}

static bool isOurs(LPCWSTR uri) { return uri && wcsncmp(uri, kOrigin, wcslen(kOrigin)) == 0; }

static HMODULE g_webviewLoader = nullptr;
static bool g_webviewSetupBusy = false;
static std::atomic<bool> g_webviewSetupClosed{false};
static std::wstring g_startupMessage = L"Opening GoTVR...";

static void startupPhase(websetup::Phase phase) {
    switch (phase) {
    case websetup::Phase::Checking: g_startupMessage = L"Opening GoTVR..."; break;
    case websetup::Phase::Downloading:
        g_startupMessage = L"First-time setup\n\nDownloading Microsoft WebView2 for the launcher.\nAn internet connection is needed for this step."; break;
    case websetup::Phase::Verifying: g_startupMessage = L"First-time setup\n\nVerifying Microsoft's WebView2 installer..."; break;
    case websetup::Phase::Installing:
        g_startupMessage = L"First-time setup\n\nInstalling Microsoft WebView2. This may take a few minutes.\nGoTVR will open automatically when it is ready."; break;
    case websetup::Phase::Opening: g_startupMessage = L"Opening GoTVR..."; break;
    }
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

static void prepareWebView() {
    if (g_webviewSetupBusy) return;
    if (!g_webviewLoader) g_webviewLoader = LoadLibraryW(win::join(win::resDir(), L"WebView2Loader.dll").c_str());
    if (!g_webviewLoader) { fail(L"WebView2Loader.dll is missing from the launcher package", HRESULT_FROM_WIN32(GetLastError())); PostQuitMessage(1); return; }
    const auto version = (websetup::VersionFn)(void *)GetProcAddress(g_webviewLoader, "GetAvailableCoreWebView2BrowserVersionString");
    g_webviewSetupBusy = true;
    startupPhase(websetup::Phase::Checking);
    const HWND window = g_hwnd;
    const auto state = svc::stateDir();
    // No WebView exists yet. Keep the native window responsive throughout download/setup.
    std::thread([window, state, version]() {
        auto result = new websetup::Result(websetup::ensure(
            [version]() { return websetup::detect(version); },
            [window, &state](std::wstring &error) {
                return websetup::install(state, g_webviewSetupClosed,
                    [window](websetup::Phase phase) { PostMessageW(window, WM_APP_WEBVIEW_PHASE, (WPARAM)phase, 0); }, error);
            }));
        if (g_webviewSetupClosed || !PostMessageW(window, WM_APP_WEBVIEW_READY, 0, (LPARAM)result)) delete result;
    }).detach();
}

static void startWebView() {
    auto create = (CreateEnvFn)(void *)GetProcAddress(g_webviewLoader, "CreateCoreWebView2EnvironmentWithOptions");
    if (!create) { fail(L"WebView2Loader.dll is not usable", E_NOINTERFACE); PostQuitMessage(1); return; }
    std::wstring data = win::join(svc::stateDir(), L"WebView2");
    win::makeDirs(data);
    // The UI files are local and change with every launcher update; WebView2 would otherwise serve its cached copy of the old
    // app.js / catalog.js (virtual-host files are cached like web files). No HTTP cache: always the files in the ui folder.
    {
        wchar_t cur[2048] = {}; GetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", cur, 2047);
        std::wstring args = cur;
        if (args.find(L"--disable-http-cache") == std::wstring::npos) {
            args += args.empty() ? L"--disable-http-cache" : L" --disable-http-cache";
            SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", args.c_str());
        }
    }
    HRESULT hr = create(nullptr, data.c_str(), nullptr,
        make<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment *>(
            [](HRESULT r, ICoreWebView2Environment *env) -> HRESULT {
                if (FAILED(r) || !env) { fail(L"The WebView2 runtime could not start", r); PostQuitMessage(1); return S_OK; }
                env->CreateCoreWebView2Controller(g_hwnd,
                    make<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller *>(
                        [](HRESULT r2, ICoreWebView2Controller *c) -> HRESULT {
                            if (FAILED(r2) || !c) { fail(L"The launcher window could not be created", r2); PostQuitMessage(1); return S_OK; }
                            g_controller = c; g_controller->AddRef();
                            g_controller->get_CoreWebView2(&g_webview);
                            ICoreWebView2Controller2 *c2 = nullptr;
                            if (SUCCEEDED(c->QueryInterface(kIID_ICoreWebView2Controller2, (void **)&c2)) && c2) {
                                COREWEBVIEW2_COLOR ink = {255, 0x10, 0x14, 0x13};
                                c2->put_DefaultBackgroundColor(ink); c2->Release();
                            }
                            ICoreWebView2Settings *s = nullptr;
                            if (SUCCEEDED(g_webview->get_Settings(&s)) && s) {
                                wchar_t dev[8] = {};
                                bool devtools = GetEnvironmentVariableW(L"GOTVR_LAUNCHER_DEVTOOLS", dev, 8) && dev[0] == L'1';
                                s->put_AreDevToolsEnabled(devtools);
                                s->put_AreDefaultContextMenusEnabled(devtools);
                                s->put_IsStatusBarEnabled(FALSE);
                                s->put_IsZoomControlEnabled(TRUE);
                                s->put_IsWebMessageEnabled(TRUE);
                                s->Release();
                            }
                            ICoreWebView2_3 *w3 = nullptr;
                            if (FAILED(g_webview->QueryInterface(kIID_ICoreWebView2_3, (void **)&w3)) || !w3) {
                                fail(L"This WebView2 runtime is too old for the launcher", E_NOINTERFACE); PostQuitMessage(1); return S_OK;
                            }
                            w3->SetVirtualHostNameToFolderMapping(kHost, win::join(win::resDir(), L"ui").c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
                            w3->Release();
                            EventRegistrationToken tok;
                            // Only packaged pages may load; any other navigation is cancelled.
                            g_webview->add_NavigationStarting(make<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *>(
                                [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *a) -> HRESULT {
                                    LPWSTR uri = nullptr; a->get_Uri(&uri);
                                    if (!isOurs(uri)) a->put_Cancel(TRUE);
                                    if (uri) CoTaskMemFree(uri);
                                    return S_OK;
                                }), &tok);
                            g_webview->add_NewWindowRequested(make<ICoreWebView2NewWindowRequestedEventHandler, ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *>(
                                [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *a) -> HRESULT { a->put_Handled(TRUE); return S_OK; }), &tok);
                            g_webview->add_WebMessageReceived(make<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *>(
                                [](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *a) -> HRESULT {
                                    LPWSTR src = nullptr; a->get_Source(&src);
                                    bool ok = isOurs(src);
                                    if (src) CoTaskMemFree(src);
                                    if (!ok) return S_OK; // messages from anything but the packaged UI are ignored
                                    LPWSTR j = nullptr;
                                    if (SUCCEEDED(a->get_WebMessageAsJson(&j)) && j) { std::wstring t = j; CoTaskMemFree(j); onMessage(t); }
                                    return S_OK;
                                }), &tok);
                            resize();
                            g_webview->Navigate(g_startOnReport ? (std::wstring(kStartUrl) + L"#crash").c_str() : kStartUrl);
                            return S_OK;
                        }));
                return S_OK;
            }));
    if (FAILED(hr)) { fail(L"The WebView2 runtime could not be found", hr); PostQuitMessage(1); }
}

// ---- window
// Above the other windows without stealing the keyboard: Windows does not let a process that is not in front take the foreground,
// and after a crash nothing of GoTVR is in front.
static void raise(HWND h) {
    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetForegroundWindow(h);
}
static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: resize(); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        if (!g_controller) {
            RECT rect; GetClientRect(h, &rect);
            UINT dpi = GetDpiForWindow(h); if (!dpi) dpi = 96;
            const int pad = MulDiv(40, dpi, 96);
            rect.left += pad; rect.right -= pad;
            HFONT font = CreateFontW(-MulDiv(18, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            HGDIOBJ old = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0xe8, 0xe3, 0xd7));
            RECT measured = rect;
            DrawTextW(dc, g_startupMessage.c_str(), -1, &measured, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
            rect.top = std::max<LONG>(pad, (rect.bottom - (measured.bottom - measured.top)) / 2);
            DrawTextW(dc, g_startupMessage.c_str(), -1, &rect, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, old); DeleteObject(font);
        }
        EndPaint(h, &ps); return 0;
    }
    case WM_APP_WEBVIEW_PHASE: startupPhase((websetup::Phase)w); return 0;
    case WM_APP_WEBVIEW_READY: {
        auto *result = (websetup::Result *)l;
        g_webviewSetupBusy = false;
        const bool ready = result->ready;
        const auto error = result->error;
        delete result;
        if (ready) { startupPhase(websetup::Phase::Opening); startWebView(); }
        else {
            const auto message = L"GoTVR could not set up Microsoft WebView2.\n\n" + error +
                L"\n\nConnect to the internet, then choose Retry. You can also install WebView2 from Microsoft's website and reopen GoTVR.";
            if (MessageBoxW(h, message.c_str(), kTitle, MB_ICONERROR | MB_RETRYCANCEL) == IDRETRY) prepareWebView();
            else DestroyWindow(h);
        }
        return 0;
    }
    case WM_APP_RESTART:
        if (g_single) { ReleaseMutex(g_single); CloseHandle(g_single); g_single = nullptr; }
        if (!update::startNew()) MessageBoxW(h, L"The launcher was updated. Start GoTVRLauncher.exe again.", L"GoTVR Launcher", MB_ICONINFORMATION | MB_OK);
        DestroyWindow(h);
        return 0;
    case WM_APP_CRASH: postJson("{\"event\":\"crash\"}"); ShowWindow(h, IsIconic(h) ? SW_RESTORE : SW_SHOW); raise(h); return 0;
    case WM_APP_POST: { std::string *j = (std::string *)l; if (g_webview) g_webview->PostWebMessageAsJson(win::wide(*j).c_str()); delete j; return 0; }
    case WM_GETMINMAXINFO: {
        UINT dpi = GetDpiForWindow(h); if (!dpi) dpi = 96;
        auto *mm = (MINMAXINFO *)l; mm->ptMinTrackSize.x = MulDiv(980, dpi, 96); mm->ptMinTrackSize.y = MulDiv(680, dpi, 96);
        return 0;
    }
    case WM_DPICHANGED: {
        RECT *r = (RECT *)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY:
        g_webviewSetupClosed = true;
        if (g_controller) { g_controller->Close(); g_controller->Release(); g_controller = nullptr; }
        if (g_webview) { g_webview->Release(); g_webview = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

typedef HRESULT(WINAPI *SetAppIdFn)(PCWSTR);

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    bool updated = false;
    { int argc = 0; LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
      if(argv && argc==6 && !wcscmp(argv[1],L"--gpu-startup-trace")){
          std::wstring game=argv[2],profile=argv[3],ready=argv[4];const bool flat=!wcscmp(argv[5],L"flat");LocalFree(argv);
          if(!svc::isGameDir(game)||_wcsicmp(win::fullPath(profile).c_str(),win::fullPath(svc::modDir(game)).c_str())||
             ready.rfind(L"Local\\GoTVR.TraceReady.",0)!=0)return 2;
          return startup_trace::watch(game,profile,ready.c_str(),flat?"flat":"vr");
      }
      if (argv && argc >= 4 && !wcscmp(argv[1], L"--probe-xr")) return probe::child(argv[2], argv[3]); // headset check child process
      // The single-file launcher: its embedded package is unpacked before anything reads the UI, the loader or the payload (bundle.h).
      // "--unpack-check" does only that and reports through the exit code (0 ready, 3 failed; 4 = nothing embedded) and unpack-check.txt.
      const bool check = argv && argc >= 2 && !wcscmp(argv[1], L"--unpack-check");
      updated = argv && argc >= 2 && !wcscmp(argv[1], L"--updated");
      g_startOnReport = argv && argc >= 2 && !wcscmp(argv[1], L"--crash-report");   // started by GoTVRHost after the game ended badly (mod/src/crash_watch.h)
      const bool checkUpd = argv && argc >= 2 && !wcscmp(argv[1], L"--check-update"), applyUpd = argv && argc >= 2 && !wcscmp(argv[1], L"--apply-update");
      if (argv) LocalFree(argv);
      std::string bundleErr; const bool bundleOk = bundle::prepare(svc::stateDir(), bundleErr);
      if (check) {
          std::string embeddedZip; const bool has = bundle::embedded(embeddedZip);
          std::vector<std::wstring> files; if (bundleOk && has) win::listFiles(win::resDir(), L"", files);
          win::makeDirs(svc::stateDir());
          win::writeFileAtomic(win::join(svc::stateDir(), L"unpack-check.txt"), (bundleOk ? std::string(has ? "ready " : "folder-package ") : "failed ") + win::utf8(win::resDir()) + " files " + std::to_string(files.size()) + (bundleErr.empty() ? "" : " error " + bundleErr) + "\n");
          return !bundleOk ? 3 : has ? 0 : 4;
      }
      // "--check-update" / "--apply-update": the update steps without the window (update.h). The answer goes to update-check.txt in the
      // state folder; exit code 0 = done (for --check-update: 0 newest, 10 a newer release exists), 5 = failed.
      if (bundleOk && (checkUpd || applyUpd)) {
          std::string e, code, r = applyUpd ? update::apply(nullptr, e, code) : update::check(e);
          win::makeDirs(svc::stateDir());
          win::writeFileAtomic(win::join(svc::stateDir(), L"update-check.txt"), (e.empty() ? r : "error " + (code.empty() ? std::string("network") : code) + ": " + e) + "\n");
          if (!e.empty()) return code == "current" ? 0 : 5;
          return !applyUpd && r.find("\"updateAvailable\":true") != std::string::npos ? 10 : 0;
      }
      if (!bundleOk) { MessageBoxW(nullptr, (L"GoTVR Launcher could not unpack its files.\n\n" + win::wide(bundleErr)).c_str(), L"GoTVR Launcher", MB_ICONERROR | MB_OK); return 1; } }
    HANDLE single = CreateMutexW(nullptr, TRUE, L"GoTVR.Launcher.SingleInstance");
    // Started by the launcher it just replaced ("--updated"): that one is closing; wait for it instead of handing over to it.
    for (int i = 0; updated && GetLastError() == ERROR_ALREADY_EXISTS && i < 100; ++i) {
        if (single) CloseHandle(single);
        Sleep(100);
        single = CreateMutexW(nullptr, TRUE, L"GoTVR.Launcher.SingleInstance");
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(kClass, nullptr)) {
            if (g_startOnReport) PostMessageW(other, WM_APP_CRASH, 0, 0);   // the launcher that is already open goes to its Report page
            else { ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); } }
        return 0;
    }
    g_single = single;
    report::rememberLauncher(update::exePath());   // where GoTVRHost finds this launcher after a crash
    update::cleanup(updated ? 30 : 1);   // the exe this one replaced
    if (auto setId = (SetAppIdFn)(void *)GetProcAddress(GetModuleHandleW(L"shell32.dll"), "SetCurrentProcessExplicitAppUserModelID")) setId(L"GoTVR.Launcher");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc = {sizeof wc};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(0x10, 0x14, 0x13));
    wc.lpszClassName = kClass;
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);

    UINT dpi = GetDpiForSystem(); if (!dpi) dpi = 96;
    int ww = MulDiv(1366, dpi, 96), wh = MulDiv(900, dpi, 96);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    ww = std::min<int>(ww, wa.right - wa.left); wh = std::min<int>(wh, wa.bottom - wa.top);
    g_hwnd = CreateWindowExW(0, kClass, kTitle, WS_OVERLAPPEDWINDOW, wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, (LPARAM)wc.hIcon);
    SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)wc.hIconSm);
    ShowWindow(g_hwnd, g_startOnReport ? SW_SHOWNORMAL : show);
    UpdateWindow(g_hwnd);
    if (g_startOnReport) raise(g_hwnd);
    prepareWebView();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    CoUninitialize();
    if (g_single) CloseHandle(g_single);
    return (int)msg.wParam;
}
