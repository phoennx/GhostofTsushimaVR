// The combined patch as a whole: the owner's defaults, the independent fixes, and what must not have changed or come along.
// It drives the real headers (wrist HUD, launcher save, reins, bow, blowgun, overlays) with real files in a new temp folder. No game, no headset.
// Code that only builds inside the game DLL (the pad poll, the game tick) is read as text from the source folder: the first argument, or the current one.
#include "../launcher/src/inifiles.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <openxr/openxr.h>
#include "../mod/src/gotvr_shared.h"
#include "../mod/src/ammo.h"
#include "../mod/src/blow.h"
#include "../mod/src/bow.h"
#include "../mod/src/bowprop.h"
#include "../mod/src/ride_grip_reins.h"
#include "../mod/src/vr_display_v2.h"
using u32 = uint32_t; using u64 = uint64_t;
static GvShared storage{}, *S = &storage;
struct Chain {};
static void logf(const char *, ...) {}
#include "../mod/src/xrwrist.h"

static int failed = 0, checks = 0;
static void expect(bool ok, const char *what, const std::string &more, int line) { checks++; if (!ok) { failed++; std::printf("FAIL line %d: %s %s\n", line, what, more.c_str()); } }
#define CHECK(x) expect((x), #x, "", __LINE__)
#define CHECK_FOR(x, who) expect((x), #x, (who), __LINE__)

// ---- a folder of our own ----
struct TempFolder {
    std::wstring path; std::vector<std::wstring> made;
    TempFolder() { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); path = std::wstring(t) + L"gotvr_review_regression_" + std::to_wstring(GetCurrentProcessId()); CHECK(CreateDirectoryW(path.c_str(), nullptr) != 0); }
    ~TempFolder() { sweep(path); }
    static void sweep(const std::wstring &dir) { WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &f); if (h != INVALID_HANDLE_VALUE) { do { const std::wstring n = f.cFileName; if (n == L"." || n == L"..") continue;
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) sweep(dir + L"\\" + n); else DeleteFileW((dir + L"\\" + n).c_str()); } while (FindNextFileW(h, &f)); FindClose(h); } RemoveDirectoryW(dir.c_str()); }
};
static void put(const std::wstring &p, const std::string &text) { FILE *f = _wfopen(p.c_str(), L"wb"); CHECK(f != nullptr); if (f) { std::fwrite(text.data(), 1, text.size(), f); std::fclose(f); } }
static std::string get(const std::wstring &p) { std::string t; win::readFile(p, t); return t; }
static std::string root = ".";
static std::string source(const char *rel) { std::string t; if (FILE *f = std::fopen((root + "/" + rel).c_str(), "rb")) { char b[65536]; size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) t.append(b, n); std::fclose(f); }
    std::string o; o.reserve(t.size()); for (char c : t) if (c != '\r') o += c; CHECK_FOR(!o.empty(), rel); return o; }
static size_t count(const std::string &t, const std::string &w) { size_t n = 0; for (size_t p = t.find(w); p != std::string::npos; p = t.find(w, p + w.size())) n++; return n; }

