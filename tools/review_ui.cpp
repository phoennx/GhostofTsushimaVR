// The launcher's optional extras: the catalog entries, the shipped defaults and the bytes a Save writes.
// C++17, no Win32, no game, no writes. Usage: review_ui [src folder]   (default: the folder above this file)
// It reads the real catalog.js, app.js and owner-defaults files, and patches copies in memory with the launcher's own ini::patch.
#include "../launcher/src/ini.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace {
int checks = 0, failures = 0;
void check(bool ok, const char *what, const char *key = "") {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL %s %s\n", what, key); }
}

struct Spec { const char *key, *category, *type, *fallback, *parent; int lo, hi; };
const Spec kSpecs[] = {
    {"hud_katana_v2",        "HUD",          "toggle", "0",   "",                0, 1},
    {"hud_ranged_v2",        "HUD",          "toggle", "0",   "",                0, 1},
    {"hud_ranged_delay_ms",  "HUD",          "range",  "250", "hud_ranged_v2",   0, 2000},
    {"hud_ranged_opacity",   "HUD",          "range",  "80",  "hud_ranged_v2",   10, 100},
    {"hud_sight_v2",         "HUD",          "toggle", "0",   "",                0, 1},
    {"hud_sight_drop",       "HUD",          "toggle", "0",   "hud_sight_v2",    0, 1},
    {"hud_sight_size",       "HUD",          "range",  "100", "hud_sight_v2",    50, 200},
    {"hud_sight_opacity",    "HUD",          "range",  "90",  "hud_sight_v2",    15, 100},
    {"bow_fatigue_hardcore", "Combat",       "toggle", "0",   "",                0, 1},
    {"hud_menu_mips",        "HUD",          "toggle", "1",   "",                0, 1},
};
const size_t kCount = sizeof kSpecs / sizeof kSpecs[0];

// Of the optional switches in this contribution, only menu smoothing is on by default.
const char *const kOnByDefault[] = {"hud_menu_mips"};
// The owner's HUD: the extras must leave these shipped values alone.
const char *const kOwnerHud[][2] = {{"wrist_hud", "1"}, {"wrist_hud_glance", "1"}, {"wrist_hud_cut", "1"}, {"wrist_hud_mode", "1"},
    {"wrist_hud_panel_at_head_only", "0"}, {"hud_layer_clear_game_ui", "0"}};

// Systems the owner left out, and the contributed names a tester's INI may still hold: never offered here.
const char *const kNotOffered[] = {"bow_vr_handling", "bow_zero_by_draw", "bow_vr_audio", "ride_grip_reins", "ride_charge_gesture", "cutscene_bars_remove", "hud_smooth_follow", "blade_hud", "blade_hud_cut_flat", "blade_hud_res",
    "bow_reticle_mode", "bow_reticle_drop", "bow_reticle_size", "bow_reticle_opacity", "ranged_hud_enabled", "ranged_hud_opacity",
    "ranged_hud_delay_ms", "fp_ride_rein_grip_hold", "fp_ride_rein_charge_gesture"};

