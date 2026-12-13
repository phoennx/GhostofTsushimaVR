// The game's own graphics settings (Settings -> Graphics). Ghost of Tsushima keeps them as REG_DWORDs under
// HKCU\Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT\Graphics (its settings reader 0x140461960 /
// writer 0x140462DA0 in the v1053.9 exe, both REG_DWORD, 4 bytes). The names and value ranges below come from that exe:
// its settings table (0x1404600F0), its menu option lists (0x14048xxxx) and its presets (0x140462260).
// Reading never writes. Saving changes only the names the player changed, only names that are editable here, only values
// inside the game's own range, only values that already exist (nothing is created), never while the game runs, after a
// revision check; the previous values are written to a backup file first, and every write is read back.
// Locked compatibility settings are prepared before VR launch, with backup/rollback;
// reading or opening the launcher never writes them (see catalog.js).
#pragma once
#include "win.h"
#include "json.h"
#include "services.h"
#include "../../mod/src/startup_graphics.h"
#include "../../mod/src/vr_graphics_policy.h"
#include <map>

namespace gamegfx {

static const wchar_t *kKey = startup_graphics::kGraphicsKey;

// name, highest value the game's menu offers, editable from the launcher
struct Entry { const char *name; int max; bool editable; int min = 0; };
inline const std::vector<Entry> &all() {
    static const std::vector<Entry> e = {
        {"TextureQuality", 3, true}, {"TextureFiltering", 4, true}, {"ShadowQuality", 4, true}, {"LevelOfDetail", 3, true},
        {"TerrainDetail", 2, true}, {"VolumetricFogQuality", 4, true}, {"HairQuality", 4, true}, {"ScreenSpaceShadows", 3, true, 1}, // not Off: the see-through arms (BUG-80)
        {"ParticleLighting", 3, true}, {"WaterCaustics", 1, true},
        {"Bloom", 1, true}, {"AsyncCompute", 1, true}, {"VSync", 4, true}, {"ReflexMode", 3, true},
        // Not freely editable: required compatibility values are prepared at VR launch.
        {"AmbientOcclusionQuality", 4, false}, {"ScreenSpaceReflections", 3, false},   // see-through arms / hand ghost in first person
        {"DOFQuality", 5, true}, {"MotionBlurScale", -1, false}, {"FilmGrainStrength", -1, false}, {"Vignette", 1, false},
        {"LensFlares", 1, false}, {"ScreenEffects", 1, false}, {"FrameGen", 2, false}, {"DLSSG", 1, false},
        {"AA", 6, false}, {"UpscaleMethod", 3, false}, {"UpscaleQuality", 5, false}, {"UpscaleSharpness", 1000, true},
        {"Fullscreen", 1, false}, {"ExclusiveFullscreen", 1, false},
    };
    return e;
}
inline const Entry *find(const std::string &n) { for (auto &e : all()) if (n == e.name) return &e; return nullptr; }

// Current values (only names that exist as REG_DWORD). false when the key does not exist.
inline bool readAll(std::map<std::string, DWORD> &out, std::wstring *resolved = nullptr) {
    out.clear(); std::wstring path=kKey; HKEY h=nullptr;
    const auto result=startup_graphics::openProfile(path,KEY_READ,h);
    if(resolved)*resolved=path;
    if(result!=ERROR_SUCCESS)return false;
    for (auto &e : all()) {
        DWORD t = 0, v = 0, c = sizeof v;
        if (RegQueryValueExA(h, e.name, nullptr, &t, (LPBYTE)&v, &c) == ERROR_SUCCESS && t == REG_DWORD && c == 4) out[e.name] = v;
    }
    RegCloseKey(h); return true;
}
inline std::string revisionOf(const std::map<std::string, DWORD> &m, const std::wstring &path) {
    std::string s=win::utf8(path)+"\n"; for (auto &kv : m) s += kv.first + "=" + std::to_string(kv.second) + "\n";
    return win::sha256(s);
}

// The same shape as inifiles::read, so the UI treats it like a settings file (section "Graphics").
inline std::string read() {
    std::map<std::string, DWORD> m; std::wstring path; bool ok = readAll(m,&path);
    json::Writer w; w.beginObject().kv("id", "game").kv("label", "Game graphics").kv("path", "HKCU\\" + win::utf8(path));
    if (!ok) { w.kv("exists", false).endObject(); return w.text(); }
    w.kv("exists", true).kv("revision", revisionOf(m,path)).key("entries").beginArray();
    for (auto &kv : m) w.beginObject().kv("section", "Graphics").kv("key", kv.first).kv("value", std::to_string(kv.second)).kvInt("count", 1).endObject();
    w.endArray().endObject();
    return w.text();
}

// changes: [{section, key, value}] - value a whole number as text
inline std::string save(const json::Value &changes, const std::string &revision, std::string &err, std::string &code) {
    if (win::processRunning(L"GhostOfTsushima.exe")) { code = "running"; err = "Close the game before saving its graphics settings: it writes its own settings back when it exits."; return ""; }
    std::map<std::string, DWORD> cur; std::wstring path;
    if (!readAll(cur,&path)) { code = "missing"; err = "The game's graphics settings were not found. Start the game once and open its graphics menu."; return ""; }
    if (revisionOf(cur,path) != revision) { code = "changed"; err = "The game's graphics settings changed since the launcher read them. Nothing was saved."; return ""; }
    if (changes.type != json::Value::Array || changes.a.empty()) { code = "empty"; err = "There are no changes to save."; return ""; }
    std::vector<std::pair<std::string, DWORD>> todo;
    for (auto &c : changes.a) {
        std::string k = c.str("key"); const json::Value *v = c.get("value"); const Entry *e = find(k);
        if (!e || !e->editable) { code = "invalid"; err = k + " is not changed by the launcher."; return ""; }
        if (!cur.count(k)) { code = "invalid"; err = k + " is not in the game's saved settings yet; it is not created by the launcher."; return ""; }
        if (!v || v->type != json::Value::String || v->s.empty() || v->s.size() > std::to_string(e->max).size() || v->s.find_first_not_of("0123456789") != std::string::npos) { code = "invalid"; err = "Invalid value for " + k + "."; return ""; }
        int n = std::stoi(v->s); if (n < e->min || n > e->max) { code = "invalid"; err = k + " must be from " + std::to_string(e->min) + " to " + std::to_string(e->max) + "."; return ""; }
        if ((DWORD)n != cur[k]) todo.push_back({k, (DWORD)n});
    }
    std::vector<std::string> changed;
    if (!todo.empty()) {
        // backup of every value read, before anything is written
        json::Writer b; b.beginObject().kv("key", "HKCU\\" + win::utf8(path)).kv("saved", win::utf8(win::stamp())).key("values").beginObject();
        for (auto &kv : cur) b.kvInt(kv.first.c_str(), (long long)kv.second);
        b.endObject().endObject();
        std::wstring dir = win::join(svc::stateDir(), L"backups"), e;
        if (!win::makeDirs(dir) || !win::writeFileAtomic(win::join(dir, L"game-graphics-" + win::backupStamp() + L".json"), b.text(), &e)) { code = "io"; err = "Could not back up the game's graphics settings, so nothing was saved."; return ""; }
        std::map<std::string,DWORD> latest;std::wstring latestPath;
        if(!readAll(latest,&latestPath)||revisionOf(latest,latestPath)!=revision){code="changed";err="The game's graphics settings changed before saving. Nothing was saved.";return "";}
        HKEY h; if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ | KEY_SET_VALUE, &h) != ERROR_SUCCESS) { code = "io"; err = "Could not open the game's graphics settings for writing."; return ""; }
        for (auto &t : todo) {
            DWORD v = t.second, back = 0, ty = 0, c = 4;
            bool ok = RegSetValueExA(h, t.first.c_str(), 0, REG_DWORD, (const BYTE *)&v, 4) == ERROR_SUCCESS &&
                      RegQueryValueExA(h, t.first.c_str(), nullptr, &ty, (LPBYTE)&back, &c) == ERROR_SUCCESS && ty == REG_DWORD && back == v;
            if (!ok) {   // put back what was already written
                for (auto &d : changed) { DWORD o = cur[d]; RegSetValueExA(h, d.c_str(), 0, REG_DWORD, (const BYTE *)&o, 4); }
                DWORD original=cur[t.first];RegSetValueExA(h,t.first.c_str(),0,REG_DWORD,(const BYTE*)&original,4);
                RegCloseKey(h); code = "verify"; err = t.first + " did not save; the earlier values were put back."; return "";
            }
            changed.push_back(t.first);
        }
        RegCloseKey(h);
    }
    json::Writer w; w.beginObject().key("file").raw(read()).key("changed").beginArray();
    for (auto &k : changed) w.str("Graphics." + k);
    w.endArray().key("appended").beginArray().endArray().endObject();
    return w.text();
}

