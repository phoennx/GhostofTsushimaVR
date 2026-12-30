// Every INI the launcher may show and edit, by id. Paths are fixed here; the UI never sends a path.
// "{P}" is the settings folder of the mod in the game folder (GoTVR, or GoTVR-vr-test for a test build - profile.h); "{OFXR}" the folder of
// the OFXR layer DLL that profile loads (OFXR keeps ofxr_bridge.ini beside its DLL and its profiles in {P}\OFXR\profiles).
// Reading never writes. Saving patches only the changed keys (ini::patch) with a revision check, backup, atomic replace and read-back.
#pragma once
#include "win.h"
#include "json.h"
#include "ini.h"
#include "profile.h"
#include <functional>

namespace inifiles {

struct File { const char *id, *label, *rel, *owner; };
inline const std::vector<File> &all() {
    static const std::vector<File> f = {
        {"gotvr", "GoTVR settings", "{P}\\gotvr.ini", "GoTVR mod and host"},
        {"cheeky", "Cheeky Foveated DLSS", "CheekyFoveatedDLSS\\CheekyFoveatedDLSS.ini", "Cheeky (also editable in its F8 menu)"},
        {"ofxr", "OFXR Bridge", "{OFXR}\\ofxr_bridge.ini", "OFXR Bridge in GoTVRHost"},
        {"ofxr-profile", "OFXR Bridge profile", "{P}\\OFXR\\profiles\\ofxr-bridge.ini", "OFXR Bridge profile folder"},
        {"ofxr-host", "OFXR per-app profile (GoTVRHost)", "{P}\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini", "OFXR Bridge, GoTVRHost.exe"},
    };
    return f;
}
inline const File *find(const std::string &id) { for (auto &f : all()) if (id == f.id) return &f; return nullptr; }
inline std::wstring path(const std::wstring &game, const File &f) {
    const std::wstring rel = win::wide(f.rel);
    if (rel.rfind(L"{P}\\", 0) == 0) return win::join(prof::dir(game), rel.substr(4));
    if (rel.rfind(L"{OFXR}\\", 0) == 0) return win::join(prof::ofxrLayerDir(game), rel.substr(7));
    return win::join(game, rel);
}

// Put the copy made before a failed save back. Says "restored" only when the previous text (was) really is in the file again; otherwise it names the
// copy that still holds it.
inline std::string undoSave(const std::wstring &backup, const std::wstring &p, const std::string &was) {
    std::string now;
    if (CopyFileW(backup.c_str(), p.c_str(), FALSE) && win::readFile(p, now) && now == was) return "The file did not read back correctly; the previous file was restored.";
    return "The file did not read back correctly, and the previous file could not be put back. The previous settings are in " + win::utf8(backup) + ".";
}

inline std::string list(const std::wstring &game) {
    json::Writer w; w.beginArray();
    for (auto &f : all()) {
        std::wstring p = path(game, f); win::FileInfo i = win::info(p);
        w.beginObject().kv("id", f.id).kv("label", f.label).kv("path", win::utf8(p)).kv("owner", f.owner).kv("exists", i.present).kv("modified", i.modified).endObject();
    }
    w.endArray();
    return w.text();
}

inline std::string read(const std::wstring &game, const std::string &id, std::string &err) {
    const File *f = find(id); if (!f) { err = "Unknown settings file."; return ""; }
    std::wstring p = path(game, *f); std::string t;
    json::Writer w; w.beginObject().kv("id", id).kv("label", f->label).kv("path", win::utf8(p));
    if (!win::readFile(p, t)) { w.kv("exists", false).endObject(); return w.text(); }
    w.kv("exists", true).kv("revision", win::sha256(t)).kv("newline", ini::newlineOf(t) == "\r\n" ? "CRLF" : "LF");
    w.key("entries").beginArray();
    for (auto &e : ini::entries(t))
        w.beginObject().kv("section", e.section).kv("key", e.key).kv("value", e.value).kv("comment", e.comment).kv("topic", e.topic).kvInt("count", e.count).endObject();
    w.endArray().endObject();
    return w.text();
}

// changes: [{section, key, value}]
using BeforeCommit=std::function<bool(const std::string&,std::string&,std::string&)>;
inline std::string save(const std::wstring &game, const std::string &id, const json::Value &changes, const std::string &revision, std::string &err, std::string &code, const BeforeCommit &beforeCommit={}) {
    const File *f = find(id); if (!f) { err = "Unknown settings file."; return ""; }
    if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) { code = "running"; err = "Close the game before saving. The mod and its companions read and write these files while it runs."; return ""; }
    std::wstring p = path(game, *f); std::string t;
    // The pinned Cheeky archive ships no INI. Permit an explicit center
    // selection before first play, without creating a file during install.
    const bool first = !win::readFile(p, t);
    if (first) {
        const auto dir = win::parent(p);
        if (id != "cheeky" || !revision.empty() || changes.type != json::Value::Array || changes.a.size() != 1 ||
            changes.a[0].str("section") != "CheekyFoveatedDLSS" || changes.a[0].str("key") != "CenterPreset" ||
            !win::isFile(win::join(dir,L"CheekyFoveatedDLSSHost.dll")) ||
            !win::isFile(win::join(dir,L"CheekyFoveatedDLSSRuntime.dll")) ||
            GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND) {
            code = "missing"; err = win::utf8(p) + " was not found."; return "";
        }
        t = "[CheekyFoveatedDLSS]\r\nSchemaVersion=1\r\n";
    } else if (win::sha256(t) != revision) { code = "changed"; err = std::string(f->label) + " changed outside the launcher since it was loaded. Nothing was saved."; return ""; }
    if (changes.type != json::Value::Array || changes.a.empty()) { code = "empty"; err = "There are no changes to save."; return ""; }
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> bySection; std::vector<std::string> order;
    bool centerEdit=false;
    for (auto &c : changes.a) {
        std::string sec = c.str("section"), key = c.str("key");
        const json::Value *v = c.get("value");
        if (!v || v->type != json::Value::String) { code = "invalid"; err = "Invalid value for " + key + "."; return ""; }
        if (id == "cheeky" && ini::lower(sec) == "cheekyfoveateddlss" && ini::lower(key) == "centerpreset") {
            centerEdit=true;
            if (v->s != "0" && v->s != "5" && v->s != "10" && v->s != "11" && v->s != "12" && v->s != "13") {
                code = "invalid"; err = "Choose a supported Cheeky center preset."; return "";
            }
        }
        if (!bySection.count(sec)) order.push_back(sec);
        bySection[sec].push_back({key, v->s});
    }
    std::string out = t; std::vector<std::string> changed, appended;
    for (auto &sec : order) {
        ini::PatchResult r = ini::patch(out, bySection[sec], sec);
        if (!r.ok) { code = r.code; err = r.error; return ""; }
        out = r.text;
        for (auto &k : r.changed) changed.push_back(sec + "." + k);
        for (auto &k : r.appended) appended.push_back(sec + "." + k);
    }
    // Cheeky v0.6.3 matches both names exactly. Our general INI patcher
    // preserves spelling, including hand-edited names Cheeky will ignore.
    if (centerEdit) {
        bool found=false;
        for (const auto &e:ini::entries(out))
            if (e.section=="CheekyFoveatedDLSS" && e.key=="CenterPreset") found=true;
        if (!found) {
            code="invalid"; err="Cheeky requires the exact spelling [CheekyFoveatedDLSS] and CenterPreset in its INI."; return "";
        }
    }
    // 29 Nov (owner: "I save DLSS quality in the launcher and it keeps going back to DLAA"): the step that goes with the save (the game's own saved
    // graphics choice for vr_aa / dlss_quality) runs even when the INI already holds the chosen value. Before, a save that changed nothing in the
    // INI skipped it: with the game's saved choice at DLAA and gotvr.ini already at quality, choosing Quality wrote nothing anywhere and the
    // launcher, which shows the game's saved choice, showed DLAA again.
    if(beforeCommit){
        if(!beforeCommit(out,err,code))return "";
        // Preparing the native graphics backup takes time. Do not overwrite
        // a concurrent INI edit or commit to a now-inactive mod profile.
        std::string latest;
        if(path(game,*f)!=p || !win::readFile(p,latest) || latest!=t){
            code="changed";err="The settings file changed during the save. Reload the current choices.";return "";
        }
    }
    if (first) {
        // Cheeky may have created the file since inspection. Never replace
        // a concurrently created file, even between the check and rename.
        if (!win::writeFileAtomic(p, out, nullptr, true)) {
            code = win::isFile(p) ? "changed" : "io";
            err = "Could not create Cheeky's settings file. Reload the current choices."; return "";
        }
        std::string back;
        if (!win::readFile(p, back) || back != out) {
            code = "verify"; err = "Could not verify Cheeky's settings. Reload the current choices."; return "";
        }
    } else if (out != t) {
        std::wstring backup = p + L".launcher-" + win::backupStamp() + L".bak";
        if (!CopyFileW(p.c_str(), backup.c_str(), TRUE)) { code = "io"; err = "Could not back up the file, so nothing was saved."; return ""; }
        std::wstring e;
        if (!win::writeFileAtomic(p, out, &e)) { code = "io"; err = "Not saved: " + win::utf8(e) + ". The file is unchanged."; return ""; }
        std::string back;
        if (!win::readFile(p, back) || back != out) { code = "verify"; err = undoSave(backup, p, t); return ""; }
    }
    json::Writer w; w.beginObject().key("file").raw(read(game, id, err));
    w.key("changed").beginArray(); for (auto &k : changed) w.str(k); w.endArray();
    w.key("appended").beginArray(); for (auto &k : appended) w.str(k); w.endArray();
    w.endObject();
    return w.text();
}

} // namespace inifiles