bool readFile(const std::string &path, std::string &out) {
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536]; size_t n;
    out.clear();
    while ((n = std::fread(buf, 1, sizeof buf, f)) != 0) out.append(buf, n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok && !out.empty();
}
std::string rootFolder(int argc, char **argv) {
    if (argc > 1) return argv[1];
    const std::string file = __FILE__;
    const size_t slash = file.find_last_of("/\\");
    return (slash == std::string::npos ? std::string(".") : file.substr(0, slash)) + "/..";
}
size_t count(const std::string &text, const std::string &what) {
    size_t n = 0;
    for (size_t p = text.find(what); p != std::string::npos; p = text.find(what, p + what.size())) ++n;
    return n;
}
bool has(const std::string &text, const std::string &what) { return text.find(what) != std::string::npos; }
std::string entryStart(const std::string &key) { return "G('" + key + "',"; }
// One catalog entry: from G( to its own closing parenthesis, stepping over quoted text.
std::string entry(const std::string &catalog, const std::string &key) {
    const size_t at = catalog.find(entryStart(key));
    if (at == std::string::npos) return {};
    int depth = 0; char quote = 0;
    for (size_t i = at; i < catalog.size(); ++i) {
        const char c = catalog[i];
        if (quote) { if (c == '\\') ++i; else if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"' || c == '`') { quote = c; continue; }
        if (c == '(') ++depth;
        else if (c == ')' && --depth == 0) return catalog.substr(at, i + 1 - at);
    }
    return {};
}
std::string quoted(const std::string &row, const std::string &name) {
    const std::string start = name + ": '";
    const size_t at = row.find(start);
    if (at == std::string::npos) return {};
    const size_t from = at + start.size(), end = row.find('\'', from);
    return end == std::string::npos ? std::string() : row.substr(from, end - from);
}
// A whole number written as such: "1.5" or a missing property is -1.
int whole(const std::string &row, const std::string &name) {
    const std::string start = " " + name + ": ";
    size_t p = row.find(start);
    if (p == std::string::npos) return -1;
    p += start.size();
    size_t e = p;
    while (e < row.size() && row[e] >= '0' && row[e] <= '9') ++e;
    return e == p || e >= row.size() || row[e] != ',' ? -1 : std::atoi(row.substr(p, e - p).c_str());
}

void catalogEntries(const std::string &catalog) {
    check(count(catalog, "window.GOTVR_CATEGORIES = ") == 1 && has(catalog, "'Graphics', 'HUD', 'Combat'"), "dedicated HUD tab");
    // G() puts an entry in gotvr.ini [gotvr] unless the entry says otherwise.
    check(has(catalog, "Object.assign({file: 'gotvr', section: 'gotvr', key}, o)"), "G() still means gotvr.ini [gotvr]");
    for (const Spec &s : kSpecs) {
        const std::string key = s.key, row = entry(catalog, key);
        check(count(catalog, entryStart(key)) == 1 && count(catalog, "id: '" + key + "'") == 1, "listed exactly once:", s.key);
        check(quoted(row, "id") == key, "id is the INI key:", s.key);
        check(quoted(row, "category") == s.category, "category:", s.key);
        check(quoted(row, "type") == s.type, "type:", s.key);
        check(quoted(row, "fallback") == s.fallback, "value shown for an absent key:", s.key);
        check(has(row, "restart: true"), "applies at the next launch:", s.key);
        check(!quoted(row, "label").empty() && !quoted(row, "help").empty(), "label and help:", s.key);
        check(!has(row, "section:") && !has(row, "file:") && !has(row, "hidden:") && !has(row, "pending:"), "a visible [gotvr] setting:", s.key);
        if (std::string(s.type) == "toggle")
            check(quoted(row, "help").find(std::string(s.fallback) == "1" ? "On by default." : "Off by default.") == 0, "help states the same default:", s.key);
        if (std::string(s.type) == "range") {
            const int lo = whole(row, "min"), hi = whole(row, "max"), step = whole(row, "step"), shown = std::atoi(s.fallback);
            check(lo == s.lo && hi == s.hi, "range:", s.key);
            check(step > 0 && (hi - lo) % (step > 0 ? step : 1) == 0 && (shown - lo) % (step > 0 ? step : 1) == 0, "whole steps that reach both ends and the default:", s.key);
            check(shown >= lo && shown <= hi, "default inside the range:", s.key);
            check(!quoted(row, "unit").empty() && !has(row, "displayDivisor"), "unit, saved as shown:", s.key);
        }
        const std::string parent = s.parent;
        if (parent.empty()) { check(!has(row, "locked:"), "stands on its own:", s.key); continue; }
        const std::string label = quoted(entry(catalog, parent), "label");
        check(has(row, "locked: s => s." + parent + " !== '1' ?"), "needs its switch on:", s.key);
        check(!label.empty() && has(row, "'Turn on \"" + label + "\" first.'"), "names that switch:", s.key);
        check(catalog.find(entryStart(parent)) < catalog.find(entryStart(key)), "comes after its switch:", s.key);
    }
    for (const char *name : kNotOffered) check(!has(catalog, entryStart(name)), "not offered:", name);
    // Count only the switches that remain in the settings catalog.
    size_t on = 0;
    for (const Spec &s : kSpecs) if (std::string(s.type) == "toggle" && std::string(s.fallback) == "1") ++on;
    check(on == sizeof kOnByDefault / sizeof kOnByDefault[0], "expected optional switch count");
    for (const char *key : kOnByDefault) check(quoted(entry(catalog, key), "fallback") == "1", "on when absent:", key);
    for (const char *id : {"fx_vignette", "fx_low_health"}) check(quoted(entry(catalog, id), "category") == "HUD", "HUD feedback", id);
    // Either hand takes the reins, and the charge needs them held.
    check(has(catalog, "['Take the reins',") && has(catalog, "hold {LG}, {RG} or both"), "either hand or both take the reins");
    check(has(catalog, "['Gallop motion to charge',") && has(catalog, "with either hand or both") && has(catalog, "pump them in a quick, steady rhythm") && has(catalog, "Two pumps start the charge") && has(catalog, "Gripping alone does not charge"), "a charge needs held reins and the gallop motion");
    check(!has(catalog, "Both moves are optional") && !has(catalog, "ride_charge_gesture") && !has(catalog, "ride_grip_reins"), "no settings or badges for permanent riding moves");
    check(has(catalog, "up to three marks") && has(catalog, "ring where your bow or blowgun points"), "sight guide distinguishes the reticle from drop estimates");
}

// app.js: what a missing gotvr.ini shows, and the guide's badge for a setting that is on without being in the INI.
void absentInApp(const std::string &app) {
    const size_t end = app.find("&&!fileOk('gotvr'))v=def.fallback;");
    const size_t from = end == std::string::npos ? end : app.rfind('\n', end);
    const std::string line = from == std::string::npos ? std::string() : app.substr(from, end - from);
    check(!line.empty(), "the no-INI fallback line");
    for (const char *key : kOnByDefault) check(has(line, "def.id==='" + std::string(key) + "'"), "on without a gotvr.ini:", key);
    check(has(app, "if(v===undefined&&fileOk(def.file)){inherited.add(def.id);v=def.fallback;}"), "only an absent key takes the fallback");
    check(count(app, "'ON BY DEFAULT'") == 1, "the guide tells a default from a saved value");
}

void shippedDefaults(const std::string &defaults, const std::string &js, const std::string &json) {
    const ini::Section gotvr = ini::read(defaults, "gotvr"), controls = ini::read(defaults, "controls");
    check(gotvr.found && controls.found, "shipped profile sections");
    for (const Spec &s : kSpecs) {
        const std::string name = "\"" + std::string(s.key) + "\"";
        check(!gotvr.keys.count(s.key) && !controls.keys.count(s.key), "absent from the shipped INI:", s.key);
        check(!has(js, name) && !has(json, name), "absent from the shipped profile data:", s.key);
    }
    for (const auto &hud : kOwnerHud) {
        const auto it = gotvr.keys.find(hud[0]);
        check(it != gotvr.keys.end() && it->second.size() == 1 && it->second[0].value == hud[1], "owner's HUD value unchanged:", hud[0]);
    }
}

std::string without(const std::string &text, const std::string &part) {
    const size_t at = text.find(part);
    return at == std::string::npos ? text : text.substr(0, at) + text.substr(at + part.size());
}
std::string valueOf(const std::string &text, const std::string &section, const std::string &key) {
    const ini::Section sec = ini::read(text, section);
    const auto it = sec.keys.find(key);
    return it == sec.keys.end() || it->second.size() != 1 ? std::string("(absent)") : it->second[0].value;
}

using Changes = std::vector<std::pair<std::string, std::string>>;
void savedBytes(const std::string &defaults) {
    const std::string nl = ini::newlineOf(defaults);
    check(ini::patch(defaults, Changes{}).text == defaults, "no change, no byte");
    // One setting: its own line and nothing else, and the other fourteen stay absent.
    for (const Spec &s : kSpecs) {
        const std::string value = std::string(s.type) != "toggle" ? std::to_string(s.hi) : std::string(s.fallback) == "1" ? "0" : "1";   // what a click saves
        const ini::PatchResult r = ini::patch(defaults, Changes{{s.key, value}});
        check(r.ok && r.appended.size() == 1 && r.changed.empty(), "adds one key:", s.key);
        check(without(r.text, std::string(s.key) + "=" + value + nl) == defaults, "every other byte kept:", s.key);
        check(valueOf(r.text, "gotvr", s.key) == value && valueOf(r.text, "controls", s.key) == "(absent)", "read back from [gotvr]:", s.key);
        size_t others = 0;
        for (const Spec &o : kSpecs) if (o.key != s.key && valueOf(r.text, "gotvr", o.key) != "(absent)") ++others;
        check(others == 0, "no other extra appears:", s.key);
    }
    // On by default: a saved 0 is in the file and stays there through other saves, and 1 edits that same line.
    for (const char *key : kOnByDefault) {
        const std::string k = key;
        const ini::PatchResult off = ini::patch(defaults, Changes{{k, "0"}});
        const ini::PatchResult other = ini::patch(off.text, Changes{{"hud_sight_v2", "1"}});
        check(off.ok && other.ok && valueOf(other.text, "gotvr", k) == "0", "a saved 0 is kept:", key);
        const ini::PatchResult on = ini::patch(off.text, Changes{{k, "1"}});
        check(on.ok && on.changed.size() == 1 && on.appended.empty() && valueOf(on.text, "gotvr", k) == "1", "back on edits in place:", key);
    }
    // All of them at once, then one edit and one save of the same value.
    Changes all; std::string block;
    for (const Spec &s : kSpecs) { all.push_back({s.key, s.fallback}); block += std::string(s.key) + "=" + s.fallback + nl; }
    const ini::PatchResult every = ini::patch(defaults, all);
    check(every.ok && every.appended.size() == kCount && without(every.text, block) == defaults, "all optional settings in one save");
    const ini::PatchResult edit = ini::patch(every.text, Changes{{"hud_sight_size", "75"}});
    check(edit.ok && edit.changed.size() == 1 && edit.appended.empty() && valueOf(edit.text, "gotvr", "hud_sight_size") == "75", "edits in place");
    const std::string before = "hud_sight_size=100" + nl, after = "hud_sight_size=75" + nl;
    check(without(edit.text, after) == without(every.text, before), "an edit changes only its value");
    check(ini::patch(edit.text, Changes{{"hud_sight_size", "75"}}).text == edit.text, "the same value writes nothing");
    // Files a player may have.
    const ini::PatchResult bare = ini::patch("[gotvr]\r\nxr=4", Changes{{"hud_sight_v2", "1"}});
    check(bare.ok && bare.text == "[gotvr]\r\nxr=4\r\nhud_sight_v2=1\r\n", "last line without a line break");
    const std::string elsewhere = "[gotvr]\nxr=4\n\n[controls]\nride_grip_reins=0\n";
    const ini::PatchResult section = ini::patch(elsewhere, Changes{{"ride_grip_reins", "1"}});
    check(section.ok && section.text == "[gotvr]\nxr=4\nride_grip_reins=1\n\n[controls]\nride_grip_reins=0\n", "the same name in [controls] is another setting");
    const ini::PatchResult twice = ini::patch("[gotvr]\r\nhud_sight_v2=0\r\nHUD_SIGHT_V2=1\r\n", Changes{{"hud_sight_v2", "1"}});
    check(!twice.ok && twice.code == "duplicate", "a key listed twice is refused, not guessed");
    const std::string tester = "[gotvr]\r\nblade_hud=1\r\nranged_hud_enabled=1\r\n";
    const ini::PatchResult kept = ini::patch(tester, Changes{{"hud_ranged_v2", "1"}});
    check(kept.ok && kept.text == tester + "hud_ranged_v2=1\r\n", "contributed keys left as they are");
}
}   // namespace

int main(int argc, char **argv) {
    const std::string ui = rootFolder(argc, argv) + "/launcher/ui/";
    std::string catalog, app, defaults, js, json;
    if (!readFile(ui + "catalog.js", catalog) || !readFile(ui + "app.js", app) || !readFile(ui + "defaults/owner-defaults.ini", defaults) ||
        !readFile(ui + "defaults/owner-defaults.js", js) || !readFile(ui + "defaults/owner-defaults.json", json)) {
        std::printf("review_ui: cannot read %s - pass the src folder as the first argument\n", ui.c_str());
        return 2;
    }
    catalogEntries(catalog);
    absentInApp(app);
    shippedDefaults(defaults, js, json);
    savedBytes(defaults);
    std::printf("review_ui: %d checks, %d failures: %s\n", checks, failures, failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