// The game reads these values before loading the XInput proxy. Only an explicit
// launcher launch can prepare that first read. Missing settings remain game-owned.
class LaunchGraphics {
    struct Edit { const char *name; DWORD previous, wanted; };
    HKEY key = nullptr;
    std::vector<Edit> applied;
    bool keep = false;

    static bool readDword(HKEY key, const char *name, DWORD &value) {
        DWORD type = 0, size = sizeof value;
        return RegQueryValueExA(key, name, nullptr, &type, (BYTE *)&value, &size) == ERROR_SUCCESS
            && type == REG_DWORD && size == sizeof value;
    }
    bool writeDword(const char *name, DWORD value) {
        return RegSetValueExA(key, name, 0, REG_DWORD, (const BYTE *)&value, sizeof value) == ERROR_SUCCESS;
    }

public:
    LaunchGraphics() = default;
    LaunchGraphics(const LaunchGraphics &) = delete;
    LaunchGraphics &operator=(const LaunchGraphics &) = delete;

    ~LaunchGraphics() {
        if (!keep) {
            for (auto edit = applied.rbegin(); edit != applied.rend(); ++edit) {
                DWORD actual = 0;
                if (readDword(key, edit->name, actual) && actual == edit->wanted)
                    writeDword(edit->name, edit->previous);
            }
        }
        if (key) RegCloseKey(key);
    }