// ---- the owner's defaults, read from real files by the runtime's own functions ----
static void defaults(const std::wstring &dir) {
    const std::wstring ini = dir + L"\\gotvr.ini"; const auto read = [&](const wchar_t *k, int fallback) { return (int)GetPrivateProfileIntW(L"gotvr", k, fallback, ini.c_str()); };
    // Retired switches, even explicitly set to zero, must not disable the new handling or switch on an overlay.
    for (const char *text : {"", "[gotvr]\r\nxr=4\r\n", "[gotvr]\r\nride_grip_reins=0\r\nride_charge_gesture=0\r\nbow_vr_handling=0\r\nbow_zero_by_draw=0\r\nbow_vr_audio=0\r\n",
                             "[gotvr]\r\nride_grip_reins=1\r\nride_charge_gesture=1\r\nbow_vr_handling=1\r\nbow_zero_by_draw=1\r\nbow_vr_audio=1\r\n"}) {
        DeleteFileW(ini.c_str()); if (*text) put(ini, text);
        const bow::Cfg c; CHECK(c.vrHandling && c.guarded() && !c.fatigue);
        CHECK(!display_v2::readSettings(read).any());
        CHECK_FOR(*text ? get(ini) == text : !win::isFile(ini), "the settings file is never written"); }
    DeleteFileW(ini.c_str()); { const auto s = display_v2::readSettings(read); CHECK(!s.any() && !s.drop && s.sightSize == 100 && s.sightOpacity == 90 && s.rangedDelayMs == 250 && s.rangedOpacity == 80); }
    put(ini, "[gotvr]\r\nhud_katana_v2=1\r\nhud_ranged_v2=1\r\nhud_sight_v2=1\r\nhud_sight_drop=1\r\nhud_sight_size=999\r\nhud_sight_opacity=1\r\nhud_ranged_delay_ms=9999\r\nhud_ranged_opacity=1\r\n");
    { const auto s = display_v2::readSettings(read); CHECK(s.katana && s.ranged && s.sight && s.drop && s.sightSize == 200 && s.sightOpacity == 15 && s.rangedDelayMs == 2000 && s.rangedOpacity == 10); }
    // The wrist HUD keeps its shipped defaults, and what it writes into an empty file has none of the new settings in it.
    DeleteFileW(ini.c_str()); put(ini, "[gotvr]\r\n"); wrist::load(dir.c_str());
    CHECK(wrist::on && wrist::cut && wrist::glanceOn && !wrist::panelAtHead && wrist::mode == 1 && wrist::lockTop && wrist::fromAim == 2);
    CHECK(wrist::widthM == 0.10f && wrist::outM == 0.045f && wrist::sideM == 0.07f && wrist::wristM == 0.10f && wrist::gcfg.faceDeg == 70 && wrist::gcfg.viewDeg == 40 && wrist::gcfg.maxM == 0.80f && wrist::gcfg.low == 0.30f);
    const std::string wrote = get(ini); for (const char *k : {"ride_", "hud_menu_mips", "hud_katana_v2", "hud_ranged", "hud_sight", "bow_"}) CHECK_FOR(wrote.find(k) == std::string::npos, k);
    // Only a current, manually drawn arrow uses the adjusted zero.
    CHECK(bow::zeroForDraw(25.f, .5f, true) == 14.f && bow::zeroForDraw(25.f, 1.f, true) == 25.f);
    for (float d : {0.0f, 0.4f, 1.0f}) CHECK(bow::zeroForDraw(25.0f, d, false) == 25.0f); }

