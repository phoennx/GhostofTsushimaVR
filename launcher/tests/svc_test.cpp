// Native service tests (Windows exe; run under Wine or Windows) against a fake game folder - never the real one.
#include "../src/services.h"
#include "../src/inifiles.h"
#include "../src/runtime.h"
#include <cstdio>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static void put(const std::wstring &p, const std::string &d) { win::makeDirs(win::parent(p)); win::writeFileAtomic(p, d); }
static std::string get(const std::wstring &p) { std::string d; win::readFile(p, d); return d; }
static json::Value J(const std::string &t) { json::Value v; if (!json::parse(t, v)) printf("bad json: %s\n", t.c_str()); return v; }

int wmain(int argc, wchar_t **argv) {
    setvbuf(stdout,nullptr,_IONBF,0);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // UI-only process status. This test executable can represent either
    // service without starting the launcher, game or headset host.
    {
        wchar_t file[1024]{};
        const DWORD n = GetModuleFileNameW(nullptr, file, 1024);
        const auto leaf = n && n < 1024 ? wcsrchr(file, L'\\') : nullptr;
        CHECK(leaf && leaf[1]);
        if (leaf && leaf[1]) {
            const auto missing = L"absent-test-5cb9d2c1.exe";
            win::ProcessWatch neither(missing, missing), game(leaf+1, missing), host(missing, leaf+1);
            CHECK(!neither.running());
            CHECK(game.running() && game.running());
            CHECK(host.running() && host.running());
        }
    }
    std::wstring root = win::exeDir();
    std::wstring game = win::join(root, L"fakegame\\Ghost of Tsushima DIRECTOR'S CUT");
    std::wstring liveCopy = argc > 1 ? argv[1] : L"";
    put(win::join(game, L"GhostOfTsushima.exe"), "MZ fake");
    // payload beside the test exe (as in the launcher package)
    put(win::join(root, L"payload\\xinput1_4.dll"), "dll v1");
    put(win::join(root, L"payload\\GoTVR\\GoTVRHost.exe"), "host v1");
    put(win::join(root, L"payload\\GoTVR\\openxr_loader.dll"), "loader");
    put(win::join(root, L"payload\\GoTVR\\fonts\\a.ttf"), "font");
    put(win::join(root, L"payload\\GoTVR\\gotvr.ini"), "[gotvr]\r\nxr=0\r\n"); // must be ignored
    std::string owner = get(win::join(root, L"ui\\launcher\\defaults\\owner-defaults.ini"));
    CHECK(win::sha256(owner) == svc::kOwnerDefaultsSha);

    // 1 validation
    CHECK(J(svc::validateJson(win::join(root, L"fakegame"))).boolean("valid")); // parent folder accepted -> child
    CHECK(J(svc::validateJson(win::join(root, L"fakegame"))).str("dir") == win::utf8(game));
    CHECK(!J(svc::validateJson(root)).boolean("valid"));
    CHECK(!svc::modInstalled(game));
    {   // the game build check: only the exe this mod was made for is "supported"
        CHECK(std::string(svc::gameBuild(game)) == "unknown");   // "MZ fake": no PE header
        auto pe = [](unsigned stamp) { std::string d(0x200, '\0'); d[0] = 'M'; d[1] = 'Z'; unsigned e = 0x80; memcpy(&d[0x3C], &e, 4); memcpy(&d[e], "PE\0\0", 4); memcpy(&d[e + 8], &stamp, 4); return d; };
        const std::wstring g2 = win::join(root, L"buildcheck"); put(win::join(g2, L"GhostOfTsushima.exe"), pe(game_builds::june2026.stamp));
        CHECK(std::string(svc::gameBuild(g2)) == "supported"); CHECK(J(svc::inspectDir(g2)).get("installation")->str("gameBuild") == "supported");
        put(win::join(g2, L"GhostOfTsushima.exe"), pe(game_builds::november2026.stamp)); CHECK(std::string(svc::gameBuild(g2)) == "supported");
        put(win::join(g2, L"GhostOfTsushima.exe"), pe(game_builds::november2026.stamp + 86400)); CHECK(std::string(svc::gameBuild(g2)) == "other");
        CHECK(std::string(svc::gameBuild(win::join(root, L"nowhere"))) == "unknown");
    }
    CHECK(svc::payloadFiles().size() == 4);

    // 2 fresh install: payload copied, owner INI written byte-identical
    svc::Error err;
    std::string r = svc::install(game, err);
    CHECK(err.code.empty()); if (!err.code.empty()) printf("  install error: %s\n", err.message.c_str());
    json::Value iv = J(r);
    CHECK(iv.str("ini") == "created");
    CHECK(get(svc::iniPath(game)) == owner);
    CHECK(get(win::join(game, L"xinput1_4.dll")) == "dll v1");
    CHECK(get(win::join(game, L"GoTVR\\fonts\\a.ttf")) == "font");
    CHECK(svc::modInstalled(game));
    CHECK(win::wide(svc::savedGameDir().empty() ? "" : win::utf8(svc::savedGameDir())) == game);

    // 3 the owner's live INI (copy) is never touched by a reinstall; replaced binaries are backed up
    if (!liveCopy.empty()) put(svc::iniPath(game), get(liveCopy));
    std::string before = get(svc::iniPath(game));
    CHECK(svc::matchesPackage(game));   // the game folder holds this package's mod files
    put(win::join(root, L"payload\\xinput1_4.dll"), "dll v2");
    CHECK(!svc::matchesPackage(game));  // a newer launcher: its mod is offered (Setup, the notice on every page)
    CHECK(J(svc::inspectDir(game)).get("installation")->boolean("modInstalled") && !J(svc::inspectDir(game)).get("installation")->boolean("matchesPackage"));
    err = {}; r = svc::install(game, err);
    CHECK(err.code.empty());
    iv = J(r);
    CHECK(iv.str("ini") == "kept");
    CHECK(get(svc::iniPath(game)) == before);
    CHECK(get(win::join(game, L"xinput1_4.dll")) == "dll v2");
    CHECK(svc::matchesPackage(game));
    std::wstring bdir = win::wide(iv.str("backupDir"));
    CHECK(!bdir.empty() && get(win::join(bdir, L"xinput1_4.dll")) == "dll v1");
    CHECK(!win::isFile(win::join(bdir, L"GoTVR\\GoTVRHost.exe"))); // unchanged files are not rewritten or backed up

    // 4 read: live values, revision
    json::Value c = J(svc::configJson(game));
    CHECK(c.boolean("exists"));
    std::string rev = c.str("revision");
    CHECK(rev == win::sha256(before));
    const json::Value *vals = c.get("values");
    CHECK(vals && vals->get("render_size"));
    std::string oldSize = vals->str("render_size");
    // reading changes nothing
    CHECK(get(svc::iniPath(game)) == before);

    // 5 save one key -> only that key changes, backup kept, new revision
    json::Value patch = J(std::string("{\"render_size\":\"") + (oldSize == "2304" ? "2560" : "2304") + "\"}");
    err = {}; r = svc::saveConfig(game, patch, rev, err);
    CHECK(err.code.empty()); if (!err.code.empty()) printf("  save error: %s\n", err.message.c_str());
    std::string after = get(svc::iniPath(game));
    ini::Section a = ini::read(after), b = ini::read(before);
    int diffs = 0; for (auto &k : b.order) if (a.keys[k][0].value != b.keys[k][0].value) ++diffs;
    CHECK(diffs == 1);
    CHECK(after.size() == before.size());
    // a stale revision (external edit) is rejected and nothing is written
    err = {}; svc::saveConfig(game, J("{\"render_size\":\"2048\"}"), rev, err);
    CHECK(err.code == "changed");
    CHECK(get(svc::iniPath(game)) == after);
    // duplicates are rejected
    put(svc::iniPath(game), "[gotvr]\r\nxr=4\r\nxr=2\r\n");
    std::string drev = win::sha256(get(svc::iniPath(game)));
    err = {}; svc::saveConfig(game, J("{\"xr\":\"1\"}"), drev, err);
    CHECK(err.code == "duplicate");
    CHECK(get(svc::iniPath(game)) == "[gotvr]\r\nxr=4\r\nxr=2\r\n");
    // invalid value rejected
    err = {}; svc::saveConfig(game, J("{\"vr_afw\":\"1\\r\\nxr=9\"}"), drev, err);
    CHECK(err.code == "invalid");

    // 6 inspect finds the saved folder with the mod installed
    json::Value in = J(svc::inspect());
    const json::Value *inst = in.get("installation");
    CHECK(inst && inst->type == json::Value::Object && inst->boolean("modInstalled"));
    CHECK(in.get("payload") && in.get("payload")->boolean("complete"));

    // 7 a test build of the mod in the game folder: every settings file is the one in GoTVR-vr-test, the folder that build reads
    {   CHECK(inst && inst->str("profile") == "GoTVR" && !inst->boolean("testBuild"));
        CHECK(inifiles::path(game, *inifiles::find("gotvr")) == win::join(game, L"GoTVR\\gotvr.ini"));
        CHECK(inifiles::path(game, *inifiles::find("ofxr")) == win::join(game, L"GoTVR\\OFXR\\ofxr_bridge.ini"));
        CHECK(inifiles::path(game, *inifiles::find("cheeky")) == win::join(game, L"CheekyFoveatedDLSS\\CheekyFoveatedDLSS.ini"));
        const std::string releaseIni = "[gotvr]\r\nvr_frame_generation=0\r\n", testIni = "[gotvr]\r\nvr_frame_generation=2\r\n";
        put(win::join(game, L"GoTVR\\gotvr.ini"), releaseIni);
        put(win::join(game, L"GoTVR-vr-test\\gotvr.ini"), testIni);
        put(win::join(game, L"GoTVR-vr-test\\GoTVRHost.exe"), "host test");
        put(win::join(game, L"GoTVR\\OFXR\\XR_APILAYER_XRFrameBridge_diagnostic.dll"), "layer");
        put(win::join(game, L"GoTVR\\OFXR\\ofxr_bridge.ini"), "[ofxr]\r\ntriple_frame_gen=0\r\n");
        put(win::join(game, L"GoTVR\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini"), "[ofxr]\r\ntriple_frame_gen=0\r\n");
        put(win::join(game, L"GoTVR-vr-test\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini"), "[ofxr]\r\ntriple_frame_gen=0\r\n[route.dlssg]\r\ntriple_frame_gen=0\r\n");
        // the test profile's manifest names the layer DLL in GoTVR\OFXR by its full path, with forward or back slashes
        std::string lib = win::utf8(win::join(game, L"GoTVR\\OFXR\\XR_APILAYER_XRFrameBridge_diagnostic.dll")), esc;
        for (char c : lib) { if (c == '\\') esc += "\\\\"; else esc += c; }
        put(win::join(game, L"GoTVR-vr-test\\OFXR\\XR_APILAYER_OFXRBridge.json"), "{\"file_format_version\":\"1.0.0\",\"api_layer\":{\"name\":\"XR_APILAYER_OFXRBridge\",\"library_path\":\"" + esc + "\"}}");
        static const wchar_t marker[] = L"%.*ls\\GoTVR-vr-test";
        std::string dll = "MZ test build "; dll.append((const char *)marker, sizeof marker); dll += " tail";
        CHECK(prof::carriesTestFolder(dll) && !prof::carriesTestFolder("MZ GoTVR-vr-test in plain bytes is not the mod's folder name"));
        put(win::join(game, L"xinput1_4.dll"), dll);
        CHECK(prof::isTest(game) && prof::name(game) == L"GoTVR-vr-test");
        CHECK(svc::modDir(game) == win::join(game, L"GoTVR-vr-test") && svc::modInstalled(game));
        CHECK(inifiles::path(game, *inifiles::find("gotvr")) == win::join(game, L"GoTVR-vr-test\\gotvr.ini"));
        CHECK(inifiles::path(game, *inifiles::find("ofxr-host")) == win::join(game, L"GoTVR-vr-test\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini"));
        CHECK(inifiles::path(game, *inifiles::find("ofxr-profile")) == win::join(game, L"GoTVR-vr-test\\OFXR\\profiles\\ofxr-bridge.ini"));
        CHECK(inifiles::path(game, *inifiles::find("ofxr")) == win::join(game, L"GoTVR\\OFXR\\ofxr_bridge.ini"));   // beside the layer DLL the manifest names
        // a save lands in the test profile and leaves the release profile's file alone
        std::string e2, code; json::Value f = J(inifiles::read(game, "ofxr-host", e2));
        CHECK(f.boolean("exists") && f.str("path") == win::utf8(win::join(game, L"GoTVR-vr-test\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini")));
        inifiles::save(game, "ofxr-host", J("[{\"section\":\"ofxr\",\"key\":\"triple_frame_gen\",\"value\":\"1\"},{\"section\":\"route.dlssg\",\"key\":\"triple_frame_gen\",\"value\":\"1\"}]"), f.str("revision"), e2, code);
        CHECK(code.empty()); if (!code.empty()) printf("  profile save error: %s\n", e2.c_str());
        CHECK(get(win::join(game, L"GoTVR-vr-test\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini")) == "[ofxr]\r\ntriple_frame_gen=1\r\n[route.dlssg]\r\ntriple_frame_gen=1\r\n");
        CHECK(get(win::join(game, L"GoTVR\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini")) == "[ofxr]\r\ntriple_frame_gen=0\r\n");
        CHECK(get(svc::iniPath(game)) == testIni);
        json::Value in2 = J(svc::inspect()); const json::Value *i2 = in2.get("installation");
        CHECK(i2 && i2->str("profile") == "GoTVR-vr-test" && i2->boolean("testBuild") && i2->boolean("modInstalled") && !i2->boolean("matchesPackage"));
        // a manifest that names a DLL outside the game folder is not followed
        put(win::join(game, L"GoTVR-vr-test\\OFXR\\XR_APILAYER_OFXRBridge.json"), "{\"api_layer\":{\"library_path\":\"C:\\\\Windows\\\\System32\\\\x.dll\"}}");
        CHECK(inifiles::path(game, *inifiles::find("ofxr")) == win::join(game, L"GoTVR\\OFXR\\ofxr_bridge.ini"));
        // installing the launcher's release build over it: back to GoTVR, whose gotvr.ini is kept
        err = {}; svc::install(game, err); CHECK(err.code.empty());
        CHECK(!prof::isTest(game) && get(svc::iniPath(game)) == releaseIni && get(win::join(game, L"GoTVR-vr-test\\gotvr.ini")) == testIni);
        }

    // SteamVR is started before the game only when it is GoTVR's chosen runtime and its server is not running
    CHECK(rt::steamvrNeeded("steamvr", false) && !rt::steamvrNeeded("steamvr", true) && !rt::steamvrNeeded("auto", false) && !rt::steamvrNeeded("virtualdesktop", false) && !rt::steamvrNeeded("", false));

    printf(fails ? "%d FAILED\n" : "all service tests passed\n", fails);
    return fails != 0;
}