    void commit() { keep = true; }

    bool prepare(const std::wstring &ini, const std::wstring &backups, std::string &err) {
        if (GetPrivateProfileIntW(L"gotvr", L"xr", 0, ini.c_str()) != 4) return true;
        wchar_t value[32];
        GetPrivateProfileStringW(L"gotvr", L"play_mode", L"vr", value, 32, ini.c_str());
        if (!_wcsicmp(value, L"flat")) return true;
        GetPrivateProfileStringW(L"gotvr", L"vr_aa", L"taa", value, 32, ini.c_str());
        const int upscaler = startup_graphics::upscalerOf(value);   // dlss / fsr / none (TAA)
        GetPrivateProfileStringW(L"gotvr", startup_graphics::qualityKey(upscaler), startup_graphics::qualityDefault(upscaler), value, 32, ini.c_str());
        const bool headsetSize = GetPrivateProfileIntW(L"gotvr", L"render_size", 2304, ini.c_str()) != 0;
        const auto choice=startup_graphics::chooseFor(upscaler,value);
        GetPrivateProfileStringW(L"gotvr",L"vr_ambient_occlusion",L"4",value,32,ini.c_str());   // 7 Dec: a missing key is XeGTAO (the owner's default)
        return prepareChoice(choice,backups,err,true,headsetSize,vr_graphics_policy::parseAO(value));
    }