// ---- the wrist HUD: one failed health read, and the in-use flag ----
static XrPosef head{};
static void look() { wrist::decide(head, true, 1920, 1080); }
static void change(float hp, u32 bits) { gvWriteBegin(&S->vitSeq); S->vitHp = hp; S->vitHpMax = 100; S->vitOk = 1; S->vitChanged = bits; S->vitChangedSeq = S->vitChangedSeq + 1; gvWriteEnd(&S->vitSeq); }
struct Writing { Writing() { InterlockedIncrement(&S->vitSeq); } ~Writing() { InterlockedIncrement(&S->vitSeq); } };   // the game is in the middle of a write: every read fails
static void wristHud() {
    storage = GvShared{}; wrist::shownNow = false; wrist::glance = {}; wrist::lastChg = 0; head.orientation.w = 1; head.position.y = 1.7f;
    S->inActive = 1; S->hand[0].poseValid = 1; S->hand[0].grip.q[3] = 1; S->hand[0].grip.p[0] = -.2f; S->hand[0].grip.p[1] = 1.0f; S->hand[0].grip.p[2] = .4f;   // the arm hangs behind the view: nothing but a change shows the panel
    change(80, 0); look(); look(); CHECK(!wrist::shownNow && !S->wristHostOn);
    change(70, vit::CHit); { Writing w; look(); CHECK(!wrist::shownNow); look(); CHECK(!wrist::shownNow); }             // the change hidden by the failed reads ...
    look(); CHECK(wrist::shownNow && S->wristHostOn == 1);                                                              // ... shows on the next good one,
    wrist::glance.force = 0; look(); CHECK(!wrist::shownNow); { Writing w; look(); CHECK(!wrist::shownNow); } look(); CHECK(!wrist::shownNow);   // once: a failed read later does not bring it back
    change(20, 0); look(); CHECK(wrist::shownNow); { Writing w; look(); CHECK(wrist::shownNow); look(); CHECK(wrist::shownNow); }   // low health stays on through failed reads
    gvWriteBegin(&S->vitSeq); S->vitOk = 0; gvWriteEnd(&S->vitSeq); look(); CHECK(!wrist::shownNow); change(20, 0); look(); CHECK(wrist::shownNow);   // no health from the game: as before
    const auto shown = [] { look(); return wrist::shownNow && S->wristHostOn == 1; };
    CHECK(shown()); wrist::decide(head, false, 1920, 1080); CHECK(!wrist::shownNow && !S->wristHostOn);                  // each early end clears the flag, and the panel comes back
    CHECK(shown()); wrist::decide(head, true, 0, 1080); CHECK(!S->wristHostOn);
    CHECK(shown()); S->hand[0].poseValid = 0; look(); CHECK(!wrist::shownNow && !S->wristHostOn); S->hand[0].poseValid = 1;
    CHECK(shown()); S->inActive = 0; look(); CHECK(!S->wristHostOn); S->inActive = 1;
    CHECK(shown()); wrist::on = false; look(); CHECK(!S->wristHostOn); wrist::on = true;
    CHECK(shown()); const float w = wrist::rect[2]; wrist::rect[2] = .001f; look(); CHECK(!wrist::shownNow && !wrist::cutNow && !S->wristHostOn); wrist::rect[2] = w; CHECK(shown() && wrist::cutNow);
    S = nullptr; wrist::decide(head, false, 1920, 1080); CHECK(!wrist::shownNow); S = &storage; }                        // no game yet

// ---- the launcher's save ----
static void launcherSave(const std::wstring &dir) {
    const std::wstring game = dir + L"\\game", mod = prof::dir(game), ini = mod + L"\\gotvr.ini"; CHECK(win::makeDirs(mod));
    const std::string was = "; mine\r\n[gotvr]\r\nxr=4\r\nride_grip_reins=1\r\n"; put(ini, was);
    json::Value ch; CHECK(json::parse("[{\"section\":\"gotvr\",\"key\":\"ride_grip_reins\",\"value\":\"0\"}]", ch)); std::string err, code;
    if (win::processRunning(L"GhostOfTsushima.exe") || win::processRunning(L"GoTVRHost.exe")) { inifiles::save(game, "gotvr", ch, win::sha256(was), err, code); CHECK(code == "running" && get(ini) == was); }
    else { const std::string out = inifiles::save(game, "gotvr", ch, win::sha256(was), err, code); CHECK_FOR(!out.empty() && code.empty(), err); CHECK(get(ini) == "; mine\r\n[gotvr]\r\nxr=4\r\nride_grip_reins=0\r\n");
        err.clear(); inifiles::save(game, "gotvr", ch, win::sha256(was), err, code); CHECK(code == "changed"); }
    // The read-back found something else: put the copy back, and say what really happened.
    const std::wstring copy = ini + L".launcher-test.bak"; put(copy, was); put(ini, "damaged");
    std::string say = inifiles::undoSave(copy, ini, was); CHECK(get(ini) == was); CHECK_FOR(say.find("was restored") != std::string::npos && say.find("could not") == std::string::npos, say);
    const auto honest = [&](const char *when) { CHECK_FOR(say.find("restored") == std::string::npos && say.find("could not be put back") != std::string::npos && say.find(win::utf8(copy)) != std::string::npos, std::string(when) + ": " + say); };
    put(ini, "damaged"); HANDLE lock = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); CHECK(lock != INVALID_HANDLE_VALUE);
    say = inifiles::undoSave(copy, ini, was); honest("another program holds the file"); CHECK(get(ini) == "damaged"); CloseHandle(lock);
    put(copy, "damaged too"); say = inifiles::undoSave(copy, ini, was); honest("the copy is damaged");
    DeleteFileW(copy.c_str()); say = inifiles::undoSave(copy, ini, was); honest("the copy is gone"); }