    // Called inside the INI transaction, including when the requested INI
    // value already matches. Only active quality edits own the game's AA tuple.
    bool prepareSave(const std::string& text,const json::Value& changes,const std::string& expected,
                     const std::wstring& backups,std::string& err,std::string& code){
        const auto section=ini::read(text);
        const auto aa=section.keys.find("vr_aa");
        const auto up=aa==section.keys.end()?std::string{}:ini::lower(aa->second.front().value);
        bool explicitChoice=false,modeChanged=false;
        for(const auto& c:changes.a){
            if(ini::lower(c.str("section"))!="gotvr")continue;
            const auto k=ini::lower(c.str("key"));
            explicitChoice|=k=="vr_aa" || (up=="dlss" && k=="dlss_quality") ||
                            (up=="fsr" && k=="fsr_quality");
            modeChanged|=k=="xr" || k=="play_mode";
        }
        if(!explicitChoice&&!modeChanged)return true;
        std::map<std::string,DWORD> current;std::wstring path;
        if(!expected.empty() && (!readAll(current,&path) || revisionOf(current,path)!=expected)){
            err="The game's graphics settings changed before saving. Reload the current choices.";
            code="changed";return false;
        }
        if(!prepareText(text,backups,err,explicitChoice,expected)){
            code="graphics";return false;
        }
        return true;
    }

    bool prepareText(const std::string& text,const std::wstring& backups,std::string& err,
                     bool explicitChoice=false,const std::string& expected={}){
        const auto section=ini::read(text);
        auto get=[&](const char* key,const char* fallback){auto it=section.keys.find(key);return it==section.keys.end()?std::string(fallback):it->second[0].value;};
        if(get("xr","0")!="4" || !_stricmp(get("play_mode","vr").c_str(),"flat"))return true;
        const int upscaler=startup_graphics::upscalerOf(win::wide(get("vr_aa","taa")).c_str());
        const auto quality=get(upscaler==startup_graphics::kFsr?"fsr_quality":"dlss_quality",upscaler==startup_graphics::kFsr?"quality":"game");
        const auto choice=startup_graphics::chooseFor(upscaler,win::wide(quality).c_str());
        if(explicitChoice && (choice.method<0 || (upscaler==startup_graphics::kNone &&
            _stricmp(get("vr_aa","").c_str(),"taa")))){
            err="Choose a supported upscaler and quality in Picture before saving.";
            return false;
        }
        return prepareChoice(choice,backups,err,false,false,0,explicitChoice,expected);
    }

    bool prepareChoice(startup_graphics::Choice desired,const std::wstring& backups,std::string& err,
                       bool vrLaunch=false,bool headsetSize=false,DWORD aoMode=0,
                       bool explicitChoice=false,const std::string& expected={}){
        std::wstring path = kKey;
        HKEY read = nullptr;
        const LSTATUS opened = startup_graphics::openProfile(path, KEY_READ, read);
        if (opened == ERROR_FILE_NOT_FOUND && !explicitChoice && expected.empty()) return true;
        if (opened != ERROR_SUCCESS) {
            err = "Could not read the game's graphics settings before launch.";
            return false;
        }

        // Preserve the legacy missing-key fallback during startup. An explicit
        // Save cannot succeed with half an upscaler profile and then read DLAA
        // back. Do not invent native registry values on the player's behalf.
        if(explicitChoice){
            DWORD value=0;
            for(const char *name:{"UpscaleMethod","AA","UpscaleQuality"}){
                if(!strcmp(name,"UpscaleQuality") && desired.method==0)continue;
                if(!readDword(read,name,value)){
                    RegCloseKey(read);
                    err=std::string("The game has no usable ")+name+
                        " setting. Open the game's graphics menu once, close the game and reload the launcher.";
                    return false;
                }
            }
        }
        std::vector<Edit> profile, todo;
        bool graphicsAvailable=desired.method>=0;
        for (auto field : {std::pair<const char *, int>{"UpscaleMethod", desired.method},
                          {"UpscaleQuality", desired.quality}, {"AA", desired.aa}}) {
            if (field.second < 0) continue;
            DWORD previous;
            if (!readDword(read, field.first, previous)) {
                // Missing upscaler fields remain game-owned. VSync is independent
                // and still needs preparing when its existing value is available.
                profile.clear();todo.clear();graphicsAvailable=false;break;
            }
            profile.push_back({field.first, previous, (DWORD)field.second});
            if (previous != (DWORD)field.second) todo.push_back(profile.back());
        }
        if (graphicsAvailable && desired.aa < 0) {
            DWORD previous;
            if (readDword(read, "AA", previous)) {
                const int aa = startup_graphics::antiAliasingForSaved(desired.method, desired.aa, previous);
                if (aa >= 0) {
                    profile.push_back({"AA", previous, (DWORD)aa});
                    todo.push_back(profile.back());
                }
            }
        }
        DWORD sync;
        if(readDword(read,"VSync",sync)) {
            profile.push_back({"VSync",sync,0});
            if(sync)todo.push_back(profile.back());
        }
        if(vrLaunch) {
            // The game can restore these through its Defaults button. Live AO/SSR
            // toggles have previously rebuilt targets unsafely; prepare only their
            // existing, known values here, before the game creates any resources.
            const auto require=[&](const char* name,DWORD wanted,DWORD maximum,bool onlyOff=false){
                DWORD previous;
                if(!readDword(read,name,previous)||previous>maximum||(onlyOff&&previous!=0))return;
                profile.push_back({name,previous,wanted});
                if(previous!=wanted)todo.push_back(profile.back());
            };
            for(const auto& field:vr_graphics_policy::off) {
                if(!strcmp(field.name,"VSync"))continue; // already prepared independently
                require(field.name,vr_graphics_policy::wanted(field,aoMode),field.registryMax);
            }
            require("DLSSG",0,1); // older native FG key, when present; OFXR is independent
            require("ScreenSpaceShadows",1,3,true); // retain every already-enabled quality
            if(headsetSize) {
                // The headset-size hook owns the native windowed resize path only.
                // Do not bypass its fullscreen guard or alter desktop size/refresh.
                require("Fullscreen",0,1);
                require("ExclusiveFullscreen",0,1);
            }
        }
        RegCloseKey(read);
        auto sameSnapshot=[&](bool after){
            if(expected.empty()&&!explicitChoice)return true;
            std::wstring active;std::map<std::string,DWORD> current;
            if(readAll(current,&active)&&active==path){
                bool match=true;
                for(const auto& field:profile){
                    auto it=current.find(field.name);
                    if(it==current.end()||it->second!=(after?field.wanted:field.previous)){match=false;break;}
                    it->second=field.previous;
                }
                if(match&&(expected.empty()||revisionOf(current,active)==expected))return true;
            }
            err="The game's active graphics profile changed during the save. Reload the current choices.";
            return false;
        };
        if (todo.empty()) return sameSnapshot(false);

        json::Writer receipt;
        receipt.beginObject().kv("key", "HKCU\\" + win::utf8(path)).key("values").beginObject();
        for (const auto &edit : todo) receipt.kvInt(edit.name, edit.previous);
        receipt.endObject().endObject();
        const auto file = win::join(backups, L"startup-graphics-" + win::backupStamp() + L".json");
        if (!win::makeDirs(backups) || !win::writeFileAtomic(file, receipt.text())) {
            err = "Could not back up the game's graphics settings before launch.";
            return false;
        }
        if(!sameSnapshot(false))return false;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ | KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
            err = "Could not open the game's graphics settings before launch.";
            return false;
        }
        for (const auto &edit : todo) {
            DWORD actual;
            if (!readDword(key, edit.name, actual) || actual != edit.previous || !writeDword(edit.name, edit.wanted)) {
                err = "The game's graphics settings could not be prepared. Backup: " + win::utf8(file);
                return false;
            }
            applied.push_back(edit);
        }
        for (const auto &edit : profile) {
            DWORD actual;
            if (!readDword(key, edit.name, actual) || actual != edit.wanted) {
                err = "The prepared graphics setting could not be verified. Backup: " + win::utf8(file);
                return false;
            }
        }
        return sameSnapshot(true);
    }
};

} // namespace gamegfx