// ---- a load: the owner left the post-load weapon change out (note c823742d4aba494c), so it is the shipped .282 behaviour, no more and no less ----
static void loading() {
    int a = 1, b = 2; blow::LoadBow lb; int sent = 0;
    for (u64 t = 0; t < 20000; t += 50) sent += lb.step(&a, true, t, 4000); CHECK(sent == 1);                             // once per hero, after four seconds of play
    lb.step(nullptr, false, 21000, 4000); for (u64 t = 24000; t < 34000; t += 50) sent += lb.step(&a, true, t, 4000); CHECK(sent == 1);   // the same hero after a gap: nothing new is sent
    for (u64 t = 34000; t < 44000; t += 50) sent += lb.step(&b, true, t, 4000); CHECK(sent == 2 && blow::selfTestLoadBow());
    const std::string game = source("mod/src/gotvr.cpp"), pad = source("mod/src/vrinput.h"), tube = source("mod/src/blow.h");
    CHECK(count(game, "static blow::LoadBow lb; if (vrin::loadBowCfg && lb.step(h, shade::gameplayNow(), now, 4000)) { if (vrin::loadBowCfg == 1) vrin::loadBowAt = now; else vrin::loadBowLazy = 1; vrin::blowSel.bowSwitch(now); vrin::blowgunOn = 0;\n") == 1);
    CHECK(count(game, "blow::LoadBow lb;") == 1 && count(game, "vrin::blowSel.") == 1 && count(game, "vrin::blowgunOn = ") == 1);
    CHECK(count(pad, "if(out.completed)rangedLoadPending=false;\n") == 1 && count(pad, "if(loadBowLazy.exchange(0)){rangedLoadPending=true;gwGameSel=-1;rangedRestore.stop(rangedChannel);}\n") == 1);
    CHECK(count(pad, "flt(\"bow_select_on_load\", 2.0f, 0.0f, 2.0f)") == 1);
    for (const char *no : {"loadSettled", "loadForgetAmmo", "rangedChosenAt", "loadChoice", "blowKeepLoad", "seenAt"}) CHECK_FOR(!count(game, std::string("vrin::") + no) && !count(pad, no) && !count(tube, no), no); }

// ---- the shots and buttons that stay fixed whatever is loaded ----
static void aiming() {
    const std::string pad = source("mod/src/vrinput.h"), game = source("mod/src/gotvr.cpp");
    const size_t dart = pad.find("if (blo.fire) { nBlowShots++; dartL.shot(now);"), full = pad.find("bowShotDraw = 1.0f;", dart), at = pad.find("bowShotAt = now; }", dart);
    CHECK(dart != std::string::npos && full != std::string::npos && full < at && count(pad.substr(dart, at - dart), "\n") == 0);   // a dart sets its own full power, before the shot is announced
    CHECK(count(pad, "if(!inhibit && now<bowArrowUntil && g.bLeftTrigger>=128)g.wButtons|=(WORD)bowArrowDir;") == 1);              // the ammo button and Concentration only while the game is really aiming
    CHECK(count(pad, "if(bowConcTap.step(now,g.bLeftTrigger>=128,!inhibit && !gameBowGone,bowTapR3Until))g.wButtons|=XB_R3;") == 1);
    // Both measurements must be local to this wrist before seating a free
    // arrow. Include the physical boundary in scaled model units.
    CHECK(count(game, "bowprop::nearFist(centre,Hv,modelUnitsPerCm) && bowprop::nearFist(gap,Hv,modelUnitsPerCm)") == 1);
    for(float unit : {.01f,.5f,1.f,2.f}) {
        bowprop::A wrist{};
        wrist.t[1]=42.f*unit;
        float p[3]={15.9f*unit,wrist.t[1],0};
        CHECK(bowprop::nearFist(p,wrist,unit));
        for(float d : {16.f,19.9f,20.f,100.f}) {
            p[0]=d*unit;
            CHECK(!bowprop::nearFist(p,wrist,unit));
        }
    }
}

// ---- the reins and the gallop motion where the launcher, the pad poll and the game meet ----
static void riding() {
    const std::string game = source("mod/src/gotvr.cpp"), pad = source("mod/src/vrinput.h"), catalog = source("launcher/ui/catalog.js"), app = source("launcher/ui/app.js");
    const std::string cfg = pad + game + source("mod/src/ride_grip_reins.h") + source("mod/src/bow.h") + source("mod/src/hud_ranged_v2.h");
    for (const char *key : {"bow_vr_handling", "bow_zero_by_draw", "bow_vr_audio", "ride_grip_reins", "ride_charge_gesture"}) {
        CHECK_FOR(!count(cfg, std::string("\"") + key + "\"") && !count(catalog, key) && !count(app, key), key);
    }
    CHECK(!count(pad,"bowCfg.vrHandling =") && !count(cfg, "bowZeroByDraw"));
    CHECK(count(game, "bow::zeroForDraw(g_bowZeroM, vrin::bowShotDraw.load(), bow::ownDrawShot(") == 1);
    CHECK(count(cfg, "bow::zeroForDraw(g_bowZeroM,draw,!tube)") == 1);
    CHECK(count(pad, "ri.gesture=true;") == 1 && count(pad, "cfg.reinHand[h] = !bound[h];") == 1);
    CHECK(count(pad, "cfg.reinGrip = cfg.reinHand[0] || cfg.reinHand[1];") == 1);
    for (const char *key : {"hud_menu_mips"}) { const size_t at = catalog.find(std::string("G('") + key + "'"); CHECK_FOR(at != std::string::npos && catalog.substr(at, 260).find("fallback: '1'") != std::string::npos, key); CHECK_FOR(app.find(std::string("def.id==='") + key + "'") != std::string::npos, key); }
    CHECK(source("mod/src/hud_menu_mips.h").find("L\"hud_menu_mips\",1,ini)") != std::string::npos);
    // LB from the motion is given after the block that clears LB while the left controller is not tracked, and only that block may ask for it with the grip.
    const size_t rein = pad.find("const auto ro=rideReins.step(ri);"), block = pad.find("    if (ridingNow) {\n        // Use the bow's exact calibrated reach"), ask = pad.find("    if (reinCharge) g.wButtons|=XB_LB;");
    CHECK(rein != std::string::npos && rein < block && block < ask && ask != std::string::npos && ask < pad.find("finishActionStick(g,now,earlyRight);", ask));
    CHECK(count(pad, "reinCharge=ro.charge;") == 1 && count(pad, "if (ro.ownsGrip) horseCharge={};") == 1);
    CHECK(count(game, "rp & (side ? ride_reins::RightHolds : 1)") == 1 && count(game, "rp & (h ? ride_reins::RightHolds : 1)") == 1);   // a fist for each hand that holds them
    // What the launcher describes is what is recognised: two pumps of the held reins and then on for as long as it goes on; one slap is not it.
    const size_t help = catalog.find("['Gallop motion to charge'"); CHECK(help != std::string::npos); const std::string row = help == std::string::npos ? "" : catalog.substr(help, 310);
    CHECK(row.find("Two pumps start the charge. Keep pumping to keep charging") != std::string::npos && row.find("Gripping alone does not charge") != std::string::npos);
    const float right[3] = {1, 0, 0}; const auto y = [](float t, int pumps) { return 1.2f - (t < .1f || t > .1f + .5f * (float)pumps ? 0.f : .1f * (1.f - std::cos(12.566f * (t - .1f)))); };
    for (int pumps = 0; pumps < 5; pumps++) { ride_reins::Pump m; bool ready = false; for (int i = 0; i < 300; i++) { const float p[3] = {.1f, y((float)i * .011f, pumps), -.3f}; m.step(p, 1 + i * 11000000ll, 1, 1.7f, right); ready |= m.ready(); } CHECK(ready == (pumps >= 2)); }
    { ride_reins::Pump m; bool ready = false; for (int i = 0; i < 200; i++) { const float t = (float)i * .011f, p[3] = {.1f, 1.2f - (t < .05f ? 0.f : t < .14f ? 2.6f * (t - .05f) : .234f), -.3f}; m.step(p, 1 + i * 11000000ll, 1, 1.7f, right); ready |= m.ready(); } CHECK(!ready); }
    // The grip that takes the reins is reserved. A single slap does not ask for a charge.
    CHECK(count(pad, "if (ro.started) {") == 1 && count(pad, "bow::yawBasis(head.q,ri.side,ahead);") == 1 && !count(pad, "ro.slapped") && !count(pad, "FreeSlapMs")); }

// ---- the HUD panel's turn: only its own step has the finer clock ----
static void hudTurn() {
    const std::string game = source("mod/src/gotvr.cpp"); const size_t from = game.find("static void follow(bool entered) {"), to = game.find("static void placeWorld(const GvPose &head)", from); CHECK(from != std::string::npos && to != std::string::npos); if (to == std::string::npos) return;
    const std::string f = game.substr(from, to - from); CHECK(count(f, "wFineClock ? fmaxf(0.0f, (float)(fine - wLastS)) : (float)(now - wLastMs) * 0.001f, 0.1f)") == 1);
    CHECK(count(f, "now - wAwaySince > 500") == 1 && count(f, "g_ui.followSpeed / 57.29578f * dt") == 1 && count(f, "g_ui.followDeg / 57.29578f") == 1 && count(f, "if(!++wPanelSerial)++wPanelSerial;") == 1);
    CHECK(count(game, "(wFineClock = fineSeconds)") == 1 && count(game, "static double (*wFineClock)() = nullptr;") == 1); }

// ---- the optional ammo panel in the host's frame: one answer for reading the HUD image, and views that follow its images ----
static void ammoPanelWiring() {
    const std::string host = source("mod/src/host.cpp"), over = source("mod/src/xrdisplay_v2.h");
    const size_t region = host.find("hudRegion=afw_hud::hiddenRegion("), last = host.find("hud_menu_mips::record(c,uiIdx"), read = host.find("    const bool rawHudRead=uiAcq && (!afwUi.fence || hudRegion.draw || wrAcq);\n"),
        begin = host.find("    display_hud::begin(ovNow,useGame && gameFresh && !presentationHold && uiSc.sc,rawHudRead,uiPick.tex,uiPick.fence,wuiE,wuiN);\n"), record = host.find("    display_hud::record(c,rawHudRead,"), queued = host.find("const bool headsetListQueued=submitCl();");
    for (size_t at : {region, last, read, begin, record, queued}) CHECK(at != std::string::npos);
    CHECK(region < last && last < read && read < begin && begin < record && record < queued);                            // known before the ammo image is acquired, and the same for its draw
    CHECK(count(host, "display_hud::begin(") == 1 && count(host, "display_hud::record(") == 1 && count(host, "display_hud::finish(headsetListQueued,ovNow);") == 1);
    CHECK(host.find("if(mirrorDraw || (uiAcq && (hudRegion.draw || wrAcq)))afwHudReaders.submitted(afwUi,ownVal[ring]);") != std::string::npos);   // the lease covers every frame that answer allows in AFW
    // Every place that releases the game's HUD images for good forgets the views of them, whatever generation comes next.
    CHECK(count(host, "key::srvGen = -1; ++uiTexSerial;") == 2 && count(host, "++uiTexSerial") == 2 && count(host, "key::srvGen = -1") == 2);
    CHECK(count(over, "if(ammoHeapSerial!=uiTexSerial) {") == 1 && count(over, "ammoHeapSerial=uiTexSerial;") == 1 && !count(over, "uiGenOpen"));
    // Spatial bow audio is always attempted with the required VR audio hooks.
    const std::string game = source("mod/src/gotvr.cpp"); CHECK(count(game, "bowSoundOn = !g_playFlat && pReg && pAct && pVol && aud::setPos;") == 1 && count(game, "logf(\"BOW SOUND: %s:") == 1 && !count(game, "bowSoundAsked"));
    const size_t pos = game.find("aud::setPos = (aud::FnSetPos)GetProcAddress("); CHECK(pos != std::string::npos && pos < game.find("ksnd::init(ini);")); }

// ---- what must not have moved, and what must not have come along ----
static void boundaries() {
    static_assert(GV_VERSION == 56u && sizeof(GvShared) == 17784 && offsetof(GvSharedBlock, display) == sizeof(GvShared), "the shared block is as shipped, the overlays' data follow it");
    CHECK(sizeof(GvDisplayTail) == 16 + sizeof(GvDisplayImage) * GV_DISPLAY_IMAGES + sizeof(GvDisplayStatus) + (8 - sizeof(GvDisplayStatus) % 8) % 8);
    const char *const files[] = {"mod/src/gotvr.cpp", "mod/src/host.cpp", "mod/src/vrinput.h", "mod/src/bow.h", "mod/src/blow.h", "mod/src/bowprop.h", "mod/src/nhero.h", "mod/src/xrwrist.h", "mod/src/rein_follow.h", "mod/src/ride_grip_reins.h",
        "mod/src/ranged_slot.h", "mod/src/hud_menu_mips.h", "mod/src/hud_ranged_v2.h", "mod/src/vr_display_v2.h", "mod/src/xrdisplay_v2.h", "mod/src/bow_vr_audio.h", "mod/src/gotvr_shared.h", "launcher/src/inifiles.h",
        "launcher/ui/app.js", "launcher/ui/catalog.js", "launcher/ui/launcher.css"};
    for (const char *file : files) { const std::string t = source(file);
        for (const char *mark : {"\n<<<<<<<", "\n>>>>>>>", "\n=======\n", "\n|||||||"}) CHECK_FOR(t.find(mark) == std::string::npos, file);
        // the systems the owner left out: smooth follow, removed cutscene bars, hand steadying, the stance wheel, live saving, ranged input
        for (const char *no : {"hud_smooth_follow", "cutscene_bars_remove", "letterbox::remove(", "g_lbRemove", "handStabilize", "HandPoseFilter", "hand_stabil", "selFeatOn", "bladeSelOpen", "allowLiveHudSave", "liveKey", "blowgun_keep_on_load"}) CHECK_FOR(t.find(no) == std::string::npos, std::string(file) + ": " + no); }
    // The reins are never asked about by what steers the horse: the stick, its heading and the horse's own turn.
    const std::string pad = source("mod/src/vrinput.h");
    const size_t a = pad.find("    bool reinCharge=false;"), b = pad.find("    if (ridingNow) {\n        // Use the bow's exact calibrated reach"); CHECK(a != std::string::npos && b != std::string::npos && a < b); if (b == std::string::npos || a >= b) return;
    const std::string mine = pad.substr(a, b - a); for (const char *no : {"sThumb", "moveYaw", "holdAdd", "rideDir", "moveDir", "stick"}) CHECK_FOR(mine.find(no) == std::string::npos, no); }

int main(int argc, char **argv) {
    if (argc > 1) root = argv[1];
    { TempFolder tmp; defaults(tmp.path); wristHud(); launcherSave(tmp.path); }
    loading(); aiming(); riding(); hudTurn(); ammoPanelWiring(); boundaries();
    std::printf("%s regression: %d checks, %d failed (defaults, wrist HUD, launcher restore, load as shipped, dart power and aim buttons, reins and gallop wiring, HUD turn clock, shared block, skipped systems)\n", failed ? "FAIL" : "PASS", checks, failed);
    return failed ? 1 : 0; }
