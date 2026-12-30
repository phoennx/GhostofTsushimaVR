// GoTVR 0.18.0 VR controllers - the game side (included by gotvr.cpp).
// Playbook ch03 / INPUT-001 / XR-002 / HAND-004: GoTVRHost transports one CANONICAL controller per hand (any headset's
// controllers, bound in xrinput.h); this file alone gives those controls a meaning in Ghost of Tsushima, through the game's
// own funnel: the mod IS xinput1_4.dll, so a virtual Xbox pad (user 0) carries every action and the game's own controls,
// prompts and remapping stay valid. Rumble comes back through XInputSetState. Everything the player can bind lives in
// [controls] of gotvr.ini as "control = output", outputs being pad buttons (a b x y lb rb l3 r3 start back up down left
// right lt rt rs_up rs_down rs_left rs_right ls_up ...), several joined by '+', or a VR action (wheel, hud, none).
// Context first: theatre / menus get plain pad semantics; gameplay adds snap turn, the item wheel and head gestures.
#pragma once
#include "item_wheel_selection.h"
#include "chain_prompt.h"
#include "game_layout.h"

#include "movement_policy.h"
#include "input_context.h"
#include "world_ui_pieces.h"
#include "bow.h"
#include "bow_samples.h"
#include "ranged_slot.h"
#include "throw.h"
#include "sheath_own_hip.h"
#include "duel_pouch.h"
#include "menu_gesture.h"
#include "contact_feedback.h"
#include "view_turn.h"
#include "manual_third_person.h"
#include "vive_wand_input.h"
#include "ride_grip_reins.h"
namespace vrin {
static bool manualThird();
static bool springChoiceInput();
static bool haikuChoiceInput();
static bool haikuGazeInput();
static bool canSwitchCamera();
static void switchCamera();
bool trainingCinematic(); // Child native scene owns input, independently of UI presentation.
bool cinematicInput(); // All native cutscenes use prompt controls and suppress VR item actions.
#ifdef GOTVR_ISOLATED_VR_TEST
static std::atomic<int> menuReleaseEnabled{1}; // Match production; session-only A/B may explicitly disable.
#else
static constexpr bool menuReleaseEnabled=true;
#endif
// ---------- outputs ----------
enum : u32 {   // XInput button bits
    XB_UP = 0x1, XB_DOWN = 0x2, XB_LEFT = 0x4, XB_RIGHT = 0x8, XB_START = 0x10, XB_BACK = 0x20, XB_L3 = 0x40, XB_R3 = 0x80,
    XB_LB = 0x100, XB_RB = 0x200, XB_A = 0x1000, XB_B = 0x2000, XB_X = 0x4000, XB_Y = 0x8000 };
enum : u32 { OX_LT = 1u << 16, OX_RT = 1u << 17, OX_RSU = 1u << 18, OX_RSD = 1u << 19, OX_RSL = 1u << 20, OX_RSR = 1u << 21,
             OX_LSU = 1u << 22, OX_LSD = 1u << 23, OX_LSL = 1u << 24, OX_LSR = 1u << 25, OX_WHEEL = 1u << 26, OX_HUD = 1u << 27, OX_RECENTER = 1u << 28, OX_ANIM = 1u << 29, OX_ANIMS = 1u << 30 };
struct Out { u32 m = 0; };
static Out parseOut(const char *s) {
    static const struct { const char *n; u32 m; } k[] = {
        {"a", XB_A}, {"b", XB_B}, {"x", XB_X}, {"y", XB_Y}, {"lb", XB_LB}, {"rb", XB_RB}, {"l3", XB_L3}, {"r3", XB_R3}, {"start", XB_START}, {"menu", XB_START},
        {"back", XB_BACK}, {"view", XB_BACK}, {"up", XB_UP}, {"down", XB_DOWN}, {"left", XB_LEFT}, {"right", XB_RIGHT},
        {"dpad_up", XB_UP}, {"dpad_down", XB_DOWN}, {"dpad_left", XB_LEFT}, {"dpad_right", XB_RIGHT}, {"lt", OX_LT}, {"rt", OX_RT},
        {"rs_up", OX_RSU}, {"rs_down", OX_RSD}, {"rs_left", OX_RSL}, {"rs_right", OX_RSR}, {"ls_up", OX_LSU}, {"ls_down", OX_LSD}, {"ls_left", OX_LSL}, {"ls_right", OX_LSR},
        {"wheel", OX_WHEEL}, {"hud", OX_HUD}, {"recenter", OX_RECENTER}, {"recentre", OX_RECENTER}, {"anim", OX_ANIM}, {"anim_short", OX_ANIMS}, {"none", 0}};
    Out o; char b[128]; strncpy(b, s ? s : "", sizeof b - 1); b[sizeof b - 1] = 0;
    for (char *t = strtok(b, "+ ,"); t; t = strtok(nullptr, "+ ,")) { for (char *c = t; *c; c++) *c = (char)tolower(*c); bool f = false; for (auto &e : k) if (!strcmp(t, e.n)) { o.m |= e.m; f = true; } if (!f) logf("controls: unknown output '%s' (ignored)", t); }
    return o;
}
// ---------- canonical controls ----------
enum Ctl { C_LSTICKCLICK, C_RSTICKCLICK, C_LPRIMARY, C_LSECONDARY, C_LMENU, C_RPRIMARY, C_RSECONDARY, C_RMENU, C_LTRIGGER, C_RTRIGGER, C_LGRIP, C_RGRIP,
           C_GEST_RHEAD, C_GEST_LHEAD, C_N };
static const struct { const char *key, *def, *what; } kCtl[C_N] = {
    {"left_stick_click", "l3", "run"}, {"right_stick_click", "r3", "crouch"},
    {"left_primary", "wheel", "item wheel (Quest X, hold; 0.18.24 owner's scheme)"}, {"left_secondary", "x+anim_short", "quick attack / assassinate (Quest Y)"}, {"left_menu", "start", "menu (the three-line button)"},
    {"right_primary", "a", "jump (Quest A)"}, {"right_secondary", "b", "dodge (Quest B)"}, {"right_menu", "none", "-"},
    {"left_trigger", "back", "Focus while nothing is held (0.18.61 owner; the touchpad press, View on an Xbox pad - held off while the katana is out)"}, {"right_trigger", "rt", "the game's own right trigger (R2: interact / pick up supplies); sheathed + held as you unsheathe = Heavenly Strike (0.19.15; the standoff moved to the left trigger)"},
    {"left_grip", "none", "grab (hands: later)"}, {"right_grip", "none", "grab (0.18.10: unbound - the physical sword comes next)"},
    {"right_hand_at_head_trigger", "dpad_right+rs_up", "guiding wind"}, {"left_hand_at_head_trigger", "hud+dpad_right+rs_up", "HUD in front + the game's objective (touchpad swipe up)"}};
static const int NWHEEL = 8;   // 0.18.7: up to 8 options; four stock options, up to eight custom entries
// 0.19.59 the bow (bow.h): its config, state and the game DLL's say on whether it may be taken (first person, gameplay, the katana sheathed
// and not in hand); the game pad while it is held: the game's aim (left trigger) held, its draw (right trigger) while an arrow is drawn,
// Concentration (R3) / the bow switch (left trigger + D-pad) tapped; VR left trigger, Y and right trigger send nothing else meanwhile
// 0.22.57 throwables (throw.h; docs/THROWABLES_IMPLEMENTATION_BRIEF.md). Phase 1: the kunai - the right hand at the right hip takes one (the
// game's quick-fire ammo switched to the kunai if it is not: the game's own wheel, right trigger held + D-pad left), opening the hand throws it
// (the game's quick-fire, RB, pressed once) or, without a swing, puts it back. The kunai the game then launches is turned onto your throw
// (gotvr.cpp thrk::). The gadget pouch behind your back is in the core but not wired yet (phase 2: no gadget is ever offered).
static thr::Cfg thrCfg; static thr::Sys thrSys; static int thrOn = 1; static float thrFullMps = 7.0f;
static std::atomic<int> payItem{-1}, payAmt{0}, invReadOk{0}, invCnt[ammo::N_ITEMS] = {}; static std::atomic<u64> payAt{0}, paySeq{0}, invAt{0}; static ammo::Learn dartL, arrowL; static std::atomic<int> dartItem{-1}, arrowItem{-1};   /* 0.22.66 ammo.h: the game's payments and the inventory's counts (gotvr.cpp), the items learned */
static std::atomic<int> blowgunOn{0}, gameBlowgun{-1}; static std::atomic<u64> loadBowAt{0}; static std::atomic<int> loadBowLazy{0};   /* 0.22.104 the load's bow switch left to the next raise */ static int loadBowCfg = 1;   /* 0.22.71 bow_select_on_load: the game's switch to the mod's bow sent once after each load */   /* 0.22.65 gameBlowgun: what the GAME has selected (Jin+0x2618 bit 31; -1 unknown) - blowgunOn follows it */ static blow::Sys blowSys; static blow::Sel blowSel; static blow::Cfg blowCfg; static std::atomic<float> thrKFace{2.0f};   /* 0.22.68 throw_kunai_face_cms: the held kunai crawls along its forward so the game turns it there */ static std::atomic<int> stanceOnY{0}; static std::atomic<u64> stanceOnYAt{0}; static bool stanceY() { return stanceOnY.load() && GetTickCount64() - stanceOnYAt.load() < 250; } static std::atomic<int> yQuiet{0}; static std::atomic<u64> yQuietAt{0}, nYQuiet{0}; static bool yQuietOn(int flag, u64 at, u64 now) { return flag && now >= at; }   /* 0.22.226 stance specials off + katana drawn (stg::tick, each katana tick): the left Y sends nothing; explicit state updates own release; a stall must not enable attacks */ static bool quietY() { return yQuietOn(yQuiet.load(), yQuietAt.load(), GetTickCount64()); }   /* 0.22.68 the katana drawn in your hand with stance_button = y: the left Y is the stance specials' button (its usual output held off) */ static std::atomic<int> bowGestCfg{1}, bowGestOk{0}; static std::atomic<u64> bowGestOkAt{0};   /* 0.22.67 the bow gesture: bow_gesture, and allowed now (the game thread) */ static float blowMouthFwdM = 0.09f, blowMouthDownM = 0.07f, blowPieceM = 0.10f; static int blowOnCfg = 1;   // 0.22.65 the blowgun (blow.h): the ranged weapon in hand is the blowgun (X with the bow up toggles it, Y back to a bow)
static int blowWristAuto = 0; static std::atomic<float> blowRollDeg{0.0f}, blowAlongCm{0.0f}, blowUpCm{0.0f}, blowTubeDrawn[3] = {}, blowWristCm{0.0f}, blowHandDeg{0.0f}, blowAutoDeg{0.0f}; static std::atomic<int> blowTubeDrawnOk{0}; static std::atomic<u64> nBlowWristFixed{0}; static std::atomic<int> blowFlip{1}; static std::atomic<u64> nBlowShots{0}, nBlowLetOut{0}, nBlowHandKept{0}; static u64 blowL2DropUntil = 0;   // the blowgun's grip transform (blowgun_grip_*), hotkeys Ctrl+Alt+1-8 (Ctrl+Alt+Y is the foveated-solo diagnostic)
static std::atomic<int> ghostLock{0}; static int ghostChordMs = 250;   // 0.22.64 Ghost Stance: the katana only (no wheel, bow, throwables); the stick chord window
static sheath_own_hip::MovingOffer movingSheath;
static std::atomic<int> thrAllowed{0}, thrKatanaFree{0}, thrRightOnHilt{0}, thrLeftFree{0}; static std::atomic<float> thrBodyOff{0.0f}; static std::atomic<u64> thrBodyOffAt{0};   // 0.22.58 thrLeftFree: the left hand not on the sheath / the hilt
static std::atomic<float> simSt[4] = {0.0f, 0.0f, 0.0f, 0.0f}; static std::atomic<u64> simStUntil{0}; static std::atomic<float> simTrig[2] = {0.0f, 0.0f}; static std::atomic<u64> simTrigUntil{0};   /* 0.22.236 near.txt trig */   // 0.22.165 near.txt stick
// The pad publishes the available grips and one timestamped ownership mask.
// The sword tick decides the competing right grip. The input timestamp
// is the ticket for that single press, independent of pad/pose order.
static std::atomic<int> reinGripOn{0};
static std::atomic<u64> reinHeld{0}, reinReachAt[2] = {}, reinSeenAt{0}, rightWrist{0};
static std::atomic<float> reinCm[2] = {};
static std::atomic<int64_t> rightReinOffer{0};
static float itemBodyOffset(u64 now) {
    const u64 at=thrBodyOffAt.load();
    return at && now>=at && now-at<500 ? thrBodyOff.load() : 0.f;
}
static std::atomic<int> simWgH{-1}; static std::atomic<float> simWgCm{0.0f}, simWgHz{1.0f}; static std::atomic<u64> simWgUntil{0}, simWgT0{0};   // 0.22.114 near.txt wiggle (simulator research)
static std::atomic<int> simSwH{-1}, simSwMs{200}; static std::atomic<u64> simSwT0{0}; static std::atomic<float> simSw[3] = {};   // 0.22.111 near.txt swing (simulator research)
static std::atomic<float> simSqz[2] = {-1.0f, -1.0f}; static std::atomic<int> simXyBtn{0}; static std::atomic<u64> simXyUntil{0};   // 0.22.110 near.txt sqz / xyb (simulator research)
static std::atomic<int> thrHeld[2] = {};   // the kind held in each hand (the katana / sheath logic leaves a busy hand alone)
struct ThrEnemy { float p[3]; int attacking; int id; u32 gen; }; static ThrEnemy thrEn[16]; static int thrEnN = 0; static SRWLOCK thrEnLock = SRWLOCK_INIT; static std::atomic<u64> thrEnAt{0};
static thr::RoomFloor thrFloor; // same snapshot and lock as thrEn, even with no enemies
static std::atomic<int> thrTestStock{-1}; static std::atomic<int> thrInHandBlur{0}; static std::atomic<int> thrDirectMode{0}; static std::atomic<int> thrKStock{-1}; static std::atomic<u64> thrKStockAt{0};   // 0.22.58 throw_kunai_mode (0 game, 1 direct: gotvr.cpp thrk::); 0.22.59 the kunai in stock (inventory item 15; thrk::stock, the game thread)
static std::atomic<int> thrDirectReady{0}; static std::atomic<u64> thrDSeq{0}, thrDAt{0}, thrRbReq{0}; static std::atomic<int> thrDHand{-1}, thrInHand{1}; static std::atomic<int> thrHeldFlip{0}; static std::atomic<float> thrHeldFwdCm{0.0f}, thrWeight{0.3f}, thrRollDeg{0.0f}; static std::atomic<int> thrKFrame{1}, thrNoStreak{0}; static std::atomic<int> thrInHandDraw{1};   // 0.22.60 the throwing hand; the kunai in the hand (throw_kunai_in_hand, throw_kunai_in_hand_fwd_cm)   // 0.22.59 direct: ready (thrk::directTick, the game thread); a direct release (thrk:: launches it); the game thread asks for the quick-fire instead
static std::atomic<u64> thrKAt{0}, thrKSeq{0}; static std::atomic<float> thrKDir[3] = {}, thrKFrom[3] = {}; static std::atomic<float> thrKFactor{1.0f}; static std::atomic<int> thrKTarget{-1}; static std::atomic<u32> thrKTargetGen{0};
static std::atomic<u64> nThrTakes{0}, nThrThrows{0}, nThrAssisted{0}, nThrDrops{0}, nThrSelect{0}, nThrCancel{0};
struct ThrPress { u64 from, until; u32 m; bool kunaiWheel; }; static ThrPress thrPr[8]; static u64 thrRbPendAt = 0, thrRbPendUntil = 0;   // 0.22.80 8 (the ghost weapons' selection + throw)
static void thrPress(u32 m, u64 from, u32 ms, bool kunaiWheel=false) { int k = 0; for (int i = 1; i < 8; i++) if (thrPr[i].until < thrPr[k].until) k = i; thrPr[k] = {from, from + ms, m, kunaiWheel}; }
// 0.22.80 GHOST WEAPONS (docs/GHOST_WEAPONS_THROW_BRIEF.md; research docs/research/ghost-weapons-r0-r1.md): the pouch behind your back gives the ghost
// weapon selected (the five below, unlocked and in stock; X / Y cycle them while one is held). Two classes, as the game has them:
//  - aimed (wind chime, firecracker, black powder bomb): the bow's slot "THROW" - selected at the take with the game's L2 + D-pad left + the face
//    button (L2 held while you hold it: throw_aim_hold), thrown with R2 at your release; the game's AIM_AT_TARGET then gets OUR landing point
//    (gotvr.cpp bowaim::hAim) and its solve lobs the bomb onto it. The mod's bow / blowgun is selected back after (L2 + its D-pad, as on a load)
//  - quick-fire (sticky bomb, smoke bomb): the game's quick-fire selection 0x1CE2D44 written (20 / 19) and RB pressed at your release, the selection
//    put back after; the sticky bomb is steered onto your throw in its first ticks like the kunai (gotvr.cpp thrk::), the smoke bomb lands at your feet
enum { GW_NONE = 0, GW_SMOKE = 1, GW_STICKY = 2, GW_POWDER = 3, GW_CHIME = 4, GW_FIRE = 5, GW_N = 6 };
struct GwInfo { int item, qf; u32 face; bool aimed; const char *name; };
// 0.22.83 the arc's launch speed for the ghost weapon in the pouch: the aimed class its lob (throw_arc_speed_mps), the quick class (sticky / smoke - the same
// projectile class 32, kept speed 25 m/s, steered onto your throw) throw_arc_quick_speed_mps when throw_arc_quick is on, nothing selected / off: 0 = no arc
static float gadgetArcSpeed(int sel, bool aimed, float aimedSp, bool quickArc, float quickSp) { if (sel <= 0) return 0.0f; if (aimed) return aimedSp; return quickArc ? quickSp : 0.0f; }
static bool selfTestArcSpeed() { bool ok = true; ok &= gadgetArcSpeed(0, false, 20, true, 25) == 0.0f; ok &= gadgetArcSpeed(3, true, 20, true, 25) == 20.0f; ok &= gadgetArcSpeed(2, false, 20, true, 25) == 25.0f; ok &= gadgetArcSpeed(1, false, 20, false, 25) == 0.0f; ok &= gadgetArcSpeed(3, true, 20, false, 25) == 20.0f; return ok; }
static const GwInfo gwInfo[GW_N] = {{-1, -1, 0, false, "nothing"}, {16, 19, 0, false, "smoke bomb"}, {17, 20, 0, false, "sticky bomb"}, {13, -1, XB_B, true, "black powder bomb"}, {12, -1, XB_X, true, "wind chime"}, {11, -1, XB_Y, true, "firecracker"}};
static std::atomic<int> invCap[ammo::N_ITEMS] = {};   // the capacities (Jin+0x40D8[item]; 0 = not unlocked), read with invCnt
static int thrQuickHip = 1, qkSel = 0;   /* 0.22.92 the hip's quick selection (thr::QK_KUNAI or a quick gadget's kind) */
static int gwOn = 1, gwSel = 0, gwAimHold = 1, gwQuickArc = 0, gwSelPend = 0; static u64 gwSelBusy = 0; static std::atomic<u64> nGwSelDeferred{0}; static float gwSpeed = 20.0f, gwGravity = 12.6f, gwQuickSpeed = 25.0f; static std::atomic<int> gwSmokeSteer{1}; static std::atomic<int> gwHideWindupMs{0}; static inline const char *fmtSpeed(float v) { static thread_local char b[32]; snprintf(b, sizeof b, ": %.1f m/s", v); return b; }   /* 0.22.116 the gadget drop's measured speed */   /* 0.22.107 throw_hide_windup_ms: the aimed class's THROW gadget hidden from your release till its projectile is aimed (0 = off) */   /* 0.22.83 throw_arc_quick / throw_arc_quick_speed_mps / throw_smoke_steer */ static u32 gwR2LeadMs = 200;
static std::atomic<u64> gwAt{0}, gwSeq{0}; static std::atomic<float> gwLand[3] = {}, gwFrom[3] = {}, gwDir[3] = {}, gwSpeedOut{0.0f}; static std::atomic<int> gwKind{0}, gwTarget{-1}, gwUsedArc{0}, gwThrowHand{-1};   /* 0.22.116 gwThrowHand: the hand of the last ghost weapon throw (GWFLY) */ static std::atomic<u32> gwTargetGen{0};
// Freeze a release until its matching native animation spawns the object.
// A second pouch must not replace an earlier animation's hand or landing point.
struct GwRelease {
    u64 at, seq;
    int kind, hand, target;
    u32 gen;
    float from[3], dir[3], land[3], speed;
    bool assisted;
    bool preview; // a mod arc, including its exact snap point
    bool fresh(u64 now) const { return at && now >= at && now - at < 1500; }
};
static SRWLOCK gwReleaseLock = SRWLOCK_INIT;
static GwRelease gwPending[GW_N]{}; // slot zero is the shared aimed animation
static void rememberThrow(const GwRelease &v) {
    AcquireSRWLockExclusive(&gwReleaseLock);
    gwPending[gwInfo[v.kind].aimed ? 0 : v.kind] = v;
    ReleaseSRWLockExclusive(&gwReleaseLock);
}
static GwRelease pendingThrow(int slot) {
    AcquireSRWLockShared(&gwReleaseLock);
    const auto v = gwPending[slot];
    ReleaseSRWLockShared(&gwReleaseLock);
    return v;
}
static void finishThrow(int slot, u64 seq) {
    AcquireSRWLockExclusive(&gwReleaseLock);
    if (gwPending[slot].seq == seq) gwPending[slot] = {};
    ReleaseSRWLockExclusive(&gwReleaseLock);
}
static std::atomic<int> gwTestKind{0}, gwTestStart{0};
// 0.22.104 (owner: "your aiming GUI never showed - can you just use the game's but only have it appear when my free hand is up and have it land where the
// pointer shows?"): for the aimed ghost weapons the game's own arc (and its landing point) is the aim line - drawn only while your free hand is raised
// (the arc gesture: gwArcUp; hidden otherwise, gotvr.cpp ui::skipGameArc), and a throw made while it shows goes where IT lands (the game's own aim, not
// the mod's landing point). Our dots stay for the quick class (no game arc). throw_arc_game (gotvr.ini [controls], 1; 0 = our dots and our landing point)
static std::atomic<int> gwArcUp{0}; static std::atomic<int> gwGameArcMode{1};   // 0.22.102 research (near.txt "gwaim K"): the game's THROW slot set to ghost weapon K and L2 held until "gwaim 0" (the simulator: the game's own aim arc without a take)
static u64 gwL2Until = 0, gwQfRestoreAt = 0; static int gwQfPrev = -1, gwQfMine = -1; static bool gwThrowSel = false;
// 0.22.99 (owner, headset: "it keeps switching to the bow briefly whenever I let go of throwables - stop this animation"; "stop Jin's body animation
// (crouching, the item moving) from playing when holding the throwables"): the game's THROW slot is no longer put back to the bow after each throw /
// put-back (that was L2 held 450 ms + the bow's D-pad: the bow drawn for a moment). gwGameSel remembers which ghost weapon the slot holds (0 = the bow /
// blowgun); the bow / blowgun is selected back only when you next raise it (rangedRestore checks the hero's actual slot on the game thread).
// L2 is not held while one is in your hand (throw_aim_hold 0 - the simulator showed the THROW gadget stays in the fist without it): only for the
// selection (500 ms at the take, 300 ms on X / Y, none when the slot already holds it) and for the throw itself
static int gwGameSel = 0; static std::atomic<int> gwFreezeView{0};   /* 0.22.101 the view's height / offset held while the game aims a ghost weapon (fp::anchorFrom) */
static std::atomic<u64> nGwBowFix{0}, nGwSelSkipped{0};
// 0.22.111 (owner, simulator 0.22.110 follow-up: "The bomb doesn't seem to land where the arc shows"): a throw made while the GAME's arc showed went the game's
// own way only when it also fell within thr's arc gate - the mod's own (unseen) arc line from your hand's forward. A throw any other way was re-aimed at
// the landing of your swing, nowhere near the arc you were looking at. Now with throw_arc_game on, any throw of an aimed ghost weapon while the game's arc
// shows (your free hand up at the release) goes the game's own way - onto the arc you saw
static inline bool gwGameAimAt(bool usedArc, bool gameArcUp, bool gameArcMode) { return gameArcMode ? (usedArc || gameArcUp) : usedArc; }
// Once the player sees an arc, preserve that aim exactly. For a free
// pouch toss, keep the same release throughout the game's wind-up.
static inline void preparePouch(thr::Out &o, const thr::Cfg &cfg, float gravity, int kind, bool nativeAim) {
    if (!o.threw || o.kind!=thr::GADGET || nativeAim || o.usedArc || o.targetId>=0 ||
        kind< GW_POWDER || kind>=GW_N || !gwInfo[kind].aimed) return;
    thr::pouchLift(o.dir);
    float v[3];
    for(int k=0;k<3;++k) v[k]=o.dir[k]*o.speed;
    thr::landingG(cfg,gravity,o.from,v,o.landing);
}
static bool gwReadingBusy(u64 now);   // 0.22.101 below: the game's ranged weapon reading is the THROW slot's now - not followed
struct GwPlan { int dLeftAt = -1, faceAt = -1, l2Ms = 0; };
static inline GwPlan gwSelPlan(int inSlot, int kind) { GwPlan p; if (kind <= 0 || inSlot == kind) return p;   // already there: nothing pressed
    if (inSlot <= 0) { p.dLeftAt = 120; p.faceAt = 320; p.l2Ms = 500; } else { p.faceAt = 120; p.l2Ms = 300; } return p; }   // the bow in the slot: L2 + D-pad left + its button; another ghost weapon: L2 + its button
static inline u32 bowFixButtons(u64 since, u64 now, u32 dir, bool &rOff, bool &done) { const u64 d = now - since; rOff = d < 450; done = d >= 300; return d >= 150 && d < 300 ? dir : 0u; }
// 0.22.99 (owner: "you need to fully cut out the HUD when I'm throwing something"): the HUD panel, its world-space pieces (prompts, bars, markers) and the
// forearm HUD are off while a throwable is in either hand and until thrHudUntil (1.5 s after it leaves the hand / the game's throw is done); the arc stays
static std::atomic<u64> thrHudUntil{0}; static int thrHudCfg = 1;
static inline bool thrHudOffAt(int h0, int h1, u64 now, u64 until, int on) { return on != 0 && (h0 != 0 || h1 != 0 || now < until); }
static inline bool thrHudNow() { return thrHudOffAt(thrHeld[0].load(), thrHeld[1].load(), GetTickCount64(), thrHudUntil.load(), thrHudCfg); }
static inline bool selfTestThrowAnim() { bool ok = true;
    { const GwPlan a = gwSelPlan(0, 3); ok &= a.dLeftAt == 120 && a.faceAt == 320 && a.l2Ms == 500; const GwPlan b = gwSelPlan(3, 3); ok &= b.dLeftAt < 0 && b.faceAt < 0 && b.l2Ms == 0;
      const GwPlan c = gwSelPlan(4, 5); ok &= c.dLeftAt < 0 && c.faceAt == 120 && c.l2Ms == 300; const GwPlan d = gwSelPlan(2, 0); ok &= d.l2Ms == 0 && d.faceAt < 0; }
    { bool r = false, dn = false; ok &= bowFixButtons(1000, 1100, 4, r, dn) == 0 && r && !dn; ok &= bowFixButtons(1000, 1200, 4, r, dn) == 4 && r && !dn; ok &= bowFixButtons(1000, 1320, 4, r, dn) == 0 && r && dn;
      ok &= bowFixButtons(1000, 1460, 4, r, dn) == 0 && !r && dn; }
    ok &= thrHudOffAt(1, 0, 100, 0, 1) && thrHudOffAt(0, 2, 100, 0, 1) && thrHudOffAt(0, 0, 100, 200, 1) && !thrHudOffAt(0, 0, 300, 200, 1) && !thrHudOffAt(1, 1, 100, 200, 0);
    return ok; }
// 0.22.101 (owner's 0.22.100 log: "BLOWGUN: the game's ranged weapon reading changed to the bow / blowgun - the mod follows" eight times while he cycled
// the ghost weapons): Jin+0x2618 reads the THROW slot's state while it holds one - the mod's bow / blowgun choice is not taken from it then
static bool gwReadingBusy(u64 now) { return gwGameSel != 0 || gwThrowSel || now < gwL2Until + 500 || thrHeld[0].load() != 0 || thrHeld[1].load() != 0; }
static std::atomic<u64> nGwTakes{0}, nGwThrows{0}, nGwArc{0}, nGwPutBack{0}, nGwCycle{0}, nGwArcShown{0};
// the arc while it is shown (room space; gotvr.cpp / the host draw it): points, the end, whether it snapped to an enemy
struct GwArc { volatile LONG seq; int n, snapped, kind; float pts[24][3], end[3]; }; static GwArc gwArc{};
static SRWLOCK gripL = SRWLOCK_INIT; static thr::Grip gripRead(const thr::Grip &g) { AcquireSRWLockShared(&gripL); const thr::Grip c = g; ReleaseSRWLockShared(&gripL); return c; }   // 0.22.89 the held models' grips: the hotkey thread writes, the game thread reads
static std::atomic<int> kModelOn{1}; static thr::Grip kModelGrip; static const thr::Grip kModelGripDef = {3.0f, -2.0f, 0.0f, 10.0f, -50.0f, 10.0f};   /* 0.22.115 your headset grip */   // 0.22.89 throw_kunai_model / throw_kunai_model_grip (gotvr.cpp kmod). Measured flat (kmodel): the dagger's blade lies along its +X (forward), its origin at the guard, the grip back along -X, the cord down -Z - 5 cm forward puts the grip's middle in your palm, the blade along your grip's forward
static std::atomic<int> xyGateY{0};   /* 0.22.97 Y held back by the throwables' gate (vrin::build) */ static std::atomic<int> bModelOn{1}; static u64 bModelId[GW_N] = {0, 0xA7DAA11B53D03F43ull, 0x943FF981E0A09E62ull, 0, 0, 0}; static float bModelScale[GW_N] = {1.0f, 1.0f, 0.5f, 1.0f, 1.0f, 1.0f};   /* 0.22.97 throw_bomb_model_scale (smoke sticky; owner: "make the sticky bomb half its current size") */   // 0.22.94 throw_bomb_model / throw_bomb_model_ids (gotvr.cpp bmod)
static std::atomic<float> gwCurl[6][3] = {{-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}};   /* 0.22.114 throw_gadget_curl_<name>: the fingers' grip / index / thumb curl round each ghost weapon (-1 = a full fist) */
static std::atomic<int> gwHeldKind{0}; static int gwModelSlot[GW_N] = {-1, -1, -1, 12, 12, 12}; static thr::Grip gwGrip[GW_N]; static const thr::Grip gwGripDef[GW_N] = {{}, {-1.0f, -2.0f, -2.0f, 0.0f, 0.0f, 0.0f}, {3.0f, -3.0f, -1.5f, -20.0f, 65.0f, -10.0f}, {0.0f, 0.0f, -2.5f, 0.0f, 0.0f, 0.0f}, {-2.0f, 1.0f, -2.0f, 100.0f, -35.0f, -15.0f}, {}};   /* 0.22.115 your headset grips (smoke, sticky, powder, chime) */   // 0.22.94 smoke / sticky: the bombs' models (bmod), first simulator values   // 0.22.82 tuned on the simulator (BUGLOG)   // 0.22.82 the held model: Jin's gadget slot per ghost weapon (gotvr.cpp gwr)
static u32 thrMask(u64 now) { u32 m = 0; for (auto &p : thrPr) if (p.m && now >= p.from && now < p.until) m |= p.m; return m; }
static void cancelDuelThrows() {
    // This poll can precede the sword rail update or reuse a pose. Cancel even
    // then, before the held item consumes X/Y. Keep the grip edge and the
    // game's existing quick-slot restore, so exiting cannot spend an item.
    if (gwAt.exchange(0)) {
        AcquireSRWLockExclusive(&gwReleaseLock);
        for (auto &v : gwPending) v = {};
        ReleaseSRWLockExclusive(&gwReleaseLock);
    }
    thrKAt = 0;
    for (auto &p : thrPr) p = {};
    thrRbPendAt = thrRbPendUntil = gwSelBusy = gwL2Until = 0;
    gwSelPend = 0; gwThrowSel = false;
    if (thrSys.h[0].held != thr::NONE || thrSys.h[1].held != thr::NONE) {
        thrSys.reset();
        thrHeld[0] = 0; thrHeld[1] = 0; gwHeldKind = 0;
        gwArcUp = 0; ++nThrCancel;
        InterlockedIncrement(&gwArc.seq); gwArc.n = gwArc.snapped = 0; InterlockedIncrement(&gwArc.seq);
    }
    if (thrHudUntil.load()) thrHudUntil = 0;
    if (gwFreezeView.load()) gwFreezeView = 0;
}
static const int THR_KUNAI_AMMO = 18;   // the quick-fire ammo kind the game's wheel sets for the kunai (D-pad left), read at 0x1CE2D44 (research 0.22.57)
static int thrSelected() { return g_base ? *(volatile int *)(g_base + GV_RVA(0x1CE2D44)) : -1; }
static std::atomic<u64> bowNockedAt{0};   /* when the arrow went onto the string (GetTickCount64), for the pose job's seating ease; 0 = no ease */
// Only the short, intentional LT release while keeping the same bow in hand
// may bridge native stow poses. Pose jobs use GetTickCount64, not XR time.
static std::atomic<u64> bowCancelAt{0};
static bow::CancelGate bowCancel;   /* a draw that ends without a shot (bow::Cfg::guarded) */
static bow::Cfg bowCfg; static bow::Sys bowSys; static int bowOn = 1; static u32 bowLongDir = 0x8 /* D-pad right: the long bow */, bowHalfDir = 0x1 /* D-pad up: the half bow (owner) */, bowSwitchDir = 0x8;
// 0.19.60 where the bow points (room space, unit): the arrow's line from the string hand through the bow hand while one is drawn, else the
// bow hand's pointing ray; followed through the bow's weight (bow_weight / bow_longbow_weight: seconds of lag, a heavier bow swings slower).
// The arrow the game looses is turned to this line (gotvr.cpp, the missile hook); the reticle and the arrow count are placed by it (world UI).
static std::atomic<float> bowAim[3] = {}, bowRet[3] = {}, bowAmmo[3] = {};
static std::atomic<int> bowArrowSt{0};
static std::atomic<float> blowRot[3] = {};   /* 0.22.104 blowgun_grip_rot_deg */
static std::atomic<float> bowTypePos[3] = {}; static std::atomic<float> bowHandPos[3] = {};   /* 0.19.66 the bow hand (room) */ static float bowTurnZDeg = 0.0f; static std::atomic<float> bowRot[3] = {};   /* 0.19.71 bow_grip_rot_deg: x y z, the owner's own grip turn */   /* 0.19.64 the bow type panel's place (room): left of the bow hand */
static inline float gripRotNow(int k) { return blowgunOn.load() ? blowRot[k].load() : bowRot[k].load(); }
struct BowUi { bool valid=false; float direction[3]{}; };
// Publish the pose job's grip frame, steering line and string contact together.
// The HUD only needs the small BowUi portion in its frame packets.
struct BowPose {
    BowUi aim{};
    float ctrlFwd[3]{}, gripUp[3]{}, gripRot[3]{}, arrowDir[3]{}, draw = 0;
    int arrowState = bow::A_NONE;
    bool pivot = false, blowgun = false, longBow = false;
    u64 nockedAt = 0, cancelAt = 0;
};
static SRWLOCK bowUiLock = SRWLOCK_INIT;
static BowPose bowPose{};
static BowPose readBowPose() {
    AcquireSRWLockShared(&bowUiLock);
    const BowPose value = bowPose;
    ReleaseSRWLockShared(&bowUiLock);
    return value;
}
static BowUi readBowUi() {
    AcquireSRWLockShared(&bowUiLock);
    const BowUi value = bowPose.aim;
    ReleaseSRWLockShared(&bowUiLock);
    return value;
}
static void publishBowPose(const BowPose &next) {
    AcquireSRWLockExclusive(&bowUiLock);
    bowPose = next;
    ReleaseSRWLockExclusive(&bowUiLock);
}
static std::atomic<int> bowAimOk{0}; static std::atomic<u64> bowShotAt{0}, bowArrowTakenAt{0}, bowGameShotAt{0}; static std::atomic<u64> gameArrowAwayAt{0}, gameArrowRestAt{0}, nDrawWaits{0};   /* 0.22.34 the game's own arrow off / back on the bow (pose job) */ static std::atomic<float> bowShotDir[3] = {}; static std::atomic<float> bowShotDraw{1.0f};   /* 0.22.33 the draw (0..1) the arrow was let go at */
static std::atomic<u64> blowKickAt{0}, blowBreathAt{0}; static std::atomic<float> blowKickBreath{0.0f}, blowBreathNow{0.0f}; static std::atomic<int> blowBreathing{0}, blowShakeOn{1};   /* 0.22.112 the blowgun's shake (blow::shakeCm) */
static std::atomic<float> blowWeight{0.04f}, blowFwdCm{0.0f}, blowRightCm{0.0f}, blowRaiseCm{0.0f}; static std::atomic<u64> blowEventAt{0};   /* 0.22.68 the last blowgun shot / ammo switch / aim restart (the hand's hold is kept through the game's animation) */   /* 0.22.65 blowgun_weight: the tube's (and the dart's) lag behind your hand, seconds */
static std::atomic<u64> bowGestAt{0}, bowGestMaskUntil{0}, bowTraceUntil{0}, bowTraceFrom{0}; static std::atomic<int> bowGestTest{0};   /* 0.22.228 your physical bow: when it fired, how long the game's bow animation is kept off the drawn body, the research trace, near.txt "bowtest 1" */
static float bowWeight = 0.03f, bowWeightLong = 0.08f, bowRetM = 12.0f, bowAmmoSideM = 0.12f; static std::atomic<int> bowAllowed{0}, bowLong{0}, bowHeld{0}; static std::atomic<int> bowUnlocked{1}, bowArrows{99};   /* TEST BUILD ONLY */   /* 0.22.27 from the game: the bow unlocked (1 / 0, -1 unknown), the selected arrows' count (-1 unknown) */
// The pose job supplies the calibrated axes in controller space. Keep each
// weapon's rest frame across switches and publish both axes in one update.
struct RangedAxes {
    float forward[3] = {0,0,-1}, limb[3]{};
};
static RangedAxes rangedAxes[2]{};
static std::atomic<int> bowVisOk{0}, bowLimbOk{0};
static void publishRangedAxes(bool tube, const RangedAxes &axes) {
    AcquireSRWLockExclusive(&bowUiLock);
    rangedAxes[tube] = axes;
    bowVisOk = 1;
    if (!tube) bowLimbOk = 1;
    ReleaseSRWLockExclusive(&bowUiLock);
}
// 0.22.234 (owner, 15 Nov: "look at how other VR games handle bows ... the bows feel a little too weightless / shaky when trying to shoot so it can be hard to aim").
// Other VR bows aim along the line from the string hand through the bow hand once nocked (Valve's Longbow, the usual Unreal / Unity bows) - as this one does -
// and take tracking jitter out with a speed-dependent low-pass (the "one euro" filter: heavy while the hands are nearly still, light when they move).
// With an arrow on the string the aim line now lags by bow_steady_s (0.14 s) while it turns slower than bow_steady_slow_deg_s (6 deg/s), easing to the
// bow's own weight (bow_weight / bow_longbow_weight) by bow_steady_fast_deg_s (45 deg/s) - a held aim stops trembling, a swing to a new target is as quick
// as before. bow_steady 0 = as before.
static int bowSteady = 1; static float bowSteadyS = 0.14f, bowSteadySlow = 6.0f, bowSteadyFast = 45.0f; static std::atomic<float> bowSteadyTauNow{0.0f}; static std::atomic<u64> nBowSteady{0};
static inline float bowSteadyTau(float baseTau, float steadyS, float degPerS, float slow, float fast) {   // the lag for this turn speed
    return bow::steadyTime(baseTau,steadyS,degPerS,slow,fast); }
static inline void qRot(const float q[4], const float v[3], float o[3]) {   // v rotated by the unit quaternion q (x y z w)
    const float x = q[0], y = q[1], z = q[2], w = q[3]; const float t[3] = {2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])};
    o[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]); o[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]); o[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]); }
static void sampleRangedAxes(const float q[4], bool tube, bow::In &in) {
    AcquireSRWLockShared(&bowUiLock);
    const RangedAxes axes = bowVisOk.load() ? rangedAxes[tube] : RangedAxes{};
    const bool withLimb = !tube && bowLimbOk.load();
    ReleaseSRWLockShared(&bowUiLock);
    qRot(q, axes.forward, in.bowFwd);
    in.fwdOk = bow::aimUnit(in.bowFwd);
    in.upOk = false;
    if (in.fwdOk && withLimb) {
        qRot(q, axes.limb, in.bowUp);
        in.upOk = bow::aimUnit(in.bowUp);
    }
}
static inline u32 bowStickButton(float x, float y) { return fabsf(x) >= fabsf(y) ? (x > 0 ? (u32)XB_B : (u32)XB_X) : (y > 0 ? (u32)XB_Y : (u32)XB_A); }   // 0.19.78 the face button on that side of the diamond
static std::atomic<float> bowDraw{0}; static u64 bowTapR3Until = 0, bowTapSwUntil = 0, bowArrowUntil = 0; static u32 bowArrowDir = 0; static std::atomic<u64> nBowArrowType{0}, nFocusTaps{0}; static std::atomic<u64> nBowTaken{0}, nBowShots{0}, nBowConc{0}, nBowSwitch{0};
struct Cfg {
    Out out[C_N]; Out wheel[NWHEEL]; char wheelName[NWHEEL][32]; int nWheel = 4; Out wheelTap; int wheelHoldMs = 300;
    float dead = 0.2f, snapDeg = 30.0f, smoothGain = 1.0f, headM = 0.22f, rumble = 1.0f, fistGrip = 0.3f; int turnSmooth = 0, enabled = 1, debugOverlay = 1, fistOff = 1;
    Out menuLPrimary{XB_X}, menuLSecondary{XB_Y};   // 0.22.244 (owner, 16 Nov: "x and Y in the map screen have swapped functions"): in menus Quest X is the game's X and Quest Y its Y, as the prompts show them (0.18.81 had X = Y for the fast travel, and Y sent X)
    int menuGestSteam = 1, steamRuntime = 0;   // 0.22.250 menu_gesture_steamvr (1): on SteamVR with Touch-type controllers the gesture is on whatever menu_gesture says - SteamVR keeps the left menu button for its own dashboard, so the game never gets it (owner, 16 Nov)
    int menuGest = 0, menuGestMs = 2000;   // 0.22.244 menu_gesture ([gotvr], 0): opens the pause menu - 0.22.277 the left trigger + the left upper button (Quest Y) held with nothing in your hands
    int viewHoldMoving = 1;   // 0.22.9 view_hold_moving
    int lookSteer = 1;   /* 27 Nov look_at_steer ([controls], read only): in the game's look-at mode the game camera is steered onto where your head looks, and the left stick is not passed */
    int rideDir = 1;   /* 29 Nov ride_direction ([controls], read only): -1 = as walking, 0 = head, 1 = the left controller's pointing direction (default) - while riding (Jin's mode 15) only */
    int moveDir = 0;   /* 23 Nov move_direction ([controls]): 0 = head (default), 1 = controller - the left controller's pointing direction */
    bool reinGrip = false, reinHand[2] = {false, false};   // A grip bound to another action keeps that action.
    int moveHead = 1; int crouchStopMs = 150; int ltStandoff = 1, ironWill = 1;   // 0.19.15 / 0.19.17 iron_will_button the left trigger first taps D-pad up (the standoff), Focus after 0.2 s   // 0.18.22 (owner: "movement totally headset oriented at all times"): the left stick's forward = where the headset looks NOW
};
static Cfg cfg;
// 22 Nov (owner: "Y didn't work ... when I was supposed to use it to click a choice ... It was when picking the horses"): outside cutscenes and menus the
// left Y is silent unless an assassination is offered and the left X is the item wheel, so a prompt that asks for the game's X / Y in the middle of play
// could not be answered. While Jin is in the game's "use this with the world" animation (his controller mode 7: a horse, a shrine, a crawlspace - he
// cannot attack or open the wheel there) a left X / Y press is the game's own X / Y from its edge to its release. use_prompt_xy (gotvr.ini, read only,
// default 1; 0 = as before).
// scenePressNote (the run with the horses left no log to look at): every left X / Y press in a scene - Jin's cutscene mode 6, his use-animation 7, mode 9,
// a scripted activity, a flat screen - is written down with the buttons the game got from that pad build. Writes a line only; changes nothing.
static std::atomic<int> usePromptXY{1}; static bool promptXHeld = false, promptYHeld = false; static std::atomic<u64> nPromptXY{0};
// 30 Nov stance_switch_y.h: R2 held, then the left Y = the game's Y (the Wind stance in the game's stance selector). stance_switch_y (gotvr.ini, read only, 1).
// scene_stick_chord (read only, 1): both sticks pressed in a scene that owns the controls = the game's L3 + R3 (below, the scene mapping).
static stance_switch_y::State stSw, stSwX; static bool stSwHeld = false, stSwXHeld = false; static int stanceSwitchY = 1, sceneStickChord = 1, stanceTutKatana = 1 /* 30 Nov 13:16 stance_tutorial_katana (read only) */; static bool stTutR2 = false; static std::atomic<int> blockByKatana{0};   /* 30 Nov 13:16: the block mask is the katana's own (the swd tick), not the lesson's wooden sword's */ static std::atomic<u64> nStTut{0}; static std::atomic<u64> nStSw{0}, nStSwRefused{0}, nSceneChord{0};
static void scenePressNote(u32 rawXY, bool flat, bool cinematic, u32 sent) {
    static u32 was = 0; static u64 n = 0; const u32 edge = rawXY & ~was; was = rawXY; if (!edge) return; const int jm = g_jinMode.load(std::memory_order_relaxed), am = g_activityMode.load(std::memory_order_relaxed);
    if (!(flat || cinematic || jm == 6 || jm == 7 || jm == 9 || am != scripted_activity::None) || n++ >= 80) return;
    logf("controls: the left %s pressed in a scene - Jin's mode %d, scripted activity %d, %s -> the game gets buttons 0x%04x", (edge & 2u) ? "Y" : "X", jm, am,
         flat ? "menu / flat-screen controls" : cinematic ? "cutscene controls" : "gameplay controls", (unsigned)sent); }
static inline bool useAnimNow(bool ctxFlat) { return !ctxFlat && usePromptXY.load(std::memory_order_relaxed) != 0 && g_jinMode.load(std::memory_order_relaxed) == 7; }
static void loadCfg(const wchar_t *ini) {
    auto str = [&](const char *key, const char *def, char *o, int n) { wchar_t wk[64], wd[128], wb[128]; MultiByteToWideChar(CP_UTF8, 0, key, -1, wk, 64); MultiByteToWideChar(CP_UTF8, 0, def, -1, wd, 128);
        GetPrivateProfileStringW(L"controls", wk, wd, wb, 128, ini); WideCharToMultiByte(CP_UTF8, 0, wb, -1, o, n, nullptr, nullptr); };
    auto flt = [&](const char *key, float def, float lo, float hi) { char b[32], d[32]; snprintf(d, 32, "%g", def); str(key, d, b, 32); float v = (float)atof(b); return (v >= lo && v <= hi) ? v : def; };
    char b[128];
    {   // 0.18.61 (owner): the triggers changed meaning once - RT = the game's own RT (+ standoff), LT = Focus. An ini written before gets them once.
        wchar_t mv[8]; if (!GetPrivateProfileStringW(L"controls", L"controls_v", L"", mv, 8, ini)) {
            WritePrivateProfileStringW(L"controls", L"right_trigger", L"rt+up", ini); WritePrivateProfileStringW(L"controls", L"left_trigger", L"back", ini);
            WritePrivateProfileStringW(L"controls", L"controls_v", L"2", ini); logf("controls: triggers updated once - right trigger = the game's R2 + standoff, left trigger = Focus"); }
        // 0.19.15 (owner: "for showdown, once the prompt appears, I want left trigger to commence the showdown"): RT loses its D-pad up
        if (GetPrivateProfileIntW(L"controls", L"controls_mythic_v", 0, ini) < 1) { wchar_t rt[64]; GetPrivateProfileStringW(L"controls", L"right_trigger", L"rt", rt, 64, ini);
            if (!wcscmp(rt, L"rt+up")) WritePrivateProfileStringW(L"controls", L"right_trigger", L"rt", ini);
            WritePrivateProfileStringW(L"controls", L"controls_mythic_v", L"1", ini); logf("controls: the standoff moved to the left trigger (D-pad up, then Focus); right trigger = the game's R2 (Heavenly Strike gesture)"); } }
    for (int c = 0; c < C_N; c++) { str(kCtl[c].key, kCtl[c].def, b, 128); cfg.out[c] = parseOut(b); }
    // 0.18.61 (owner): the wheel button - a quick press heals (wheel_tap), held past wheel_hold_ms it opens the wheel
    str("wheel_tap", "down", b, 128); cfg.wheelTap = parseOut(b); cfg.wheelHoldMs = (int)flt("wheel_hold_ms", 300.0f, 100.0f, 1500.0f);
    // Parse earlier wheel lists in their original order. Only the stock layout
    // gets a fourth entry, so a saved custom binding can never change slots.
    static const char *wd[NWHEEL] = {"right", "left", "dpad_right+rs_left+anim", "none", "none", "none", "none", "none"},
                      *wn[NWHEEL] = {"Photo mode", "Call horse", "Play flute", "", "", "", "", ""};
    {   // 0.22.118 a gotvr.ini that still holds the old five-option default list (any of its wheel_N / wheel_N_name lines at the old defaults, no other
        // values) is moved to the current layout once; a list you set yourself is kept
        static const char *od[5] = {"down", "right", "left", "dpad_right+rs_left+anim", "recenter"}, *on[5] = {"Heal", "Photo mode", "Call horse", "Play flute", "Recenter view"};
        wchar_t mv[8]; if (!GetPrivateProfileStringW(L"controls", L"controls_wheel_v", L"", mv, 8, ini)) {
            bool any = false, old = true; char v[128];
            { wchar_t w[16]; if (GetPrivateProfileStringW(L"controls", L"wheel_count", L"", w, 16, ini)) { any = true; old &= !wcscmp(w, L"5"); } }
            for (int i = 0; i < 5; i++) { char k[32]; wchar_t wk[32], w[128];
                snprintf(k, 32, "wheel_%d", i + 1); MultiByteToWideChar(CP_UTF8, 0, k, -1, wk, 32); if (GetPrivateProfileStringW(L"controls", wk, L"", w, 128, ini)) { any = true; WideCharToMultiByte(CP_UTF8, 0, w, -1, v, 128, nullptr, nullptr); old &= !_stricmp(v, od[i]); }
                snprintf(k, 32, "wheel_%d_name", i + 1); MultiByteToWideChar(CP_UTF8, 0, k, -1, wk, 32); if (GetPrivateProfileStringW(L"controls", wk, L"", w, 128, ini)) { any = true; WideCharToMultiByte(CP_UTF8, 0, w, -1, v, 128, nullptr, nullptr); old &= !strcmp(v, on[i]); } }
            if (any && old) { WritePrivateProfileStringW(L"controls", L"wheel_count", nullptr, ini);
                for (int i = 0; i < 5; i++) { wchar_t wk[32]; swprintf(wk, 32, L"wheel_%d", i + 1); WritePrivateProfileStringW(L"controls", wk, nullptr, ini); swprintf(wk, 32, L"wheel_%d_name", i + 1); WritePrivateProfileStringW(L"controls", wk, nullptr, ini); }
                logf("controls: the item wheel's old five-option list (Heal, Photo mode, Call horse, Play flute, Recenter view) in gotvr.ini moved to Photo mode, Call horse, Game menu, Play flute; Heal = a quick press, Recenter = the headset's own button / F11"); }
            else if (any) logf("controls: your own item wheel list in gotvr.ini is kept (the default is Photo mode, Call horse, Game menu, Play flute)");
            WritePrivateProfileStringW(L"controls", L"controls_wheel_v", L"1", ini); } }
    str("wheel_count", "3", b, 128); cfg.nWheel = atoi(b); if (cfg.nWheel < 2 || cfg.nWheel > NWHEEL) cfg.nWheel = 3;
    for (int i = 0; i < NWHEEL; i++) { char k[32]; snprintf(k, 32, "wheel_%d", i + 1); str(k, wd[i], b, 128); cfg.wheel[i] = parseOut(b); snprintf(k, 32, "wheel_%d_name", i + 1); str(k, wn[i], cfg.wheelName[i], 32); }
    bool stockWheel = cfg.nWheel == 3;
    for (int i = 0; stockWheel && i < 3; ++i)
        stockWheel = cfg.wheel[i].m == parseOut(wd[i]).m && !strcmp(cfg.wheelName[i],wn[i]);
    if (stockWheel) {
        // Up, right, down, left. Keep the existing staged flute gesture.
        cfg.wheel[3] = cfg.wheel[2]; strcpy(cfg.wheelName[3],wn[2]);
        cfg.wheel[2] = parseOut("start"); strcpy(cfg.wheelName[2],"Game menu");
        cfg.nWheel = 4;
    }
    str("turn", "snap", b, 128); cfg.turnSmooth = !_stricmp(b, "smooth");
    cfg.snapDeg = flt("snap_turn_deg", 30.0f, 5.0f, 90.0f); cfg.smoothGain = flt("smooth_turn_speed", 1.0f, 0.1f, 1.0f); cfg.dead = flt("stick_deadzone", 0.2f, 0.0f, 0.6f);
    const auto zone=[&](const wchar_t* item) {
        return grab_zone::load(item,[&](const wchar_t* key,wchar_t* text,int capacity) {
            return GetPrivateProfileStringW(L"controls",key,L"",text,capacity,ini);
        });
    };
    bowCfg.zone[0]=zone(L"bow"); bowCfg.zone[1]=zone(L"arrow");
    thrCfg.hipZone=zone(L"hip"); thrCfg.pouchZone=zone(L"pouch");
    cfg.headM = flt("hand_at_head_m", 0.22f, 0.08f, 0.5f); cfg.rumble = flt("rumble_strength", 1.0f, 0.0f, 1.0f);
    str("enabled", "1", b, 128); cfg.enabled = atoi(b) != 0;
    // 0.18.74 (owner: "make it so left trigger and right trigger only have their respective, no item held button inputs when grip is not
    // held - that way the player can make a full fist without unwanted button inputs"): a trigger pulled while that hand's grip is closed
    // (past trigger_grip_level 0.3) sends nothing - not its button, not a head gesture, not the wheel - until the trigger is let go
    str("standoff_left_trigger", "1", b, 128); cfg.ltStandoff = atoi(b) != 0; str("iron_will_button", "1", b, 128); cfg.ironWill = atoi(b) != 0; str("crouch_stop_ms", "150", b, 128); cfg.crouchStopMs = atoi(b) < 0 ? 0 : atoi(b) > 600 ? 600 : atoi(b);
    str("trigger_off_while_gripping", "1", b, 128); cfg.fistOff = atoi(b) != 0; cfg.fistGrip = flt("trigger_grip_level", 0.3f, 0.05f, 0.95f);
    str("bow", "1", b, 128); bowOn = atoi(b) != 0;   /* 0.19.59 the VR bow */
    str("throw", "1", b, 128); thrOn = atoi(b) != 0;   /* 0.22.57 throwables (phase 1: the kunai at the right hip) */
    str("throw_gadgets", "1", b, 128); gwOn = atoi(b) != 0;   /* 0.22.80 the ghost weapons from the pouch behind your back */
    str("throw_quick_at_hip", "1", b, 128); thrQuickHip = atoi(b) != 0;   /* 0.22.92 kunai / sticky / smoke at the hip (X / Y), the pouch for the aimed three */
    str("throw_arc_mode", "1", b, 128); thrCfg.arcMode = atoi(b) < 0 ? 0 : atoi(b) > 3 ? 3 : atoi(b);   /* 0.22.80 0 off, 1 the free hand raised, 2 its trigger, 3 always */
    str("throw_cycle_buttons", "xy", b, 128); thrCfg.cycleMode = (!_stricmp(b, "off") || !strcmp(b, "0")) ? 0 : 1;
    str("throw_arc_snap", "1", b, 128); thrCfg.arcSnap = atoi(b) != 0; str("throw_aim_hold", "1", b, 128); gwAimHold = atoi(b) != 0; str("throw_hide_hud", "1", b, 128); thrHudCfg = atoi(b) != 0 ? 1 : 0;   /* 0.22.99 L2 not held while one is in your hand; the HUD off while throwing */
    str("throw_arc_quick", "0", b, 128); gwQuickArc = atoi(b) != 0;   /* 0.22.105 (owner: "Don't have an arc for smoke and sticky bombs at all"): off by default */ gwQuickSpeed = flt("throw_arc_quick_speed_mps", 25.0f, 3.0f, 40.0f); str("throw_smoke_steer", "1", b, 128); gwSmokeSteer = atoi(b) != 0 ? 1 : 0; str("throw_hide_windup_ms", "0", b, 128); { const int v = atoi(b); gwHideWindupMs = v >= 0 && v <= 3000 ? v : 0; }   /* 0.22.116 off: the game spawns the aimed projectile at its THROW gadget - parked 200 m under Jin, every bomb / firecracker started there (GWFLY: 200.0 m below him) */   /* 0.22.83 */
    gwSpeed = flt("throw_arc_speed_mps", 20.0f, 3.0f, 40.0f); gwGravity = flt("throw_arc_gravity", 12.6f, 1.0f, 30.0f); gwR2LeadMs = (u32)flt("throw_aim_lead_ms", 200.0f, 0.0f, 1000.0f);
    thrCfg.arcTiltDeg = flt("throw_arc_tilt_deg", 35.0f, -30.0f, 80.0f);
    {   // 0.22.81 throw_gadget_model_slots: Jin's gadget (slot) shown in your hand for the smoke bomb, sticky bomb, black powder bomb, wind chime, firecracker (-1: none; 0.22.82 default -1 -1 12 12 12: the game's THROW gadget)
        str("throw_gadget_model_slots", "-1 -1 12 12 12", b, 128); int v[5] = {-1, -1, 12, 12, 12}; sscanf(b, "%d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4]); for (int i = 0; i < 5; i++) gwModelSlot[i + 1] = v[i] < -1 || v[i] > 255 ? -1 : v[i];
        // 0.22.82 throw_gadget_grip_<name>: the model's grip in your controller's frame - forward / left / up cm, yaw / pitch / roll degrees (right hand; the left mirrored)
        const char *gk[GW_N] = {nullptr, "throw_gadget_grip_smoke", "throw_gadget_grip_sticky", "throw_gadget_grip_powder", "throw_gadget_grip_chime", "throw_gadget_grip_fire"};
        {   const char *ck[GW_N] = {nullptr, "throw_gadget_curl_smoke", "throw_gadget_curl_sticky", "throw_gadget_curl_powder", "throw_gadget_curl_chime", "throw_gadget_curl_fire"};   // 0.22.114 the hand round it
            static const char *cdef[GW_N] = {nullptr, "0.7 0.68 0.62", "0.75 0.72 0.65", "0.68 0.65 0.6", "0.62 0.6 0.6", "-1 -1 -1"};   /* 0.22.114 the hand round each (simulator pass) */
            for (int i = 1; i < GW_N; i++) { str(ck[i], cdef[i], b, 128); float c3[3] = {-1, -1, -1}; if (sscanf(b, "%f %f %f", &c3[0], &c3[1], &c3[2]) == 3) for (int k = 0; k < 3; k++) gwCurl[i][k] = c3[k] > 1.0f ? 1.0f : c3[k]; } }
        for (int i = 1; i < GW_N; i++) { char d[96]; const thr::Grip &g0 = gwGripDef[i]; snprintf(d, sizeof d, "%g %g %g %g %g %g", g0.fwdCm, g0.leftCm, g0.upCm, g0.yawDeg, g0.pitchDeg, g0.rollDeg); str(gk[i], d, b, 128);
            thr::Grip g = g0; if (sscanf(b, "%f %f %f %f %f %f", &g.fwdCm, &g.leftCm, &g.upCm, &g.yawDeg, &g.pitchDeg, &g.rollDeg) == 6 && fabsf(g.fwdCm) <= 30 && fabsf(g.leftCm) <= 30 && fabsf(g.upCm) <= 30 && fabsf(g.yawDeg) <= 360 && fabsf(g.pitchDeg) <= 360 && fabsf(g.rollDeg) <= 360) { AcquireSRWLockExclusive(&gripL); gwGrip[i] = g; ReleaseSRWLockExclusive(&gripL); } else { AcquireSRWLockExclusive(&gripL); gwGrip[i] = g0; ReleaseSRWLockExclusive(&gripL); } }
        // 0.22.89 throw_kunai_model: 1 = the kunai in your hand is the game's Mongol throwing dagger model (gotvr.cpp kmod), 0 = the launched-still stand-in as before;
        // throw_kunai_model_grip: its grip in your controller's frame, as throw_gadget_grip_<name> (forward / left / up cm, yaw / pitch / roll degrees; the left hand mirrored)
        // 0.22.94 throw_bomb_model: 1 = a smoke / sticky bomb in your hand is the game's own model (gotvr.cpp bmod: a copy of Jin's prop of that template),
        // 0 = none as before; throw_bomb_model_ids: the props' template ids (smoke sticky, hex; 0 = none)
        bModelOn = flt("throw_bomb_model", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;
        { str("throw_bomb_model_scale", "1 0.5", b, 128); float a0 = 1.0f, a1 = 0.5f; if (sscanf(b, "%f %f", &a0, &a1) == 2 && a0 > 0.05f && a0 < 5.0f && a1 > 0.05f && a1 < 5.0f) { bModelScale[GW_SMOKE] = a0; bModelScale[GW_STICKY] = a1; } }   // 0.22.97
        { str("throw_bomb_model_ids", "A7DAA11B53D03F43 943FF981E0A09E62", b, 128); unsigned long long a0 = 0xA7DAA11B53D03F43ull, a1 = 0x943FF981E0A09E62ull; if (sscanf(b, "%llx %llx", &a0, &a1) == 2) { bModelId[GW_SMOKE] = a0; bModelId[GW_STICKY] = a1; } }
        kModelOn = flt("throw_kunai_model", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;
        { const thr::Grip &g0 = kModelGripDef; char d[96]; snprintf(d, sizeof d, "%g %g %g %g %g %g", g0.fwdCm, g0.leftCm, g0.upCm, g0.yawDeg, g0.pitchDeg, g0.rollDeg); str("throw_kunai_model_grip", d, b, 128);
            thr::Grip g = g0; if (sscanf(b, "%f %f %f %f %f %f", &g.fwdCm, &g.leftCm, &g.upCm, &g.yawDeg, &g.pitchDeg, &g.rollDeg) == 6 && fabsf(g.fwdCm) <= 30 && fabsf(g.leftCm) <= 30 && fabsf(g.upCm) <= 30 && fabsf(g.yawDeg) <= 360 && fabsf(g.pitchDeg) <= 360 && fabsf(g.rollDeg) <= 360) { AcquireSRWLockExclusive(&gripL); kModelGrip = g; ReleaseSRWLockExclusive(&gripL); } else { AcquireSRWLockExclusive(&gripL); kModelGrip = g0; ReleaseSRWLockExclusive(&gripL); } }
    }
    thrCfg.grabM = flt("throw_grab_m", 0.22f, 0.04f, 0.6f); thrCfg.hipSideM = flt("throw_hip_side_m", 0.24f, 0.0f, 0.5f); thrCfg.hipDownM = flt("throw_hip_down_m", 0.65f, 0.1f, 1.2f); thrCfg.hipSpanM = flt("throw_hip_span_m", 0.25f, 0.0f, 0.6f);   /* 0.22.60 */ thrCfg.hipBackM = flt("throw_hip_back_m", 0.08f, -0.3f, 0.4f); thrCfg.hipFwdMaxM = flt("throw_hip_fwd_max_m", 0.04f, -0.3f, 0.5f); thrCfg.hipInMinM = flt("throw_hip_in_min_m", 0.10f, -0.5f, 0.4f);   /* 0.22.139 */
    thrCfg.pouchBackM = flt("throw_pouch_back_m", 0.20f, 0.0f, 0.6f); thrCfg.pouchDownM = flt("throw_pouch_down_m", 0.55f, 0.1f, 1.2f); thrCfg.pouchGrabM = flt("throw_pouch_grab_m", 0.15f, 0.04f, 0.5f);
    thrCfg.pouchBox = flt("throw_pouch_box", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0; thrCfg.pouchHoverS = flt("throw_pouch_hover_s", 0.35f, 0.0f, 5.0f); thrCfg.pouchEnterAmp = flt("throw_pouch_enter_amp", 0.5f, 0.0f, 1.0f); thrCfg.pouchHoverAmp = flt("throw_pouch_hover_amp", 0.18f, 0.0f, 1.0f);   /* 0.22.113 the pouch's ticks */ thrCfg.pouchBackMinM = flt("throw_pouch_back_min_m", 0.15f, -0.2f, 0.4f);   /* 0.22.97 the pouch's box (throw.h pouchBoxDist) */
    thrCfg.pouchHalfHM = flt("throw_pouch_half_h_m", 0.25f, 0.05f, 0.6f); thrCfg.pouchHalfWM = flt("throw_pouch_half_w_m", 0.25f, 0.05f, 0.6f);
    thrCfg.pouchHipSideM = flt("throw_pouch_hip_side_m", 0.08f, -0.5f, 0.5f); thrCfg.pouchDeepM = flt("throw_pouch_deep_m", 0.22f, 0.0f, 0.6f);   /* 0.22.99 the hip wins on its side of the back unless deep behind */
    thrCfg.releaseDrop = flt("throw_release_drop", 0.25f, 0.05f, 0.9f); thrCfg.minMps = flt("throw_min_mps", 1.5f, 0.0f, 20.0f); thrCfg.minTravelM = flt("throw_min_travel_cm", 15.0f, 0.0f, 100.0f) * 0.01f;
    thrCfg.assistConeDeg = flt("throw_assist_cone_deg", 25.0f, 0.0f, 90.0f); thrCfg.gazeConeDeg = flt("throw_gaze_cone_deg", 45.0f, 0.0f, 180.0f); thrCfg.maxAssistDeg = flt("throw_assist_max_deg", 20.0f, 0.0f, 90.0f);
    thrCfg.stickyConeDeg = flt("throw_sticky_cone_deg", 15.0f, 0.0f, 90.0f); thrCfg.rangeM = flt("throw_range_m", 15.0f, 1.0f, 60.0f); thrFullMps = flt("throw_full_speed_mps", 7.0f, 0.5f, 30.0f);
    str("throw_kunai_mode", "direct", b, 128); thrDirectMode = !_stricmp(b, "game") ? 0 : 1; thrInHand = flt("throw_kunai_in_hand", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0; thrKFace = flt("throw_kunai_face_cms", 2.0f, 0.0f, 50.0f);   /* 0.22.68 */ thrHeldFlip = flt("throw_kunai_flip", 0.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.65 the handle in the fist, the blade out of the top */ thrWeight = flt("throw_kunai_weight", 0.3f, 0.0f, 1.5f); thrInHandDraw = flt("throw_kunai_in_hand_draw", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.60 throw_kunai_weight: the katana's spring weight on the held kunai (0 = rigid; sword_weight is the katana's) */ thrHeldFwdCm = flt("throw_kunai_in_hand_fwd_cm", 0.0f, -20.0f, 20.0f); thrRollDeg = flt("throw_kunai_roll_deg", 0.0f, -180.0f, 180.0f); thrKFrame = flt("throw_kunai_frame", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0; thrNoStreak = (int)flt("throw_kunai_no_streak", 0.0f, 0.0f, 3.0f); loadBowCfg = (int)(flt("bow_select_on_load", 2.0f, 0.0f, 2.0f) + 0.5f); gwGameArcMode = flt("throw_arc_game", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.104: 2 = at your first raise (default), 1 = at the load, 0 = never */   /* 0.22.71: off by default - on the simulator the band behind a swung kunai stayed with it on (bit 0 the visual's pair, bit 1 the entity's) */   /* 0.22.71 */   /* 0.22.70 the held kunai turned about its own forward (the blade's flat face toward you) */ thrTestStock = (int)flt("throw_kunai_test_stock", -1.0f, -1.0f, 9.0f); thrInHandBlur = flt("throw_kunai_in_hand_blur", 0.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.61 1 = the held kunai keeps the game's spin-blur disc (0: hidden while held, gotvr.cpp ksweep) */   /* 0.22.61 a simulator test aid: the stock the mod decides with (-1 = the real one; the game's inventory is never changed) */   /* 0.22.60 default direct (owner: "the kunai never throw from my hand") */   /* 0.22.58 game = the game's quick-fire throws it (its ~0.5 s animation), turned onto your throw; 0.22.59 direct = the same throw without the wind-up, its kunai from your hand */
    bowCfg.grabM = flt("bow_grab_m", 0.32f, 0.08f, 0.6f);   /* 0.22.199 (owner: "Make bow grab radius bigger so I don't have to reach as far back"): 0.22 -> 0.32 */ bowCfg.arrowGrabM = flt("bow_arrow_grab_m", 0.32f, 0.08f, 0.6f); bowCfg.nockSideM = flt("bow_nock_side_m", 0.09f, 0.02f, 0.3f); bowCfg.nockTallM = flt("bow_nock_tall_m", 0.22f, 0.02f, 0.5f);   /* 0.22.234 */   /* 0.22.49; 0.22.51 0.07 -> 0.09 (owner: "slightly increase the bow nock radius, its too small now") */   /* 0.22.47 */ bowCfg.nockM = flt("bow_nock_m", 0.20f, 0.05f, 0.5f); bowCfg.braceM = flt("bow_brace_m", 0.16f, 0.0f, 0.4f); bowCfg.drawM = flt("bow_draw_m", 0.55f, 0.2f, 1.0f); bowCfg.drawLongM = flt("bow_longbow_draw_m", 0.62f, 0.2f, 1.0f);
    bowCfg.speed = flt("bow_drawback_speed", 2.5f, 0.2f, 20.0f); bowCfg.speedLong = flt("bow_longbow_drawback_speed", 1.6f, 0.2f, 20.0f); bowCfg.resist = flt("bow_draw_resistance", 0.55f, 0.0f, 0.9f); bowCfg.resistLong = flt("bow_longbow_draw_resistance", 0.75f, 0.0f, 0.9f); bowCfg.fireMin = flt("bow_fire_min_draw", 0.10f, 0.03f, 1.0f);   /* 0.19.80 the draw that presses (and then holds) the game's draw */
    bowCfg.fatigue = GetPrivateProfileIntW(L"gotvr", L"bow_fatigue_hardcore", 0, ini) != 0;
    logf("BOW: grip nocking, controlled let-down and draw-based sighting active, fatigue %d", bowCfg.fatigue ? 1 : 0);
    { auto dp = [&](const char *v, u32 d) { return !_stricmp(v, "left") ? 0x4u : !_stricmp(v, "up") ? 0x1u : !_stricmp(v, "down") ? 0x2u : !_stricmp(v, "right") ? 0x8u : d; };
      str("bow_longbow_dpad", "right", b, 128); bowLongDir = dp(b, 0x8u); str("bow_halfbow_dpad", "up", b, 128); bowHalfDir = dp(b, 0x1u); }   /* 0.19.60 owner: "D-pad right switches to the long bow, D-pad up to the regular bow" */
    str("blowgun", "1", b, 128); blowOnCfg = atoi(b) != 0; blowCfg.mouthCm = flt("blowgun_mouth_cm", 8.0f, 2.0f, 30.0f); blowCfg.leaveCm = blowCfg.mouthCm * 1.5f; blowCfg.mouthDeg = flt("blowgun_mouth_deg", 35.0f, 5.0f, 80.0f); blowCfg.leaveDeg = blowCfg.mouthDeg + 5.0f;   /* 0.22.65 */
    blowMouthFwdM = flt("blowgun_mouth_fwd_cm", 9.0f, -10.0f, 30.0f) * 0.01f; blowMouthDownM = flt("blowgun_mouth_down_cm", 7.0f, -10.0f, 30.0f) * 0.01f; blowPieceM = flt("blowgun_mouthpiece_cm", 10.0f, 0.0f, 60.0f) * 0.01f;
    blowCfg.breathSpeed = flt("blowgun_breath_speed", 2.8f, 0.3f, 20.0f); blowCfg.breathMin = flt("blowgun_breath_min", 0.6f, 0.0f, 1.0f); blowCfg.minHoldMs = (int)flt("blowgun_min_hold_ms", 400.0f, 0.0f, 3000.0f); blowCfg.reloadMs = (int)flt("blowgun_reload_ms", 600.0f, 0.0f, 5000.0f);
    blowWristAuto = flt("blowgun_wrist_auto", 0.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.101 (owner: "rotating my hand with the bowgun causes all these weird issues and it freaks out - why doesn't it just work like the bow?"; his log: the hand turned round the tube by -157 .. +152 deg as the wrist rolled): the hand rides the blowgun as the bow's does - no turn toward the forearm (1 = 0.22.65's turn) */
    blowFwdCm = flt("blowgun_forward_cm", 0.0f, -40.0f, 40.0f); blowRightCm = flt("blowgun_right_cm", 0.0f, -40.0f, 40.0f); blowRaiseCm = flt("blowgun_raise_cm", 0.0f, -40.0f, 40.0f);   /* 0.22.69 owner: "give me hotkeys for all dimensions and put the bowgun back to where it was" - 0 by default; Ctrl+Alt+Up / Down, Left / Right, 9 / 0 */   /* 0.22.68 owner: "the bowgun and hand is too far back from where the controller is" - the hand target (and the blowgun on it) moved along the controller's forward; Ctrl+Alt+9 / 0 */ blowRollDeg = flt("blowgun_grip_roll_deg", 0.0f, -180.0f, 180.0f); blowFlip = flt("blowgun_grip_flip", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.65 owner: flipped 180 by default - the white end shoots, the grip end at the mouth */ blowAlongCm = flt("blowgun_grip_along_cm", 0.0f, -40.0f, 40.0f); blowUpCm = flt("blowgun_grip_up_cm", 0.0f, -20.0f, 20.0f); blowWeight = flt("blowgun_weight", 0.04f, 0.0f, 1.0f); blowShakeOn = flt("blowgun_shake", 1.0f, 0.0f, 1.0f) > 0.5f ? 1 : 0;   /* 0.22.112 the shot's kick and the held breath's buzz (blow::shakeCm) */ blowHandDeg = flt("blowgun_hand_turn_deg", 0.0f, -180.0f, 180.0f);   /* 0.22.65 the wrist turned around the tube (0 = the game's own grip); Ctrl+Alt+7 / 8 live */
    bowSteady = (int)flt("bow_steady", 1.0f, 0.0f, 1.0f); bowSteadyS = flt("bow_steady_s", 0.14f, 0.0f, 1.0f); bowSteadySlow = flt("bow_steady_slow_deg_s", 6.0f, 0.0f, 360.0f); bowSteadyFast = flt("bow_steady_fast_deg_s", 45.0f, 1.0f, 720.0f);   /* 0.22.234 */
    bowWeight = flt("bow_weight", 0.03f, 0.0f, 1.0f); bowWeightLong = flt("bow_longbow_weight", 0.08f, 0.0f, 1.0f); bowRetM = flt("bow_reticle_m", 12.0f, 1.0f, 100.0f); bowAmmoSideM = flt("bow_ammo_side_m", 0.12f, 0.0f, 0.5f); bowTurnZDeg = flt("bow_turn_z_deg", 0.0f, -180.0f, 180.0f); { str("bow_grip_rot_deg", "0 0 0", b, 128); float r3[3] = {0, 0, 0}; if (sscanf(b, "%f %f %f", &r3[0], &r3[1], &r3[2]) == 3) for (int k = 0; k < 3; k++) bowRot[k] = fmaxf(-180.0f, fminf(180.0f, r3[k]));
      // 0.22.104 (owner: "I changed the bowgun orientation and got it feeling good, but that also changed the bow orientation ... Keep the two separate"): the
      // blowgun has its own grip turn (blowgun_grip_rot_deg, [controls]; the bow's when missing); Ctrl+Alt+I/K J/L U/O / P turn the one that is up
      char bb[128]; char dd[64]; snprintf(dd, 64, "%g %g %g", bowRot[0].load(), bowRot[1].load(), bowRot[2].load()); str("blowgun_grip_rot_deg", dd, bb, 128); float r4[3] = {bowRot[0].load(), bowRot[1].load(), bowRot[2].load()};
      if (sscanf(bb, "%f %f %f", &r4[0], &r4[1], &r4[2]) == 3) for (int k = 0; k < 3; k++) blowRot[k] = fmaxf(-180.0f, fminf(180.0f, r4[k])); }   /* 0.19.68 owner: "get rid of the bow angle fix" */   /* 0.19.65 */
    str("move_follows_head", "1", b, 128); cfg.moveHead = atoi(b) != 0;
    str("look_at_steer", "1", b, 128); cfg.lookSteer = strcmp(b, "0") ? 1 : 0;   /* 27 Nov read only; a missing key = on */
    str("move_direction", "head", b, 128); cfg.moveDir = (!_stricmp(b, "controller") || !_stricmp(b, "hand") || !strcmp(b, "1")) ? 1 : 0;
    str("ride_direction", "controller", b, 128); cfg.rideDir = (!_stricmp(b, "controller") || !_stricmp(b, "hand") || !strcmp(b, "1")) ? 1 : (!_stricmp(b, "head") || !strcmp(b, "0")) ? 0 : -1;   /* Existing explicit walking and head choices apply while riding. */   /* 23 Nov read only; a missing key = head, as before */
    str("view_hold_moving", "1", b, 128); cfg.viewHoldMoving = atoi(b) != 0;   /* 0.22.9: 1 = while the left stick is pushed the game camera's own turns stay out of the view (any sword state); 0 = only with the game's sword drawn (0.19.63) */   /* 0.18.22: 1 = forward is always the headset's forward; 0 = taken at move start / snap / menu (0.18.21) */
    // 0.18.81 (owner: "the fast travel button isn't working in the menu"): the map's fast travel is Triangle (Xbox Y), which no Quest
    // button sent - Quest Y is X (Square) and Quest X opens the item wheel, which menus don't have. In menus Quest X now sends Y.
    // 0.22.244 (owner, 16 Nov: "x and Y in the map screen have swapped functions - fix that"): the prompts name X and Y, so in menus Quest X = X and Quest Y = Y
    str("menu_left_primary", "x", b, 128); cfg.menuLPrimary = parseOut(b); str("menu_left_secondary", "y", b, 128); cfg.menuLSecondary = parseOut(b);
    {   // Both hands can take the reins unless a grip has a custom assignment.
        const bool bound[2] = {(cfg.out[C_LGRIP].m & ~(u32)XB_LB) != 0, cfg.out[C_RGRIP].m != 0};
        for (int h = 0; h < 2; h++) cfg.reinHand[h] = !bound[h];
        cfg.reinGrip = cfg.reinHand[0] || cfg.reinHand[1];
        logf("controls: reins and gallop gesture - %s", !cfg.reinGrip ? "both grips reserved for other actions" : bound[0] ? "right hand only" : bound[1] ? "left hand only" : "either hand or both"); }
    cfg.menuGestSteam = GetPrivateProfileIntW(L"gotvr", L"menu_gesture_steamvr", 1, ini) != 0;
    usePromptXY = GetPrivateProfileIntW(L"gotvr", L"use_prompt_xy", 1, ini) != 0 ? 1 : 0;   // 22 Nov, read only
    stanceSwitchY = GetPrivateProfileIntW(L"gotvr", L"stance_switch_y", 1, ini) != 0 ? 1 : 0; stanceTutKatana = GetPrivateProfileIntW(L"gotvr", L"stance_tutorial_katana", 1, ini) != 0 ? 1 : 0; sceneStickChord = GetPrivateProfileIntW(L"gotvr", L"scene_stick_chord", 1, ini) != 0 ? 1 : 0;   // 30 Nov, read only
    logf("controls: the right trigger held (the game's R2: its stance selector), then the left Y -> the game's Y (the Wind stance): %s and the left X -> the game's X (the Moon stance) (stance_switch_y) | both sticks pressed in a scene that owns the controls -> L3 + R3: %s (scene_stick_chord)", stanceSwitchY ? "ON" : "off", sceneStickChord ? "ON" : "off");
    logf("controls: while Jin uses something in the world (his mode 7: a horse, a shrine) the left X / Y are the game's own X / Y: %s (use_prompt_xy)", usePromptXY.load() ? "ON" : "off");
    {   // is SteamVR the OpenXR runtime of this run? vr_runtime = steamvr, or auto / empty with SteamVR as the system's active runtime (what the loader then picks)
        wchar_t rt[32] = L"", act[MAX_PATH] = L""; GetPrivateProfileStringW(L"gotvr", L"vr_runtime", L"auto", rt, 32, ini); DWORD bytes = sizeof act;
        if (!_wcsicmp(rt, L"steamvr")) cfg.steamRuntime = 1;
        else if (!_wcsicmp(rt, L"custom")) { GetPrivateProfileStringW(L"gotvr", L"xr_runtime_json", L"", act, MAX_PATH, ini); for (wchar_t *c = act; *c; c++) *c = (wchar_t)towlower(*c); cfg.steamRuntime = wcsstr(act, L"steam") ? 1 : 0; }
        else if ((!rt[0] || !_wcsicmp(rt, L"auto")) && RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime", RRF_RT_REG_SZ, nullptr, act, &bytes) == ERROR_SUCCESS) { for (wchar_t *c = act; *c; c++) *c = (wchar_t)towlower(*c); cfg.steamRuntime = wcsstr(act, L"steam") ? 1 : 0; }
        logf("controls: the OpenXR runtime of this run %s SteamVR (vr_runtime %ls) - %s", cfg.steamRuntime ? "is" : "is not", rt, cfg.steamRuntime && cfg.menuGestSteam ? "the pause menu's gesture is on (the left menu button of Quest-type controllers opens SteamVR's dashboard instead of reaching the game, Pimax controllers have no pause button; menu_gesture_steamvr 1)" : cfg.steamRuntime ? "menu_gesture_steamvr 0: the gesture only with menu_gesture 1" : "the left menu button opens the pause menu"); }
    cfg.menuGest = GetPrivateProfileIntW(L"gotvr", L"menu_gesture", 0, ini) != 0; { const int ms = (int)GetPrivateProfileIntW(L"gotvr", L"menu_gesture_hold_ms", 2000, ini); cfg.menuGestMs = ms < 300 ? 300 : ms > 10000 ? 10000 : ms; }   // [gotvr], where the launcher writes it; off unless menu_gesture=1
    logf("controls: menus - the left lower button (Quest X) sends mask 0x%08x, the upper (Quest Y) 0x%08x (menu_left_primary / menu_left_secondary) | the pause menu by the left trigger + the left upper button (Quest Y) held %d ms with nothing in your hands: %s (menu_gesture)", cfg.menuLPrimary.m, cfg.menuLSecondary.m, cfg.menuGestMs, cfg.menuGest ? "ON" : "off");
    str("gesture_indicator", "0", b, 128);   /* 0.18.20 owner: "remove the test hud that appears when raising hands" */ cfg.debugOverlay = atoi(b) != 0;
}
// ---------- state ----------
// 0.18.1 (BUG-73: "the snap turn turns a little, waits a second, then turns more"): 0.18.0 drove the game's own camera turn with
// the right stick and held the view until it landed - but the game's camera accelerates, so 30 degrees took most of a second
// and the hold was a frame late. Now the TURN IS OURS (playbook ch03: VR owns snap/smooth turn): yawOff is the view's yaw
// relative to the game camera, a snap changes it at once (one seamless snap), the left stick is rotated by it so "forward" is
// where you look, and in the background the right stick turns the game camera after it while every degree the camera turns
// comes off yawOff - the view never moves during the catch-up, and the game camera (aim, lock-on, assassination targets)
// ends up facing your way again.
struct Snap { bool on = false; float start = 0, want = 0; u64 t0 = 0; };
static std::atomic<float> gameYaw{0}; static std::atomic<int> gameYawOk{0};   // the game camera's own yaw (hSlot43, game thread)
// 0.18.17 (owner: "the movement directions are screwed up with this animation change. Let's have forward be set to the headset's
// forward every time a snap turn is made, and once at the beginning of the game / exiting any menus"): the left stick's forward is a
// WORLD yaw (moveYaw) taken from your headset's forward at those moments (hSlot43 takes it when moveCapAt is due), not the view's
// yaw without your head - looking around no longer changes which way "forward" walks, and the body faces the same way (bodyStep).
static std::atomic<float> moveYaw{0}; static std::atomic<int> moveYawOk{0}; static std::atomic<u64> moveCapAt{0}, nMoveCaps{0};
static void moveCapture(u64 delayMs) { moveCapAt = GetTickCount64() + delayMs + 1; }
// 0.18.17 (owner: "when I exit a menu, I do not have the same direction I had going into it"): the view's world yaw is kept across
// menus / theatre: saved on the way in, and on the way out the view offset is set so the view faces the same way again (the game
// camera then catches up behind it as after a snap). 0.18.16 zeroed the offset in menus instead.
static float flatViewYaw = 0; static bool flatSaved = false, wasFlat = false;
// 0.18.24 room-scale (owner: "when I move in real life, I want Jin's actual game object to move too (colliders as well), so I could physically
// dodge attacks"): the game DLL publishes how far your head is from Jin's head (world, cm) while it is safe to move him; when it is
// more than rsDeadCm and you are not using the left stick, the stick walks Jin toward your head until he is within rsStopCm. The
// game moves Jin (animation, collision, physics - his real collider), and the mod takes the distance he covered out of your head
// offset so the view stays where your head is (gotvr.cpp: the tracking reference moves with him).
static std::atomic<float> rsOff[2]; static std::atomic<u64> rsOkUntil{0}, rsDriveUntil{0}, rsBlockUntil{0}, nRsDrive{0}, nGameCamPolls{0};   /* 0.22.234 polls made in a game-camera view */ static std::atomic<float> rsDir[2], rsMag{0};
static int rsOn = 1; static float rsDeadCm = 12.0f, rsStopCm = 5.0f;
// 0.18.48 the katana's lunge (design doc: "when they do [make contact], the player's body lunges forward a bit"): the game DLL asks
// for a push of the stick toward a world yaw for a few ms (distance / sword_lunge_stick_speed); it overrides your own stick meanwhile
static std::atomic<float> lungeYaw{0}, lungeMag{1.0f}; static std::atomic<u64> lungeUntil{0}, nLunges{0};   // 0.18.84 lungeMag: the step's ease in / out
static std::atomic<u64> lastAct{0};   // 0.18.13: last time the pad sent the game anything (idle hold)
static std::atomic<u64> turnSeq{0}, turnAt{0}, l3At{0}, r3At{0}, focusAt{0};   /* 0.19.34 focusAt: the game's Focus (View / touchpad) was last held */   /* 0.19.30 l3At / r3At: stick click press edges (the crouch drop) */   /* 0.19.29 turnAt: the last snap / smooth turn (the swing filter) */   // 0.18.15: counts snap / smooth turns (the body follow squares the hips after one)
static std::atomic<u64> jumpAt{0}; static std::atomic<u64> soTryAt{0};   // 0.19.15 the last left-trigger standoff tap
// Captured-forward mode retakes the headset heading after 250 ms at rest.
// World-space movement intent is also published for diagnostics. Root travel
// must never train a persistent stick rotation (collision and animation are
// not measurements of the game's input coordinate system).
static std::atomic<float> stickWorldYaw{0}, stickMag{0}, moveFix{0}; static std::atomic<u64> stickAt{0}, nMoveFixes{0};
static std::atomic<int> padOutLX{0}, padOutLY{0}, kickNow{0}, chordNow{0}, lookZero{0};   // 29 Nov move_trace.h: the left stick the mod passes on and what is active - written in build(), read only by the trace
static std::atomic<u64> stickSampleAt{0};
#ifdef GOTVR_ISOLATED_VR_TEST
static std::atomic<u64> simDrawNeutralArmedAt{0};
static std::atomic<int> simDrawNeutralMs{0};
#endif
static std::atomic<float> headYawNow{0}, headPitchNow{0}; static std::atomic<bool> headingReset{true}; static std::atomic<int> headYawOk{0}; static std::atomic<u64> nMoveStarts{0}, nHeadMoves{0};
static view_turn::State viewTurn;
static std::atomic<u64> lookConfirmSeq{0};
static std::atomic<float> camPosW[3] = {}; static std::atomic<int> camPosOk{0}; static std::atomic<float> camFwdW[3] = {}; static std::atomic<float> camAxW[6] = {};   /* 27 Nov the game camera's other two axes (its world rows 1 and 2) */ static std::atomic<u64> observedScout{0}, nLookSteer{0}; static std::atomic<float> lookTgtYawW{0.0f}, lookTgtPitchW{0.0f}; static std::atomic<u64> lookTgtAt{0};   /* 29 Nov the look-at target you look at: its direction from the game camera (world yaw / pitch, deg) and when it was last published (wui) */ static std::atomic<u64> bowGameAtHandAt{0}, bowGameAwayAt{0}; static std::atomic<float> bowGameAwayCm{0.0f};   /* 29 Nov the game's own animation holds / does not hold the bow at Jin's left hand (the pose job, GetTickCount64; bowApply) */
// A class-262 observation belongs to this use of mode 7. Once known, keep
// following the HMD even when every marker is off screen. Target assistance
// is short-lived and never survives a new use, menu or confirmation.
static std::atomic<u64> lookUse{1},lookTgtUse{0},lookTgtConfirm{0};
static void resetScoutUse() {
    ++lookUse; // Only observations belonging to the current use may steer it.
    lookTgtAt=0;
}
static bool scoutUse() {
    return g_jinMode.load()==7 && observedScout.load()==lookUse.load() && g_activityMode.load()==scripted_activity::None;
}
static void noteScout(const char *source, u64 use) {
    u64 prior=observedScout.load();
    if(g_jinMode.load()!=7 || use!=lookUse.load() || prior>=use)return;
    if(observedScout.compare_exchange_strong(prior,use))
        logf("WORLD UI: investigation use=%llu from %s, head follow=%d",
             (unsigned long long)use,source,cfg.lookSteer);
}
static std::atomic<u64> promptNearAt{0}; static std::atomic<u64> frozenSceneAt{0};   /* 29 Nov the game's clock stands still in first-person play (prologue_targeting_game: GetTickCount64 of its last tick there, 0 = not) */   /* 29 Nov the game shows one of its own prompts on something within reach of Jin (wui, kind 1) */   /* 27 Nov the tick the game's look-at mode was last seen up (wui: Jin's mode 7, no activity, a CInvestigateTarget marker); lookSteer steps */   /* 26 Nov the game camera's forward (its world row 0), for the investigate reticle */ static float flatCamPos[3] = {0, 0, 0}; static bool flatCamOk = false; static std::atomic<u64> nLoadFace{0};   /* 0.19.91 the game camera's world position (from the pose hook) */                                       // yaw (deg, + = left) the composed view is turned past the game camera
// Direct pickup deliberately skips the wheel. In the frozen introduction
// waiting for that wheel at release left the game without an RB press.
// Keep this relay separate from ordinary throws: the script owns the target,
// origin, inventory and outcome. A held button is one press, never a retry.
static u64 lessonKunaiUntil=0;
static unsigned lessonKunaiHands=0;
static float lessonKunaiX=0,lessonKunaiY=0;
static bool kunaiClockStopped(){
    if(!g_base)return false;
    // UI census: 22 reached zero before every forced throw, while 7 is a
    // menu and 9 a load. A generic frozen frame alone must never steer.
    const auto *scales=reinterpret_cast<const volatile float*>(g_base+RVA_CLOCK+0x84);
    return scales[22]==0.f && scales[7]>0.f && scales[9]>0.f &&
           *reinterpret_cast<const volatile float*>(g_base+RVA_CLOCK+8)==0.f;
}
static bool trackLessonKunai(const thr::Out& to){
    const unsigned held=(thrSys.h[0].held==thr::KUNAI?1u:0u)|(thrSys.h[1].held==thr::KUNAI?2u:0u);
    const bool previous=to.hand>=0 && to.hand<2 && (lessonKunaiHands & (1u<<to.hand));
    lessonKunaiHands&=held;
    if(held && kunaiClockStopped())lessonKunaiHands|=held;
    return previous;
}
static bool frozenKunaiScene(){
    const u64 at=frozenSceneAt.load(), tick=GetTickCount64();
    return at && tick>=at && tick-at<300;
}
static void releaseLessonKunai(u64 now,bool allowed,int stock,const float *headQ,const float *direction){
    if(!allowed || !stock || !g_base)return;
    // A grab that began before time stopped may still own these two
    // selection pulses. Preserve other items' pending input.
    for(auto &p:thrPr)if(p.kunaiWheel)p={};
    thrRbPendAt=thrRbPendUntil=0;thrRbReq.exchange(0);thrKAt=0;
    const int prior=thrSelected();
    if(prior!=THR_KUNAI_AMMO){
        // Same verified single-player quick-fire slot as sticky/smoke.
        // Never issue RB for a different item if the game takes ownership.
        auto *slot=reinterpret_cast<volatile LONG*>(g_base+GV_RVA(0x1CE2D44));
        if(InterlockedCompareExchange(slot,THR_KUNAI_AMMO,prior)!=prior && thrSelected()!=THR_KUNAI_AMMO){
            logf("THROW LESSON: quick-fire changed during release, no input sent");
            return;
        }
        // Retain the real selection behind a borrowed sticky/smoke slot.
        // A first unlock can have no selection: never restore an empty slot.
        const int back=gwQfRestoreAt && prior==gwQfMine ? gwQfPrev : prior;
        gwQfPrev=back;gwQfMine=THR_KUNAI_AMMO;
        gwQfRestoreAt=back>0 && back!=THR_KUNAI_AMMO ? now+1500 : 0;
    }
    // The prompt asks for left stick toward the target together with RB.
    // Convert the physical release from room space to the game's stick
    // axes once. Never feed it back into movement intent or stick history.
    lessonKunaiX=lessonKunaiY=0;
    float f[3];thr::headFwd(headQ,f);
    const float fl=std::hypot(f[0],f[2]),dl=std::hypot(direction[0],direction[2]);
    if(headYawOk.load() && gameYawOk.load() && fl>.2f && dl>.15f &&
       std::isfinite(fl+dl+headYawNow.load()+gameYaw.load())){
        lessonKunaiX=(f[0]*direction[2]-f[2]*direction[0])/(fl*dl);
        lessonKunaiY=(f[0]*direction[0]+f[2]*direction[2])/(fl*dl);
        movement_policy::rotate(lessonKunaiX,lessonKunaiY,headYawNow.load()-gameYaw.load());
    }
    lessonKunaiUntil=now+120;
    logf("THROW LESSON: native kunai requested, quick-fire %d -> %d, stock %d",prior,thrSelected(),stock);
}
static bool lessonKunaiPress(u64 now,bool allowed){
    if(!lessonKunaiUntil)return false;
    if(!allowed || now>=lessonKunaiUntil || !kunaiClockStopped() || thrSelected()!=THR_KUNAI_AMMO){
        lessonKunaiUntil=0;return false;
    }
    return true;
}
static float lastGameYaw = 0; static bool lastYawOk = false; static u64 lastPoll = 0; static std::atomic<u64> bleedUntil{0}; static bool catching = false;
static std::atomic<u64> drawnSeenAt{0}, nDrawnBleed{0}, nMoveBleed{0}; static std::atomic<float> bleedDeg{0};   /* 0.22.9 polls holding the view while moving, degrees of game-camera turn kept out of the view */
static std::atomic<float> gamePitch{0}, bowYawW{0}, bowPitchW{0}; static std::atomic<int> bowWOk{0}; static std::atomic<u64> nBowSteer{0}, nBowAnchored{0}; static float bowPitchSign = 1.0f;   /* 0.19.64 the game camera aimed along the bow */   /* 0.19.63 the game's sword drawn (set by gotvr each katana frame) */
static Snap snap; static bool everActive = false; static u32 packet = 1; static XINPUT_GAMEPAD last{}; static bool turnArmed = true;
struct Wheel { bool open = false, used = false; int sel = -1; u64 tapUntil = 0, tapStart = 0; u32 tapMask = 0; };
// 0.18.28 a chord requested by the game DLL (the katana draw asks the game to draw / sheathe: touchpad swipe right = hold D-pad right +
// flick the right stick right on PC), played by build() in order like a wheel option
static u64 kickAt = 0, flatFrom = 0; static bool kickFirst = true; static std::atomic<u64> nKicks{0};   // 0.18.30 the start-up turn kick
// 0.18.54 cbt_assist=1 ONLY (off by default; owner: no attack animations in VR - kept as a setting to compare): the game's own attack
// button pressed for a moment so Jin's attack plays when the katana's blow lands (bypasses blockMask; also works in flat play)
static std::atomic<u32> forceMask{0}; static std::atomic<u64> forceUntil{0}, nForced{0};
static std::atomic<u64> forceFrom{0}, guardButtonUntil{0}, guardButtonReadUntil{0};
// 0.18.63 (review): one slot - a new press of the same button never cuts an active one short (the keep-drawn tap inside a block's
// guard hold), and forcePressFresh releases a held button for gapMs first so the game sees a NEW press (a parry right after a block)
static bool forceActive(u32 m, u64 now) { return (forceMask.load() & m) && now >= forceFrom.load() && now < forceUntil.load(); }
static u32 forcedButtons(u64 now,u64 guardEnd) {
    if (now<forceUntil.load()) return now>=forceFrom.load() ? forceMask.load() : 0u;
    return now<guardEnd ? (u32)XB_X : 0u;
}
static u32 forcedButtons(u64 now) { return forcedButtons(now,guardButtonUntil.load()); }
static void forcePress(u32 m, u32 ms) { const u64 now = GetTickCount64(); guardButtonUntil=0; nForced++;
    if (forceActive(m, now) && forceMask.load() == m) { if (forceUntil.load() < now + ms) forceUntil = now + ms; return; }
    forceMask = m; forceFrom = now; forceUntil = now + ms; }
static u32 forcePressFresh(u32 m, u32 ms, u32 gapMs) { const u64 now = GetTickCount64(); guardButtonUntil=0; nForced++;
    if (!forceActive(m, now)) { forceMask = m; forceFrom = now; forceUntil = now + ms; return 0; }
    forceMask = m; forceFrom = now + gapMs; forceUntil = now + gapMs + ms; return gapMs; }
static std::atomic<u32> blockMask{0}; static std::atomic<u64> nBlocked{0};   // 0.18.29: pad buttons held off (the game's sword attacks while the physical katana is in hand)
// Metadata in the same publication as the mask. Only the physical challenge
// may pass while the right hand rests on the adult sword's sheathed hilt.
static std::atomic<bool> sheathTriggerReserved{false};
constexpr u32 standoffAtSheathedHilt = 1u << 31;
static input_context::StandoffTrigger standoffTrigger;
static u64 chordTurnAt = 0;   // 0.18.72
static bool chordNeedsTurnKick = false;  // captured with the chord, not a later external mask
static std::atomic<u32> extReqMask{0}; static std::atomic<u64> extReqSeq{0}, nExt{0}; static u64 extSeen = 0, extStart = 0, extUntil = 0; static u32 extMask = 0;
static void requestChord(u32 m) { extReqMask = m; extReqSeq++; }
static Wheel wheel; static u64 gestUntil[2] = {0, 0}, gestStart[2] = {0, 0}; static u32 gestMask[2] = {0, 0}; static bool trigWas[2] = {false, false}, atHeadWas[2] = {false, false}, trigFist[2] = {false, false}; static u64 nFistHeld = 0, trigFrom[2] = {0, 0};
static u32 prevBtn[2] = {0, 0};
// 0.18.7: buttons + a stick flick are played the way a player does it - buttons first (D-pad right = the PC port's touchpad
// modifier), the stick 120 ms later and released 30 ms before the buttons (0.18.6 did this for gestures; now also wheel options)
static void applyStaged(u32 m, u64 start, u64 until, u64 now, XINPUT_GAMEPAD &g);
static std::atomic<u64> nPolls{0}, nActive{0}, nStale{0}, nSnaps{0}, nWheelOpen{0}, nWheelPick{0}, nGest{0}, nHud{0}; static std::atomic<int> rumbleMax{0};
static u64 (*nowMs)() = GetTickCount64;   // self-test clock
static void lunge(float worldYawDeg, u32 ms, float mag = 1.0f) { lungeYaw = worldYawDeg; lungeMag = mag; lungeUntil = nowMs() + ms; nLunges++; }
static void hudToggle();                  // defined with the UI code
static void alignViewToGame();
static bool downForIronWill();
static bool gameplayFacingReady();
static std::atomic<bool> sceneFacingPending{false};
static void recenterView();               // 0.18.7: the wheel's "Recenter view" (= F11), defined with the hotkeys
static void animHold(int shortHold);       // 0.18.9: the game's animation owns Jin's arms (flute until you move / dodge; takedown / quick attack 2.5 s)
static void animMoved();                   // 0.18.9: you moved or dodged: a flute hold ends
static float contactLevelAt(int h, u64 now);
static void pulse(int h, float amp, u32 ms, bool keepCoveringPulse=false, bool freshContact=false, bool collisionOnly=false, bool *published=nullptr, bool confirmedHit=false) {
    if(published)*published=false;
    if (!S || h<0 || h>1) return;
    const u64 now=nowMs();const float level=fmaxf(amp,contactLevelAt(h,now));
    static SRWLOCK writers[2]={SRWLOCK_INIT,SRWLOCK_INIT};
    AcquireSRWLockExclusive(&writers[h]);
    auto &clock=S->pulseClock[h];
    const bool protecting=(u32(clock.sequence)&0x40000000u)!=0;
    if ((keepCoveringPulse || protecting) && S->hapPulseSeq[h]) {
        const u32 age=(u32)nowMs()-clock.issuedMs;
        const u32 duration=S->hapPulseMs[h];
        // An incidental weapon crossing on an already resolved strike must not
        // replace the stronger, longer contact pulse already reaching this hand.
        if (age<duration && (((collisionOnly || protecting) && S->hapPulseAmp[h]>amp) ||
            (S->hapPulseAmp[h]>=level && ms<=duration-age))) {
            ReleaseSRWLockExclusive(&writers[h]);
            return;
        }
    }
    gvWriteBegin(&clock.sequence);
    S->hapPulseAmp[h]=level;S->hapPulseMs[h]=ms;clock.issuedMs=(u32)now;
    InterlockedIncrement(&S->hapPulseSeq[h]);
    gvPulseWriteEnd(&clock.sequence,freshContact && level==amp,confirmedHit);
    if(published)*published=true;
    ReleaseSRWLockExclusive(&writers[h]);
}
// 0.22.112 (owner: "there was no left controller rumble when shooting the bowgun"): the host plays a one-shot pulse, but from the next frame on it plays the
// game's rumble level for that hand instead - the game's own shot rumble (a weak level on the low motor = the left hand) took the pulse over, and when
// that level fell to nothing the host stopped the hand, the pulse with it. A held pulse also lifts the hand's LEVEL to amp for ms, so the host keeps it
// going whatever the game's rumble does; after ms the hand goes back to the game's level
static float gameLv[2] = {0.0f, 0.0f}; static float holdAmp[2] = {0.0f, 0.0f}; static u64 holdUntil[2] = {0, 0}; static std::atomic<u64> nHeldPulses{0};
static inline float hapMix(float game, float hold, bool holding) { return holding && hold > game ? hold : game; }
// Pickup feedback has its own short floor, so pouch-hover/tension pulses cannot erase it.
static float grabAmp[2] = {}; static u64 grabUntil[2] = {};
// Collision producers publish accepted contacts, once per fresh body tick.
// They do not write the OpenXR mailbox from an animation/physics worker.
static SRWLOCK contactFeedbackLock = SRWLOCK_INIT;
static contact_feedback::BatchGate contactGate[2];
static contact_feedback::Envelope contactPending[2], contactFloor[2], contactScrape[2];
static bool contactCancel[2]={};
static float contactLevelAt(int h, u64 now) {
    AcquireSRWLockShared(&contactFeedbackLock);
    const float level=fmaxf(contactFloor[h].level(now),contactScrape[h].level(now));
    ReleaseSRWLockShared(&contactFeedbackLock);
    return level;
}
static void contactFeedbackFrame(int h, u64 now, u64 epoch, bool enabled, bool valid,
                                 const contact_feedback::Contact *contacts, unsigned count, u64 poseTimeNs=0,
                                 void (*onImpact)(int,const contact_feedback::ImpactSound &,u64)=nullptr) {
    if (h<0 || h>1) return;
    AcquireSRWLockExclusive(&contactFeedbackLock);
    const auto &g=contactGate[h];
    // Pose time identifies physical contact. The shared motor mailbox uses host uptime.
    const u64 sampleNs=poseTimeNs?poseTimeNs:now*1000000ull;
    const bool interrupted=!enabled || !valid || g.discontinuous(sampleNs,epoch);
    const bool repeated=!interrupted && sampleNs==g.sampleNs;
    contact_feedback::ImpactSound sound,secondSound;
    const auto p=contactGate[h].stepAt(sampleNs,epoch,enabled,valid,contacts,count,1.f,
                                       onImpact?&sound:nullptr,onImpact?&secondSound:nullptr);
    if (repeated && g.have) { ReleaseSRWLockExclusive(&contactFeedbackLock); return; }
    if (interrupted || !contactGate[h].have) { contactPending[h].reset(); contactCancel[h]=true; }
    else contactPending[h].add(now,p);
    const float slide=contact_feedback::motorScrape(contactGate[h].scrape);
    contactScrape[h].reset();
    if (!interrupted && slide>0) contactScrape[h].add(now,{slide,50});
    ReleaseSRWLockExclusive(&contactFeedbackLock);
    if (onImpact && !interrupted) {
        if(sound.surface)onImpact(h,sound,now);
        if(secondSound.surface)onImpact(h,secondSound,now);
    }
}
static float hapLevelAt(int h, u64 now) {
    const float ordinary = hapMix(gameLv[h], holdAmp[h], holdUntil[h] && now < holdUntil[h]);
    const float pickup=hapMix(ordinary, grabAmp[h], grabUntil[h] && now < grabUntil[h]);
    return fmaxf(pickup,contactLevelAt(h,now));
}
static void contactFeedbackTick(u64 now, const bool allowed[2]) {
    contact_feedback::Pulse p[2]; bool refresh[2],fresh[2];
    AcquireSRWLockExclusive(&contactFeedbackLock);
    for (int h=0;h<2;++h) {
        if (!allowed[h]) { contactGate[h].reset(); contactPending[h].reset(); }
        static bool wasSliding[2]{};
        if (!allowed[h]) contactScrape[h].reset();
        const bool sliding=contactScrape[h].level(now)>0;
        fresh[h]=now>=contactPending[h].began && now-contactPending[h].began<=12;
        p[h]=contactPending[h].takeImpact(now);
        refresh[h]=wasSliding[h] || sliding || contactFloor[h].until!=0 || p[h].milliseconds;
        wasSliding[h]=sliding;
        if (contactCancel[h] || !allowed[h] || !contactFloor[h].level(now)) contactFloor[h].reset();
        contactCancel[h]=false;
        if (allowed[h]) contactFloor[h].add(now,p[h]);
    }
    ReleaseSRWLockExclusive(&contactFeedbackLock);
    for (int h=0;h<2;++h) {
        if (!refresh[h]) continue;
        const float level=hapLevelAt(h,now);
        // A stronger grab, combat or game rumble already covers this lower contact.
        // Keep its original sequence and ending time. The independent contact floor
        // still carries the portion of the tap left after the stronger cue finishes.
        if (p[h].milliseconds && level<=p[h].amplitude)
            pulse(h,p[h].amplitude,p[h].milliseconds,true,fresh[h],true);
        if (S) S->hapLevel[h]=level;
    }
}
// 23 Nov (owner: "Dont let the rumble of charging a heavy stop the rumble from hitting an enemy"): there is ONE held pulse per hand, and the newest one
// replaced it whatever its strength - the heavy charge's cue (weak, sent while you charge) arriving a tick after the hit's rumble (full) cut the hit's
// rumble down to the cue. A held pulse that is still playing is no longer replaced by a WEAKER one: the weaker one waits, and plays what is left of its
// own time when the stronger one ends (hapHoldTick). A stronger or equal one replaces it at once, as before.
static float heldNextAmp[2] = {0.0f, 0.0f}; static u64 heldNextUntil[2] = {0, 0}; static std::atomic<u64> nHeldWaited{0};
static void pulseHeld(int h, float amp, u32 ms,bool *published=nullptr,bool confirmedHit=false) { if(published)*published=false; if (h < 0 || h > 1) return; const u64 t = nowMs();
    if (holdUntil[h] && t < holdUntil[h] && (amp < holdAmp[h] ||
        (confirmedHit && amp==holdAmp[h] && t+ms<=holdUntil[h]))) { if (t + ms > holdUntil[h] && (!heldNextUntil[h] || t + ms > heldNextUntil[h] || amp > heldNextAmp[h])) { heldNextAmp[h] = amp; heldNextUntil[h] = t + ms; } nHeldWaited++; nHeldPulses++; return; }
    heldNextUntil[h] = 0; pulse(h, amp, ms,false,false,false,published,confirmedHit); holdAmp[h] = amp; holdUntil[h] = t + ms; if (S) S->hapLevel[h] = hapLevelAt(h, t); nHeldPulses++; }
static void pulseGrab(int h, float amp, u32 ms) { if (h < 0 || h > 1) return; amp = 1.0f; if (ms < 120) ms = 120; grabAmp[h] = amp; grabUntil[h] = nowMs() + ms; pulseHeld(h, amp, ms); }
static inline float blowLeftHum(float breath) { const float b = breath < 0 ? 0.0f : breath > 1 ? 1.0f : breath; return 0.18f + 0.32f * b; }   // 0.22.113 the left hand while the breath is held
static void hapHoldTick(u64 now) { for (int h = 0; h < 2; h++) {
    const bool refresh = holdUntil[h] || grabUntil[h];
    if (holdUntil[h] && now >= holdUntil[h]) { holdUntil[h] = 0;
        if (heldNextUntil[h] > now + 5) { const u64 nu = heldNextUntil[h]; const float na = heldNextAmp[h]; heldNextUntil[h] = 0; pulse(h, na, (u32)(nu - now)); holdAmp[h] = na; holdUntil[h] = nu; }   /* 23 Nov the weaker held pulse that waited */
        else heldNextUntil[h] = 0; }
    if (grabUntil[h] && now >= grabUntil[h]) grabUntil[h] = 0;
    if (refresh && S) S->hapLevel[h] = hapLevelAt(h, now);
} }
static float wrap180(float a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
// 0.18.12 (owner: "after snap turning, the camera fights back and forth a tiny bit"): the turn the game camera made while catching up
// came off the view offset only at the NEXT controller poll (input thread), but the view is composed from the game camera of THIS
// tick (game thread): for a frame or two the view had the camera's new yaw plus the old offset - a small overshoot, then back.
// The offset (viewHold) is now the one authority, changed atomically by both threads, and the game camera's turn comes off it in
// the same render-camera update that sees the turn: the composed view does not move at all while the game camera catches up.
static void holdAdd(float d) { viewTurn.add(d,false); }
// The camera's compensation and the player's accumulated turn are read and
// changed as one lock-free value. The old bounded seqlock retry fell back to two
// independent reads, exposing a half-applied turn if its writer was preempted.
static void userTurn(float d) { viewTurn.add(d,true); }
static void turnSnapshot(float &hold, float &turn) {
    const auto value=viewTurn.read();hold=value.hold;turn=value.turn;
}
static void gameTick(float gy) {   // game thread, every render-camera update of CAM-A
    if (lastYawOk && nowMs() < bleedUntil.load() && !g_mythStandoff.load() && !activityBody()) { const float d = wrap180(gy - lastGameYaw); if (d != 0.0f) { holdAdd(-d); bleedDeg = bleedDeg.load() + fabsf(d); } }   /* 0.19.29 not in a standoff: its circling camera is not the view */
    lastGameYaw = gy; lastYawOk = true; gameYaw = gy; gameYawOk = 1;
}
static void radial(const float in[2], float dz, float out[2]) {   // playbook ch03: one radial deadzone, rescale, keep the angle, clamp to 1
    const float r = sqrtf(in[0] * in[0] + in[1] * in[1]); if (r <= dz || r < 1e-6f) { out[0] = out[1] = 0; return; }
    float k = (r - dz) / (1 - dz); if (k > 1) k = 1; out[0] = in[0] / r * k; out[1] = in[1] / r * k;
}
static SHORT axis(float v) { v = v < -1 ? -1 : v > 1 ? 1 : v; return (SHORT)(v * 32767.0f); }
static float dist(const float *a, const float *b) { const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); }
// Apply an output mask onto a pad state (held while the control is held).
static void apply(u32 m, XINPUT_GAMEPAD &g, float analog);
static void applyStaged(u32 m, u64 start, u64 until, u64 now, XINPUT_GAMEPAD &g) {
    const u32 STK = OX_RSU | OX_RSD | OX_RSL | OX_RSR | OX_LSU | OX_LSD | OX_LSL | OX_LSR;
    if ((m & STK) && (m & ~STK) && (now < start + 120 || now + 30 >= until)) m &= ~STK;
    apply(m, g, 1.0f);
}
static void apply(u32 m, XINPUT_GAMEPAD &g, float analog = 1.0f) {
    g.wButtons |= (WORD)(m & 0xFFFF);
    if (m & OX_LT) g.bLeftTrigger = (BYTE)fmaxf((float)g.bLeftTrigger, analog * 255.0f);
    if (m & OX_RT) g.bRightTrigger = (BYTE)fmaxf((float)g.bRightTrigger, analog * 255.0f);
    if (m & OX_RSU) g.sThumbRY = 32767; if (m & OX_RSD) g.sThumbRY = -32767; if (m & OX_RSL) g.sThumbRX = -32767; if (m & OX_RSR) g.sThumbRX = 32767;
    if (m & OX_LSU) g.sThumbLY = 32767; if (m & OX_LSD) g.sThumbLY = -32767; if (m & OX_LSL) g.sThumbLX = -32767; if (m & OX_LSR) g.sThumbLX = 32767;
}
// 0.18.1 overlay for GoTVRHost (shared block v13): the item wheel at the hand and, while testing, the head-gesture indicator
static void ovGesture(int h, const char *name) { if (!S) return; gvWriteBegin(&S->ovSeq); strncpy(S->ovGestName[h], name, sizeof S->ovGestName[h] - 1); S->ovGestSeq[h]++; gvWriteEnd(&S->ovSeq); }
static void ovPublish(const bool atHead[2], bool gameplay, int wheelHand = 0) {
    if (!S) return;
    gvWriteBegin(&S->ovSeq);
    S->ovDebug = cfg.debugOverlay && gameplay ? 1u : 0u; S->ovAtHead = gameplay ? ((atHead[0] ? 1u : 0u) | (atHead[1] ? 2u : 0u)) : 0u;
    S->ovWheelOpen = gameplay && wheel.open ? 1u : 0u; S->ovWheelSel = wheel.sel; S->ovWheelN = (u32)cfg.nWheel; S->ovWheelHand = wheelHand < 0 ? 0 : wheelHand;
    for (int i = 0; i < cfg.nWheel && i < 8; i++) { strncpy(S->ovWheelName[i], cfg.wheelName[i], sizeof S->ovWheelName[i] - 1); S->ovWheelName[i][sizeof S->ovWheelName[i] - 1] = 0; }
    gvWriteEnd(&S->ovSeq);
}
// 0.22.121 CHAIN ASSASSINATION (owner: "if there is an option for chain assassinating, have the assassinate button always do that"): the game chains the
// next assassination on Triangle. A labelled opener and the native post-kill target selection have different signals.
static std::atomic<u64> lSecAt{0}, chainUntil{0}; static std::atomic<int> chainMs{3500}; static std::atomic<u64> nChainY{0};
static inline bool chainOpen(u64 now, u64 until) { return until && now < until; }
static inline u64 chainAfterKill(u64 now, u64 lastPress, int ms) { return ms > 0 && lastPress && now >= lastPress && now - lastPress < 2500 ? now + (u64)ms : 0; }
// X uses the ordinary assassination candidate. Y requires a separate native
// Chain Assassinate cue to start, including in the legacy double-tap binding.
static std::atomic<int> assnX{1}; static bool assnXHeld = false, assnYTri = false; static std::atomic<u64> nAssnX{0};   /* 0.22.246 assassinate_x (1): while the game offers an assassination the left X is the assassination (the game's X / Square) and the left Y its chain (Y / Triangle); X then neither heals nor opens the wheel */ static std::atomic<u64> assnChainPressAt{0}, assnChainTarget{0};   /* 0.22.247 the chain press (Y -> Triangle) and whom it should take: the view turns onto that enemy (gotvr.cpp, assassinate_chain_face) */ static std::atomic<int> assnWhy{0};   /* 0.22.245 a Y press that sent nothing: the game thread lists what is on the canvas (gotvr.cpp wui::assn) */ static std::atomic<u64> assnOfferUntil{0}, assnChainUntil{0}, assnPressAt{0}, assnTarget{0}, assnPressTarget{0}, nAssnY{0}, nAssnChain{0}, nAssnDouble{0}; static std::atomic<int> assnOn{1}, assnDoubleMs{450};
// A nearby hostile marker identifies a candidate, never the action on it.
// Keep cue and candidate under the same lock, rechecking at input time.
struct AssnOffers {
    u64 first=0, chain=0, held=0;
    bool following=false, selecting=false, elevated=false;
    bool xLabel=false,yLabel=false,markedBelow=false;
};
static SRWLOCK assnOfferLock=SRWLOCK_INIT;
static chain_prompt::Selection assnSelection;
static std::atomic<bool> trackingChain{false};
// The Dec 15 selector was still live 3.67 s after the opener. A fixed
// 2.5 s hold gave VR control back in slow motion. Once a labelled chain
// has a native kill AND a live selector, follow that exact action sequence
// through the last recovery. Do not claim the arms on a marker or mode alone.
static bool chainPoseConfirmed=false; // under assnOfferLock
static std::atomic<u64> chainPoseSample{0};
static bool chainOwnsPose(u64 now) {
    const u64 at=chainPoseSample.load(std::memory_order_relaxed);
    return at && now>=at && now-at<150 && g_jinMode.load()==16 && !bowHeld.load() && !manualThird();
}
static bool chainXHeld=false;
static void chainKilled(u64 victim,u64 now,u64 action,u64 launched) {
    AcquireSRWLockExclusive(&assnOfferLock);
    const bool seen=assnSelection.killed(victim,now,g_jinMode.load(),action,launched);
    ReleaseSRWLockExclusive(&assnOfferLock);
    if(seen)logf("CHAIN: native kill %p in labelled chain, waiting for game selection",(void*)victim);
}
static void tickChainSelection(u64 now,u64 modeSince,float scale,bool hidden,bool reset) {
    AcquireSRWLockExclusive(&assnOfferLock);
    const bool was=assnSelection.live;
    assnSelection.tick(now,g_jinMode.load(),modeSince,scale,hidden,reset);
    const bool active=assnSelection.live;
    if(!assnSelection.opener)chainPoseConfirmed=false;
    else if(active)chainPoseConfirmed=true;
    chainPoseSample=chainPoseConfirmed && assnSelection.entered && !hidden ? now : 0;
    trackingChain=assnSelection.opener!=0;
    ReleaseSRWLockExclusive(&assnOfferLock);
    if(was!=active)logf("CHAIN: game selection %s (scale %.3f)",active?"open":"closed",scale);
}
static bool pressChainSelection(u64 now) {
    AcquireSRWLockExclusive(&assnOfferLock);
    const bool ok=assnSelection.current(now,g_jinMode.load());
    if(ok)assnSelection.accepted=now;
    ReleaseSRWLockExclusive(&assnOfferLock);
    return ok;
}
static u64 assnOfferFrom=0;
static bool assnAnchorOnly=false; // protected by assnOfferLock, like the cue and its candidate
// A camera handoff can temporarily suspend the per-tick katana quiet flag.
// Keep the user's explicit chain-only choice at the button edge as well.
static std::atomic<bool> chainOnlyY{true};
static chain_prompt::Cue assnCue,ordinaryCue;
static u64 lowerTarget=0,lowerUntil=0;
static void clearChainPrompt() {
    AcquireSRWLockExclusive(&assnOfferLock);
    assnCue={};ordinaryCue={};lowerTarget=lowerUntil=0;
    ReleaseSRWLockExclusive(&assnOfferLock);
}
static std::atomic<u64> assnChosenTarget{0};
// X is contextual. An assassination offer anywhere on the canvas can take
// the guard helper's X, even when it names a different enemy. Only the
// automatic pulse belongs here. Physical buttons and forcePress are separate.
static std::atomic<u64> cancelledGuardEnd{0};
static bool guardCancelled(u64 end) {
    return end && cancelledGuardEnd.load()==end && guardButtonReadUntil.load()!=end;
}
static void cancelAutomaticGuardLocked(){
    const u64 end=guardButtonUntil.exchange(0);
    if(end && guardButtonReadUntil.load()!=end)cancelledGuardEnd=end;
}
static bool lowerActionLocked(u64 now){
    if(!lowerTarget || !chainOpen(now,lowerUntil))return false;
    const u64 frame=c_present.load(std::memory_order_relaxed);
    const int mode=g_jinMode.load(std::memory_order_relaxed);
    return ordinaryCue.current(now,frame,mode) || assnCue.current(now,frame,mode);
}
static void observeActions(u64 now,u64 frame,int mode,bool ordinary,bool chain){
    AcquireSRWLockExclusive(&assnOfferLock);
    if(chain && now>=assnCue.at)assnCue={now,frame,mode};
    if(ordinary && now>=ordinaryCue.at)ordinaryCue={now,frame,mode};
    if(lowerActionLocked(now))cancelAutomaticGuardLocked();
    ReleaseSRWLockExclusive(&assnOfferLock);
}
static void observeChainPrompt(u64 now,u64 frame,int mode) {
    observeActions(now,frame,mode,false,true);
}
static bool guardReservedLocked(u64 now) {
    return now<assnOfferUntil.load() || now<assnChainUntil.load() || lowerActionLocked(now);
}
static bool guardInputReserved(u64 now) {
    AcquireSRWLockShared(&assnOfferLock);
    const bool reserved=guardReservedLocked(now);
    ReleaseSRWLockShared(&assnOfferLock);
    return reserved;
}
static bool armGuardButton(u64 now,u64 end) {
    // Serialize the offer check AND publication with the UI producer.
    AcquireSRWLockShared(&assnOfferLock);
    const bool allowed=!guardReservedLocked(now);
    if(allowed) guardButtonUntil=end;
    else cancelledGuardEnd=end;
    ReleaseSRWLockShared(&assnOfferLock);
    return allowed;
}
static void publishAssnOffers(u64 first,u64 next,u64 from,u64 firstUntil,u64 nextUntil,
                              u64 lower=0,u64 until=0,bool anchorOnly=false) {
    AcquireSRWLockExclusive(&assnOfferLock);
    assnTarget=first; assnOfferUntil=firstUntil; assnAnchorOnly=anchorOnly;
    assnChainTarget=next; assnChainUntil=nextUntil; assnOfferFrom=from;
    lowerTarget=lower;lowerUntil=until;
    if(first || next || (lower && lowerActionLocked(GetTickCount64()))){
        // Stop an unconsumed press, including when an offer first appears
        // between swing detection and the next input poll. Never resurrect it.
        cancelAutomaticGuardLocked();
    }
    ReleaseSRWLockExclusive(&assnOfferLock);
}
static AssnOffers readAssnOffers(u64 now) {
    AcquireSRWLockShared(&assnOfferLock);
    const u64 pressed=assnPressAt.load(), last=assnPressTarget.load();
    AssnOffers result;
    const u64 frame=c_present.load(std::memory_order_relaxed);
    const int mode=g_jinMode.load(std::memory_order_relaxed);
    result.selecting=assnSelection.current(now,mode);
    result.markedBelow=lowerTarget && chainOpen(now,lowerUntil);
    result.xLabel=ordinaryCue.current(now,frame,mode);
    result.yLabel=assnCue.current(now,frame,mode);
    result.following=result.selecting || (pressed && now>=pressed && (now-pressed<4000 || chainOpen(now,chainUntil.load())));
    // A prompt on an unrelated interaction can happen to be near a hostile.
    // A nearest-neighbour guess needs a live native label before it may take
    // the player's X. It still reserves automatic guard X conservatively.
    if (chainOpen(now,assnOfferUntil.load()) && (!assnAnchorOnly || result.xLabel || result.yLabel))
        result.first=assnTarget.load();
    // The native air offer can have ONE marker more than 8 m below Jin.
    // Both producers run independently. Join them at the actual button edge,
    // never manufacture a Y from a target, a proximity check or a timeout.
    if(!result.first && !result.selecting && result.markedBelow && (result.xLabel || result.yLabel)){
        result.first=lowerTarget;result.elevated=true;
    }
    if (!result.selecting && result.yLabel) {
        u64 other=chainOpen(now,assnChainUntil.load()) ? assnChainTarget.load() : 0;
        if(!other && result.elevated && last!=result.first && lowerUntil>=300 &&
           lowerUntil-300>=pressed)other=result.first;
        // A press can be sampled repeatedly. Never continue it from an
        // ordinary marker once the game's specific action disappears.
        if (pressed && pressed==assnChainPressAt.load() && now>=pressed && now-pressed<100 &&
            (last==other || last==result.first)) result.held=last;
        if (result.following) {
            if (last && other && other!=last && assnOfferFrom==pressed && assnCue.at>pressed)
                result.chain=other;
        } else if (assnX.load() && result.first && assnCue.at>pressed) {
            // The game can offer the chain directly alongside ordinary X.
            result.chain=result.first;
        }
    }
    ReleaseSRWLockShared(&assnOfferLock);
    return result;
}
static std::atomic<u64> assnArmsRequested{0};
static void beginAssn(u64 target,u64 now,bool chain,bool requestArms=false) {
    AcquireSRWLockExclusive(&assnOfferLock);
    assnPressTarget=target; assnPressAt=now; lSecAt=now;
    chainPoseConfirmed=false;chainPoseSample=0;
    assnSelection.begin(chain ? target : 0,now);
    trackingChain=assnSelection.opener!=0;
    if (chain) { assnChosenTarget=target; assnChainPressAt=now; }
    assnArmsRequested=target && requestArms ? now : 0;
    ReleaseSRWLockExclusive(&assnOfferLock);
}
// Dec 15: a rejected X during a dodge previously suppressed VR arms for
// 2.5 s. Mode 16 also covers dodges, parries and draws. Only a *new* native
// hero launch can consume the pending opener. Ordinary launches in the
// traces started 0-109 ms after X. The 9d48 variant also opens chains.
// Require an actual chain press for the Dec 15 Y-only e132 variant.
static constexpr u64 kAssassinationAction=0xA2B5F396F68702C2ull;
static void assassinationLaunch(u64 id,u64 now) {
    u64 at=assnArmsRequested.load();
    if(!at || now<at)return;
    if(now-at>500){
        if(assnArmsRequested.compare_exchange_strong(at,0))
            logf("ASSN: no takedown launch for press %llu, VR arms retained",(unsigned long long)at);
        return;
    }
    const bool chainStart=at==assnChainPressAt.load() && chain_prompt::openerAction(id);
    if(!chainStart && id!=kAssassinationAction && id!=0x08d8c77cee5bda6fULL && id!=0x9d4803325e4956beULL)return;
    if(!assnArmsRequested.compare_exchange_strong(at,0))return;
    if(bowHeld.load() || manualThird())return;
    if(chainStart) {
        // This is an action-scoped hold. A fixed timeout would relinquish
        // a slow selector too soon or keep VR arms disabled after a cancel.
        AcquireSRWLockExclusive(&assnOfferLock);
        const bool current=assnSelection.opener==at;
        if(current) { chainPoseConfirmed=true;chainPoseSample=now; }
        ReleaseSRWLockExclusive(&assnOfferLock);
        if(!current)return;
    } else animHold(1);
    logf("ASSN: native action %016llx after %llu ms, animation owns arms",
         (unsigned long long)id,(unsigned long long)(now-at));
}
struct AssnY { u64 lastAssn = 0, wantUntil = 0, pulseUntil = 0, nextPulse = 0; int pulses = 0, cur = 0; bool dbl = false, pulsed = false;
    // one pad build: down / edge = the left Y; offer / chain = what the game offers now. Returns 0 nothing of its own, 1 the assassination (the button's usual output), 2 Triangle
    int step(bool down, bool edge, bool offer, bool chain, u64 now, int dblMs) { dbl = false; pulsed = false;
        if (edge) { const bool second = lastAssn && dblMs > 0 && now - lastAssn <= (u64)dblMs;
            if (chain) cur = 2; else if (offer) { cur = 1; if (second) { wantUntil = lastAssn + 4000; dbl = true; } else lastAssn = now; } else { cur = 0; if (second) { wantUntil = lastAssn + 4000; dbl = true; } } }
        if (!down || (cur==1 && !offer) || (cur==2 && !chain)) cur=0;
        if (!chain) pulseUntil=0;
        if (wantUntil) { if (now >= wantUntil || (pulses > 0 && now >= pulseUntil && (!chain || pulses >= 3))) { wantUntil = 0; pulses = 0; nextPulse = 0; }
            else if (chain && now >= nextPulse && pulses < 3) { pulseUntil = now + 150; nextPulse = now + 450; pulses++; pulsed = true; } }
        return now < pulseUntil ? 2 : cur; } };
// 0.22.120 an input in the flat mapping counts only once it was let go since that context began (enter: the first frame of it); on / off: press / release
static inline bool flatArm(bool &armed, bool enter, float v, float on, float off) { if (enter) armed = v < off; else if (v < off) armed = true; return armed && v > on; }
static bool *flatArmReset = nullptr;
static bool wheelPrevious = false; static u64 wheelPressedAt = 0;
static bool wheelNeedsRelease = false;
static u64 actionStickUntil = 0;
static bool actionStickBusy(u64 now) { return now < wheel.tapUntil || now < gestUntil[0] || now < gestUntil[1] || now < extUntil || now < actionStickUntil; }
static void cancelContextActions() {
    wheel = Wheel{}; wheelPrevious = false; wheelPressedAt = 0; wheelNeedsRelease = true;
    extSeen = extReqSeq.load(); extUntil = extStart = 0; extMask = 0;
    for (int h=0;h<2;++h) { gestUntil[h]=0; gestMask[h]=0; }
    chordTurnAt = 0; kickAt = 0; actionStickUntil = 0;
}
// Final output arbitration: ranged-selection D-pad added late in build must
// never combine with camera steering to impersonate a touchpad swipe.
static void finishActionStick(XINPUT_GAMEPAD &g, u64 now, bool earlyRight=false) {
    u32 mask=0; u64 start=0, until=0;
    auto choose=[&](u32 m,u64 a,u64 b) { if(now<b && (m&XB_RIGHT)) { mask=m;start=a;until=b; } };
    choose(wheel.tapMask,wheel.tapStart,wheel.tapUntil);
    for(int h=0;h<2;++h) choose(gestMask[h],gestStart[h],gestUntil[h]);
    choose(extMask,extStart,extUntil);
    // The action wheel shares Right with ranged selection. Gear can take
    // over *after* a swipe has begun, even during its 120 ms neutral lead.
    // Preserve any new Right supplied by gear and retire the old swipe.
    const auto swipe=[](u32 m){return (m&XB_RIGHT)&&(m&(OX_RSU|OX_RSD|OX_RSL|OX_RSR));};
    const bool gear=bowHeld.load() || gwFreezeView.load() || (g.wButtons&(XB_LEFT|XB_UP|XB_DOWN)) ||
                    (earlyRight && (g.wButtons&XB_RIGHT)) || (earlyRight && g.bLeftTrigger>=128);
    if(swipe(mask) && gear){
        if(now<extUntil && swipe(extMask)){
            u64 owned=extUntil+300;
            bleedUntil.compare_exchange_strong(owned,now);
            extUntil=extStart=chordTurnAt=0; extMask=0;
        }
        if(now<wheel.tapUntil && swipe(wheel.tapMask)) wheel.tapUntil=0;
        for(int h=0;h<2;++h) if(now<gestUntil[h] && swipe(gestMask[h])) gestMask[h]=0;
        g.sThumbRX=g.sThumbRY=0;
        actionStickUntil=now+150;
        static unsigned cancels=0;
        if(++cancels<=12 || cancels%64==0)
            logf("ACTION INPUT: released swipe %08x at %llu ms for equipment, buttons %04x LT %u",mask,
                 (unsigned long long)(now>=start?now-start:0),unsigned(g.wButtons),unsigned(g.bLeftTrigger));
        return;
    }
    if(earlyRight)g.wButtons|=XB_RIGHT;
    if(g.wButtons&XB_RIGHT) {
        g.sThumbRX=g.sThumbRY=0;
        if(mask) { XINPUT_GAMEPAD action{};applyStaged(mask,start,until,now,action);g.sThumbRX=action.sThumbRX;g.sThumbRY=action.sThumbRY; }
        actionStickUntil=now+150;
    } else if(now<actionStickUntil) g.sThumbRX=g.sThumbRY=0;
}
// One evaluation of the VR pad. ctxFlat = theatre / menu (plain pad semantics).
// An available device remains connected with neutral controls while input is not live.
// Device presence cannot depend on a first focused input poll: the game may
// stop querying a disconnected user before the host finishes starting. Publish
// a neutral configured VR pad immediately; focus/tracking still govern actions.
static std::atomic<u64> promptVrAct{0};
static u32 promptAxes(float x,float y) {
    return (x>.45f?1u:0)|(x<-.45f?2u:0)|(y>.45f?4u:0)|(y<-.45f?8u:0);
}
static void promptHandActivity(const GvHand (&hands)[2],u64 now) {
    static std::atomic<u64> previous[2]{};
    for(int h=0;h<2;++h){
        const auto& hand=hands[h];
        const u64 bits=(hand.buttons&(0xffff0000u|GV_BTN_PRIMARY|GV_BTN_SECONDARY|GV_BTN_STICK|GV_BTN_MENU)) |
            (u64(promptAxes(hand.stick[0],hand.stick[1]))<<32) | ((hand.trigger>.45f?1ull:0ull)<<36) |
            ((hand.squeeze>.65f?1ull:0ull)<<37);
        if(bits&~previous[h].exchange(bits,std::memory_order_relaxed))promptVrAct.store(now,std::memory_order_relaxed);
    }
}
static bool padPresent(){return everActive || (cfg.enabled && g_cfg.xr==4 && !g_playFlat);}
static manual_third_person::Hold cameraHold;
static manual_third_person::MenuChord padMenu;
static menu_gesture::Cinematic cinematicMenu;
static input_context::HorseCharge horseCharge;
static ride_reins::Reins rideReins;   // this thread only
static ride_reins::RightPress rightReinPress;
static void dropReins(){rideReins.drop();rightReinPress={};rightReinOffer.store(0);reinHeld.store(0,std::memory_order_relaxed);}
static menu_gesture::Hold mg;
// A camera cut may own the rendered view while a native question owns input.
// These predicates exclude real menus, paused frames and manual third person.
struct ChoicePad {
    enum Kind { Other, Haiku, Spring };
    static Kind current(){
        if(haikuChoiceInput())return Haiku;
        return springChoiceInput()?Spring:Other;
    }
    Kind previous=Other;
    bool interrupted=false,centered=false;
    u32 origin=0;
    float head[2]{},camera[2]{};
    bool turned[2]{};
    void interrupt(){interrupted=true;centered=false;}
    bool transition(Kind next){
        const bool changed=next!=previous || (interrupted && next!=Other);
        interrupted=false;previous=next;
        if(changed)centered=false;
        return changed;
    }
    // Compatibility path for builds without the direct haiku picker. Keep
    // each axis neutral through the entrance shot until the player turns.
    void fallback(XINPUT_GAMEPAD &g,const float q[4],bool tracked,u32 recenter){
        // The composed gaze includes camera motion. Take OpenXR LOCAL
        // forward from this input sample so catch-up can reach neutral.
        const float c[2]={gameYaw.load(),gamePitch.load()};
        const float x=q[0],y=q[1],z=q[2],w=q[3],norm=x*x+y*y+z*z+w*w;
        if(!tracked || !gameYawOk.load() || !(norm>.98f && norm<1.02f) ||
           !std::isfinite(c[0]+c[1])){
            centered=false;return;
        }
        const float left=2.f*(x*z+w*y),up=2.f*(w*x-y*z),forward=norm-2.f*(x*x+y*y);
        const float horizontal=sqrtf(left*left+forward*forward);
        if(horizontal<.1f){centered=false;return;}
        const float h[2]={atan2f(left,forward)*57.2957795f,atan2f(up,horizontal)*57.2957795f};
        if(!centered || origin!=recenter){
            centered=true;origin=recenter;
            for(int i=0;i<2;++i){head[i]=h[i];camera[i]=c[i];turned[i]=false;}
            return;
        }
        auto steer=[&](int i){
            const float delta=wrap180(h[i]-head[i]);
            if(!turned[i] && fabsf(delta)<1.5f){camera[i]=c[i];return 0.f;}
            turned[i]=true;
            const float output=scripted_activity::gazeAxis(wrap180(delta-(c[i]-camera[i])));
            // The game ignores the middle 20 of its 127 stick units.
            return output==0.f?0.f:copysignf(fmaxf(.22f,fabsf(output)),output);
        };
        g.sThumbRX=axis(-steer(0));
        g.sThumbRY=axis(steer(1)*bowPitchSign);
    }
};
static ChoicePad choicePad;
// Applied after the stronger-stick merge so a connected pad cannot steer a
// gaze choice. Preserve all face keys, triggers and ordinary pad semantics.
static inline void filterChoiceSticks(XINPUT_GAMEPAD &g,const XINPUT_GAMEPAD &v){
    const auto choice=ChoicePad::current();
    if(choice==ChoicePad::Other)return;
    const bool fallback=choice==ChoicePad::Haiku && choicePad.previous==choice && choicePad.centered && !haikuGazeInput();
    g.sThumbLX=g.sThumbLY=0;
    g.sThumbRX=fallback?v.sThumbRX:0;
    g.sThumbRY=fallback?v.sThumbRY:0;
}
// Both the regular mapper and an already-connected native replacement must
// retire the same holds and overlays. Never synthesize a live controller
// poll to do so: the host may regain focus between the check and cleanup.
static void inactiveController(){
    choicePad.interrupt();
    standoffTrigger.interrupt(true);cameraHold.interrupt();padMenu={};horseCharge={};
    cinematicMenu.reset();mg={};lessonKunaiUntil=0;
    S->padPollMs=0;
    gvWriteBegin(&S->ovSeq);S->ovActivity=0;gvWriteEnd(&S->ovSeq);
    // The game gets no stick from us now. Its last value must not read as held.
    stickMag=0;padOutLX=0;padOutLY=0;
    headingReset=true;if(everActive)nStale++;
    snap.on=false;catching=false;if(everActive)turnArmed=false;
    cancelContextActions();
    for(int h=0;h<2;++h){trigWas[h]=trigFist[h]=atHeadWas[h]=false;trigFrom[h]=0;}
    ovPublish(atHeadWas,false);
}
static grab_zone::Pad itemGrips;
static void inactiveRecoveredController(){
    itemGrips.interrupt();
    inactiveController();
    const bool allowed[2]={false,false};
    contactFeedbackTick(nowMs(),allowed);
}
// Pad-thread state. A scene, a load or the stock selector can replace the bow
// even when the last input we sent was for a bow. Use the live, hero-owned
// attachment only while the player is actually asking for a shoulder item.
static ranged_slot::Channel rangedChannel;
static ranged_slot::Restore rangedRestore;
// A load can leave a different bow or blowgun selected even though both
// qualify as OtherHand. Preserve the explicit one-shot load selection.
static bool rangedLoadPending=false;
// Ready = actual string tension and the correct ranged slot, native RT
// still UP. Bow = a command actually sent to the game, not just a draw.
enum class ArmedRange {None,Ready,Bow,Tube};
static bow::ReleasePress bowPress;
static std::atomic<bool> releaseSolveReady{false};
static std::atomic<u64> bowReleaseAt{0};
static std::atomic<float> bowReleaseHand[3]{};
static ArmedRange drawnInput=ArmedRange::None;
struct ShoulderPoll {
    bool reached=false;
    ranged_slot::Seen seen=ranged_slot::Seen::Unknown;
    void observe(u64 now) {
        if(!rangedRestore.active)rangedRestore.startGrip();
        reached=true;
        const auto id=rangedRestore.id;
        rangedChannel.request.store(ranged_slot::Channel::pack(now,id));
        seen=rangedChannel.read(now,id);
    }
    ~ShoulderPoll() {
        if(!reached){rangedRestore.stop(rangedChannel);bowPress={};drawnInput=ArmedRange::None;}
    }
};
static bool aimedReleaseBusy(u64 now){
    return gwAt.load() && pendingThrow(0).fresh(now);
}
static bool pouchOwnsSelection(u64 now){
    return thrHeld[0].load()||thrHeld[1].load()||gwTestKind.load()>0||
           now<gwL2Until||aimedReleaseBusy(now);
}
// Bow handling: an arrow is on the string, or its draw is being undone (the last poll's bow block). The wheel button's quick press must
// not turn the bow into the blowgun then. A plain flag beside pouchOwnsSelection: item_wheel_menu_test.py compiles both spots without bow.h
static bool bowSwapBlocked=false;
// A quick release can arrive while the initial slot selection is still
// animating. Complete that selection and any last cycle BEFORE sending RT.
// Never reissue the press for a throw whose selection already finished.
static void finishAimedSelection(u64 now,int kind) {
    const bool l2=gwAimHold&&gwThrowSel;
    u64 r2=l2?now:now+gwR2LeadMs;
    if(gwSelBusy>r2)r2=gwSelBusy;
    if(gwGameSel!=kind){
        if(l2){
            const u64 face=gwSelBusy>now?gwSelBusy:now;
            thrPress(gwInfo[kind].face,face,120);
            gwSelBusy=r2=face+170;
        }else{
            const auto pl=gwSelPlan(gwGameSel,kind);
            const u64 from=gwSelBusy>now?gwSelBusy:now;
            if(pl.dLeftAt>=0)thrPress(XB_LEFT,from+u64(pl.dLeftAt),120);
            if(pl.faceAt>=0)thrPress(gwInfo[kind].face,from+u64(pl.faceAt),120);
            r2=from+560;
        }
        gwGameSel=kind;
    }
    gwSelPend=0;
    thrPress(OX_RT,r2,150);
    gwL2Until=r2+600;gwThrowSel=false;
}
static void cancelPouchSelection(u64 now){
    // Leave kunai-wheel presses and any committed release untouched.
    if(aimedReleaseBusy(now))return;
    for(auto &p:thrPr)if(!p.kunaiWheel && (p.m==XB_LEFT || p.m==XB_B ||
            p.m==XB_X || p.m==XB_Y))p={};
    gwSelBusy=gwL2Until=0;
    gwSelPend=0;
    gwThrowSel=false;
    gwGameSel=-1;
}
static bool restoreShoulder(ShoulderPoll &scope,u64 now,bool lt,bool manual,bool tube,
                            XINPUT_GAMEPAD &g,bool &earlyRight){
    if(!scope.reached){
        g.bRightTrigger=0;
        return true;
    }
    auto &r=rangedRestore;
    const auto seen=scope.seen;
    const bool mismatch=ranged_slot::wrong(seen);
    if(mismatch)gwGameSel=-1;
    if(manual)rangedLoadPending=false;
    const auto out=r.poll(now,seen,gwGameSel!=0,lt,manual,rangedLoadPending);
    if(out.completed)rangedLoadPending=false;
    if(out.confirmed || seen==ranged_slot::Seen::OtherHand)gwGameSel=0;
    const u32 dir=tube?(u32)XB_DOWN:bowLong.load()?bowLongDir:bowHalfDir;
    if(out.dpad){
        earlyRight=false;
        g.wButtons=(WORD)((g.wButtons & ~(XB_UP|XB_RIGHT|XB_DOWN|XB_LEFT))|dir);
    }
    if(out.inhibit)g.bRightTrigger=0;
    if(out.pressed){
        const u64 n=++nGwBowFix;
        if(n<=30 || n%50==0 || r.tries>1)
            logf("RANGED: shoulder %u request %u dir %x, native %s",r.id,r.tries,dir,
                 mismatch?"THROW":"unknown after load or pouch");
    }
    // The button went through, not necessarily the switch. The game may
    // replace its attachment one frame later or ignore a press entirely.
    if(out.completed && !ranged_slot::wrong(r.last))gwGameSel=0;
    if(out.confirmed)logf("RANGED: shoulder %u observed non-THROW ranged item in hand",r.id);
    if(out.exhausted)logf("RANGED: shoulder %u still has THROW, retries ended, release and re-grip",r.id);
    return out.inhibit;
}

static bool build(XINPUT_GAMEPAD &g, bool ctxFlat) {
    ShoulderPoll shoulderScope;
    static manual_third_person::CarriedHand carried[2];
    memset(&g, 0, sizeof g); nPolls++;
    if (!cfg.enabled) { choicePad.interrupt();standoffTrigger.interrupt(true);cameraHold.interrupt();padMenu={};horseCharge={};cinematicMenu.reset();return false; }
    if (!S) { choicePad.interrupt();standoffTrigger.interrupt(true);cameraHold.interrupt();padMenu={};horseCharge={};cinematicMenu.reset();return padPresent(); }
    GvHand hd[2]; GvPose head{}; u32 act = 0, hv = 0; LONG64 smp = 0; int64_t handTime=0,headTime=0;
    // The host publishes inSeq inside poseSeq. Retry the entire snapshot if
    // it advances between copies, before any filter or grip latch sees it.
    bool gotHands=false;
    u32 throwRoom=0;
    const bool gotPose=gvRead(&S->poseSeq,[&] {
        gotHands=false;
        if (!gvRead(&S->inSeq,[&] {
            act=S->inActive; hd[0]=S->hand[0]; hd[1]=S->hand[1];
            smp=S->inSamples; handTime=S->inTime;
        })) return;
        head=S->head; hv=S->poseValid; headTime=S->displayTime;
        throwRoom=(u32)S->hostRecenterSeq;
        gotHands=true;
    });
    if (!gotPose || !gotHands) { choicePad.interrupt();horseCharge={};cinematicMenu.reset();return padPresent(); }
    // An older host may still publish separately. Never grant a pickup
    // using a head from another sample or replay that squeeze on a later one.
    const bool gotHead=headTime==handTime;
    if(tutorial_trace::active()){auto &r=tutorial_trace::raw;r.valid=true;r.active=act;r.samples=(uint64_t)smp;r.readAt=GetTickCount64();
        for(int h=0;h<2;++h){r.axes[h*2]=hd[h].stick[0];r.axes[h*2+1]=hd[h].stick[1];r.buttons[h]=hd[h].buttons;}}
    GvHand physical[2]={hd[0],hd[1]};
    const auto choice=ChoicePad::current();
    const bool choiceActive=choice!=ChoicePad::Other;
    if(choiceActive)ctxFlat=false;
    static input_context::MenuRelease menuRelease;
    if(menuReleaseEnabled)for(unsigned h=0;h<2;++h)hd[h].buttons=menuRelease.filter(h,hd[h].buttons,ctxFlat,
        !ctxFlat&&wasFlat,GV_BTN_PRIMARY|GV_BTN_SECONDARY|GV_BTN_MENU|GV_BTN_STICK);
    else menuRelease={};
    if (!ctxFlat) for(int h=0;h<2;++h) relativeHand(hd[h],h);
    // 0.22.110 simulator research (near.txt "sqz H V" / "xyb B MS"): the simulator has no grip (squeeze) input and no X / Y - a hand's squeeze held at V
    // (< 0 = the controller's own) and the left hand's X (B 1) or Y (B 2) held for MS ms. Research only: nothing sets them unless near.txt does
    for (int h = 0; h < 2; h++) { const float o = simSqz[h].load(); if (o >= 0.0f) { hd[h].squeeze = o; if (o > 0.5f) hd[h].buttons |= GV_BTN_GRIP; else hd[h].buttons &= ~(u32)GV_BTN_GRIP; } }
    // 0.22.111 near.txt "swing H MS DX DY DZ": hand H moved by (DX DY DZ) m over MS ms (a throw the simulator cannot make), its grip let go 80% of the way
    { const int h = simSwH.load(); if (h == 0 || h == 1) { const u64 tn = nowMs(), t0 = simSwT0.load(); const int ms = simSwMs.load() > 0 ? simSwMs.load() : 200;
        const float t = tn <= t0 ? 0.0f : (float)(tn - t0) / (float)ms; if (t > 2.0f) simSwH = -1;
        else { const float k = t < 1.0f ? t : 1.0f; for (int a = 0; a < 3; a++) { hd[h].grip.p[a] += simSw[a].load() * k; hd[h].aim.p[a] += simSw[a].load() * k; }
            if (t >= 0.8f) { simSqz[h] = 0.0f; hd[h].squeeze = 0.0f; hd[h].buttons &= ~(u32)GV_BTN_GRIP; } } } }
    // 0.22.114 near.txt "wiggle H CM HZ S": hand H moved side to side (and half that up and down, twice as fast) CM cm at HZ for S seconds - a moving hand for
    // the held-model research (the simulator cannot move a controller smoothly)
    { const int h = simWgH.load(); const u64 tn = nowMs(); if ((h == 0 || h == 1) && tn < simWgUntil.load()) { const float t = (float)(tn - simWgT0.load()) * 0.001f, w = 6.2831853f * simWgHz.load(), a = simWgCm.load() * 0.01f;
        const float dx = a * sinf(w * t), dy = 0.5f * a * sinf(2.0f * w * t); hd[h].grip.p[0] += dx; hd[h].grip.p[1] += dy; hd[h].aim.p[0] += dx; hd[h].aim.p[1] += dy; } }
    { const u64 tn = nowMs(); if (tn < simXyUntil.load()) hd[0].buttons |= simXyBtn.load() == 2 ? GV_BTN_SECONDARY : GV_BTN_PRIMARY; }
    hapHoldTick(nowMs());   // 0.22.112 a held pulse's end: the hand back to the game's rumble
    static LONG64 lastSmp = -1; static u64 lastSmpT = 0; const u64 now = nowMs();
    const bool freshInput=smp!=lastSmp;
    if (freshInput) { lastSmp = smp; lastSmpT = now; }
    const bool live = act && now - lastSmpT < 250;   // XR-002: older than 250 ms / not focused -> neutral (but stay connected)
    static bow::SampleClock bowSamples;
    const float bowDt=bowSamples.step(live && !ctxFlat && bowOn, freshInput, handTime, now);
    if(live && freshInput)promptHandActivity(physical,now);
    if(tutorial_trace::active()){tutorial_trace::raw.live=live;tutorial_trace::raw.age=now-lastSmpT;}
    const bool childCinematic=cinematicInput();
    // Update before menus, scripted actions and button filters can turn a
    // held squeeze into a reported zero. The same poll may reach multiple
    // item machines, but no later poll can reuse a rejected edge.
    const unsigned itemPress=itemGrips.read(hd,live,freshInput,now,bowCfg.gripOn,bowCfg.gripOff);
    const bool tracked=gotHead&&hv&&(physical[0].poseValid&5)==5&&(physical[1].poseValid&5)==5;
    const bool nearHead=tracked&&dist(physical[0].grip.p,head.p)<=cfg.headM&&dist(physical[1].grip.p,head.p)<=cfg.headM;
    // Keep the camera hold across a split legacy publication without
    // counting a new sample. A 250 ms gap cancels it.
    const auto camera=live&&!gotHead ? manual_third_person::HoldResult{cameraHold.timing||cameraHold.release,false,false}
        : cameraHold.step(now,freshInput&&live,live&&tracked&&!choiceActive&&!ctxFlat&&!childCinematic&&canSwitchCamera(),
        nearHead,physical[0].trigger,physical[1].trigger);
    if(camera.consume)for(auto &hand:hd){hand.trigger=0;hand.buttons&=~(u32)GV_BTN_TRIGGER;}
    if(camera.pulse)for(int h=0;h<2;++h)pulse(h,.55f,75);
    if(!live || ctxFlat || childCinematic || manualThird() || camera.toggle)lessonKunaiUntil=0;
    if(camera.toggle){
        lessonKunaiHands=0;
        switchCamera();padMenu={};cancelContextActions();snap.on=catching=false;viewTurn.setHold(0.f);
        rsDriveUntil=lungeUntil=0;guardButtonUntil=guardButtonReadUntil=forceFrom=forceUntil=0;forceMask=0;
        headingReset=true;turnArmed=false;kickFirst=false;stickMag=0;
        sceneFacingPending=!manualThird();
        horseCharge={};cinematicMenu.reset();flatSaved=false;
        bowSys={};bowPress={};bowCancel={};bowSwapBlocked=false;bowCancelAt=0;bowNockedAt=0;thrSys={};bowHeld=0;bowDraw=0;bowArrowSt=0;bowAimOk=0;bowWOk=0;
        publishBowPose({});
        bowTapR3Until=bowTapSwUntil=bowArrowUntil=0;
        gwL2Until=gwQfRestoreAt=0;gwThrowSel=false;gwGameSel=0;gwFreezeView=0;thrHudUntil=0;
        for(unsigned h=0;h<2;++h){
            thrHeld[h]=0;prevBtn[h]=0;trigWas[h]=atHeadWas[h]=false;
            // The upper word contains Steam Frame's native XInput buttons.
            const u32 controlBits=0xffff0000u|GV_BTN_PRIMARY|GV_BTN_SECONDARY|GV_BTN_MENU|GV_BTN_STICK|GV_BTN_GRIP;
            carried[h].capture(physical[h].buttons&controlBits,physical[h].squeeze);
        }
    }
    for(unsigned h=0;h<2;++h){
        if(live&&freshInput)carried[h].observe(physical[h].buttons,physical[h].squeeze);
        hd[h].buttons&=~carried[h].buttons;physical[h].buttons&=~carried[h].buttons;
        if(carried[h].squeeze)hd[h].squeeze=physical[h].squeeze=0.f;
    }
    const bool padOnly=manualThird();
    const bool ridingNow = g_jinMode.load(std::memory_order_relaxed) == 15;
    if (!live || ctxFlat || padOnly || childCinematic || choiceActive || activityBody() || camera.consume || !cfg.ltStandoff)
        standoffTrigger.interrupt(!live || physical[0].trigger > .6f);
    if (!ridingNow || !live || ctxFlat || childCinematic || choiceActive || activityBody()) horseCharge={};
    // The same contexts let go of the reins, before their early returns. A jump does not: it only leaves mode 15 for a moment.
    const bool pairTracked = live && tracked && cfg.reinHand[0] && cfg.reinHand[1];
    reinGripOn.store(cfg.reinGrip && !padOnly ?
        (cfg.reinHand[0] ? ride_reins::LeftGrip : 0) | (cfg.reinHand[1] ? ride_reins::RightGrip : 0) |
        (pairTracked ? ride_reins::PairTracked : 0) : 0, std::memory_order_relaxed);
    if (cfg.reinGrip && (!live || ctxFlat || padOnly || childCinematic || choiceActive || activityBody())) dropReins();
    else if (cfg.reinGrip && cfg.reinHand[1]) {
        // Read the original squeeze before any later mappings. An invalid
        // pose or menu must not leave a delayed ticket for another grab.
        rightReinPress.observe(gotHead && hv && !carried[1].squeeze && (hd[1].poseValid&21u)==21u,
                               hd[1].squeeze,handTime,GetTickCount64());
    }
    struct ScenePress { const XINPUT_GAMEPAD &g; u32 raw; bool on, flat, cine; ~ScenePress() { if (on) scenePressNote(raw, flat, cine, g.wButtons); } } scenePress{g, hd[0].buttons & (u32)(GV_BTN_PRIMARY | GV_BTN_SECONDARY), live, ctxFlat, childCinematic};   // 22 Nov
    cinematicMenu.context(live&&!ctxFlat&&childCinematic,now);
    const bool contactAllowed[2]={live&&!padOnly&&!ctxFlat&&!childCinematic&&!choiceActive&&!activityBody()&&(hd[0].poseValid&5)==5,
                                  live&&!padOnly&&!ctxFlat&&!childCinematic&&!choiceActive&&!activityBody()&&(hd[1].poseValid&5)==5};
    contactFeedbackTick(now,contactAllowed);
    static vive_wand::Press wandPress[2];
    vive_wand::Click wandClick[2];
    for(int h=0;h<2;h++){
        const auto &hand=physical[h];
        const bool down=live && (hand.buttons&GV_BTN_STICK) && strstr(S->inProfile[h],"/vive_controller");
        wandClick[h]=wandPress[h].update(down,h==0 && (hand.buttons&GV_BTN_GRIP),hand.stick[0],hand.stick[1]);
    }
    if (!live) { inactiveController(); return padPresent(); }
    if (ctxFlat) headingReset = true;
    everActive = true; nActive++;
    S->padPollMs = static_cast<LONG64>(now);
    if(padOnly){
        choicePad.interrupt();
        // Use the unmodified controller samples. Touch gestures and head-relative
        // locomotion have no ownership of the native gamepad in this view.
        float lx=physical[0].stick[0],ly=physical[0].stick[1];
        for(unsigned h=0;h<2;++h){
            const auto &hand=physical[h];const u32 buttons=hand.buttons;
            const bool wmrMenu=h==0 && strstr(S->inProfile[h],"/microsoft/motion_controller") && (buttons&GV_BTN_STICK) && (buttons&GV_BTN_GRIP);
            const bool chord=wandClick[h]==vive_wand::Click::menu||wmrMenu;
            const bool center=wandClick[h]==vive_wand::Click::centre;
            // Profiles wake and change independently. A missing opposite
            // controller must not turn Frame X/Y into B or D-pad into X/Y.
            if(buttons&GV_BTN_FRAME_PAD){
                if(!h)padMenu={}; // Drop any left-hand chord from a previous profile.
                g.wButtons|=(WORD)(buttons>>16);
            }
            else{
                const bool primary=(buttons&GV_BTN_PRIMARY)||center;
                if(!h)g.wButtons|=padMenu.step((buttons&GV_BTN_MENU)||chord,primary&&!chord,lx,ly,now);
                if(primary&&!chord&&(h||!padMenu.muteX))g.wButtons|=h?XB_A:XB_X;
                if(buttons&GV_BTN_SECONDARY)g.wButtons|=h?XB_B:XB_Y;
                if(h&&(buttons&GV_BTN_MENU))g.wButtons|=XB_START;
            }
            if(!chord && (buttons&GV_BTN_STICK) && !center)g.wButtons|=h?XB_R3:XB_L3;
            if(!chord && (hand.squeeze>.6f || (buttons&GV_BTN_GRIP)))g.wButtons|=h?XB_RB:XB_LB;
        }
        g.bLeftTrigger=camera.consume?0:(BYTE)(255.f*fmaxf(0.f,fminf(1.f,physical[0].trigger)));
        g.bRightTrigger=camera.consume?0:(BYTE)(255.f*fmaxf(0.f,fminf(1.f,physical[1].trigger)));
        g.sThumbLX=axis(lx);g.sThumbLY=axis(ly);g.sThumbRX=axis(physical[1].stick[0]);g.sThumbRY=axis(physical[1].stick[1]);
        gvWriteBegin(&S->ovSeq);S->ovActivity=0;gvWriteEnd(&S->ovSeq);
        wasFlat=ctxFlat;ovPublish(atHeadWas,false);
        return true;
    }
    const bool nativeActivity=choiceActive||(activityBody()&&!ctxFlat);
    const bool nativeInput=nativeActivity||(childCinematic&&!ctxFlat);
    // These contexts return before turning. Remember a live neutral stick so
    // the first fresh gameplay deflection works; a carried hold stays disarmed.
    if(ctxFlat||nativeInput)lookTgtAt=0;
    if(ctxFlat||nativeInput){float turnStick[2];radial(hd[1].stick,cfg.dead,turnStick);turnArmed=fabsf(turnStick[0])<0.35f;}
    // Context ownership must advance even when a scripted activity returns early.
    if (ctxFlat && !wasFlat) flatFrom = now;
    if (!ctxFlat && (kickFirst || (wasFlat && now - flatFrom >= 8000))) { kickFirst = false; kickAt = now + 1200; }   // 0.18.30: after start / a load
    if (ctxFlat && !wasFlat) { if (gameYawOk.load()) { flatViewYaw = wrap180(gameYaw.load() + viewTurn.read().hold); flatSaved = true; } flatCamOk = camPosOk.load() != 0; for (int k = 0; k < 3; k++) flatCamPos[k] = camPosW[k].load(); }
    if (!ctxFlat && wasFlat) {
        // 0.19.91 (owner, v78: "I dont load into areas facing the proper way"): coming out of a menu, the view faces where it faced before it; coming out
        // of a LOAD (the game camera 30 m or more from where it was - fast travel, a new area, a respawn) the old direction means nothing: the view
        // faces the game camera (Jin's way) instead
        bool load = false; if (flatCamOk && camPosOk.load()) { float d2 = 0; for (int k = 0; k < 3; k++) { const float d = camPosW[k].load() - flatCamPos[k]; d2 += d * d; } load = d2 > (30.0f * g_cfg.unitsPerM) * (30.0f * g_cfg.unitsPerM); }
        if (load) { sceneFacingPending=true; turnSeq++; nLoadFace++; logf("controls: back from a load (the game camera moved) - facing queued until living first-person gameplay is ready"); }
        else if (flatSaved && gameYawOk.load()) { viewTurn.setHold(wrap180(flatViewYaw - gameYaw.load())); catching = fabsf(viewTurn.read().hold) > 0.5f; turnSeq++; }
        cancelContextActions();
        flatSaved = false; moveCapture(60);
    }
    if(!ctxFlat&&!nativeInput&&sceneFacingPending.load()&&gameplayFacingReady()&&sceneFacingPending.exchange(false))alignViewToGame();
    wasFlat = ctxFlat; if (!ctxFlat && flatArmReset) *flatArmReset = false;   // 0.22.120 the next flat context starts its held-input check afresh
    u32 overlayActivity=nativeActivity?(u32)g_activityMode.load():0;
    if(overlayActivity==scripted_activity::Bamboo&&g_standReadRight.load(std::memory_order_relaxed))
        overlayActivity|=scripted_activity::readFromRight;
    gvWriteBegin(&S->ovSeq);S->ovActivity=overlayActivity;gvWriteEnd(&S->ovSeq);
    // Wands have a single trackpad per hand. Use the same centre click and
    // left-grip menu chord as manual third person. Scripted prompts also
    // accept the existing outer-pad click with its native stick-click bit.
    for(int h=0;h<2;h++){
        auto &hand=hd[h];
        if(wandClick[h]==vive_wand::Click::none)continue;
        if(wandClick[h]==vive_wand::Click::menu){
            hand.buttons=(hand.buttons&~(u32)(GV_BTN_GRIP|GV_BTN_STICK))|GV_BTN_MENU;
            hand.squeeze=0;
        }else if(wandClick[h]==vive_wand::Click::centre){
            hand.buttons|=GV_BTN_PRIMARY;
            if(!nativeInput)hand.buttons&=~(u32)GV_BTN_STICK;
        }else if(nativeInput)hand.buttons|=GV_BTN_PRIMARY;
    }
    static scripted_activity::InputGate activityGate;
    // A cinematic and a question can both own native input. Quarantine
    // held keys even when the old and new contexts are both native.
    const bool choiceChanged=choicePad.transition(choice);
    const bool activityChanged=activityGate.transition(nativeInput)||choiceChanged;
    if(choiceChanged && nativeInput)activityGate.entering=true;
    // Frame is a profile marker, never a press. The gate quarantines held
    // action bits, so remember the profile before it filters this sample.
    const bool frameLeft=(hd[0].buttons&GV_BTN_FRAME_PAD)!=0;
    const bool frameRight=(hd[1].buttons&GV_BTN_FRAME_PAD)!=0;
    for(int h=0;h<2;h++)activityGate.filter(h,activityChanged,hd[h].buttons,hd[h].trigger,hd[h].squeeze);
    if(activityChanged){cinematicMenu.reset();cancelContextActions();forceUntil=0;forceMask=0;guardButtonUntil=0;prevBtn[0]=prevBtn[1]=0;trigWas[0]=trigWas[1]=false;headingReset=true;}
    if(nativeInput) {
        ovPublish(atHeadWas,false);
        snap.on=false;catching=false;cancelContextActions();stickMag=0;padOutLX=0;padOutLY=0;rsDriveUntil=0;lungeUntil=0;
        // SteamVR consumes some controllers' physical menu button. The
        // existing pause shortcut must also work while a cinematic owns input.
        if(childCinematic){bool consume=false;
            if(cinematicMenu.step(cfg.menuGest||(cfg.menuGestSteam&&cfg.steamRuntime),
                (hd[0].buttons&GV_BTN_SECONDARY)!=0,hd[0].trigger,now,(u32)cfg.menuGestMs,consume))g.wButtons|=XB_START;
            if(consume){hd[0].buttons&=~(u32)GV_BTN_SECONDARY;hd[0].trigger=0;}
        }
        // Native activity prompts use gamepad A/B/X/Y, not combat shortcuts.
        const u32 b0=hd[0].buttons,b1=hd[1].buttons;
        // In native activities the host also supplies the real Frame buttons.
        // B, X and Y share one Touch alias. Never OR that B alias into a
        // native X/Y press. Use filtered per-button bits even on overlap.
        if(nativeActivity && frameRight)
            g.wButtons|=(b1>>16)&(XB_A|XB_B|XB_X|XB_Y|XB_RB|XB_START);
        else {
            if(b1&GV_BTN_PRIMARY)g.wButtons|=XB_A;if(b1&GV_BTN_SECONDARY)g.wButtons|=XB_B;
        }
        if(nativeActivity && frameLeft)g.wButtons|=(b0>>16)&XB_LB;
        if(b0&GV_BTN_PRIMARY)g.wButtons|=XB_X;if(b0&GV_BTN_SECONDARY)g.wButtons|=XB_Y;
        if((b0|b1)&GV_BTN_MENU)g.wButtons|=XB_START;
        g.bLeftTrigger=(BYTE)(255.f*fmaxf(0.f,fminf(1.f,hd[0].trigger)));
        g.bRightTrigger=(BYTE)(255.f*fmaxf(0.f,fminf(1.f,hd[1].trigger)));
        if(hd[0].squeeze>.6f)g.wButtons|=XB_LB;if(hd[1].squeeze>.6f)g.wButtons|=XB_RB;
        // 30 Nov (tester's video 30 Nov 19:23, the scene that first gives the Ghost Stance: "you can't activate it using L3 and R3 ... in this cutscene
        // thing"; his log: the game held its scripted pair with the Mongol leader (scripted activity 4) for 70 s, 38 s and 10 s, its "L + R" prompt up,
        // and this mapping - which a scripted activity gets - never sent a stick click). Both sticks pressed within the gameplay chord's window
        // are the game's L3 + R3 here too, held 150 ms; one stick alone still sends nothing. scene_stick_chord (read only, 1).
        { static gho::Chord chScene; bool firedS=false; const bool holdS=chScene.step((b0&GV_BTN_STICK)!=0,(b1&GV_BTN_STICK)!=0,now,ghostChordMs,150,&firedS);
          if(firedS&&sceneStickChord){const u64 n=++nSceneChord; if(n<=40)logf("controls: both sticks pressed in a scene that owns the controls (Jin's mode %d, scripted activity %d) -> L3 + R3 (%llu so far; scene_stick_chord)",g_jinMode.load(),g_activityMode.load(),(unsigned long long)n);}
          if(holdS&&sceneStickChord)g.wButtons|=XB_L3|XB_R3; }
        // CAnimLadder owns the body, but its native ascent/descent still needs
        // the left stick. This branch returns before ordinary locomotion; keep
        // ladder axes unrotated by headset/camera yaw and use the same deadzone.
        if(!choiceActive && ladderBody()){
            float ls[2];radial(hd[0].stick,cfg.dead,ls);
            g.sThumbLX=axis(ls[0]);g.sThumbLY=axis(ls[1]);
        }
        if(choice==ChoicePad::Haiku && !haikuGazeInput())
            choicePad.fallback(g,head.q,gotHead&&hv,throwRoom);
        else choicePad.centered=false;
        if(nativeActivity && g_activityMode.load()==scripted_activity::Bamboo){
            static u32 prevL=0,prevR=0,prevMapped=0;static unsigned notes=0;
            if(activityChanged)prevL=prevR=prevMapped=0;
            const u32 left=b0&(0xffff0000u|GV_BTN_PRIMARY|GV_BTN_SECONDARY);
            const u32 right=b1&(0xffff0000u|GV_BTN_PRIMARY|GV_BTN_SECONDARY);
            if(notes<160 && (left!=prevL||right!=prevR||g.wButtons!=prevMapped)){
                ++notes;prevL=left;prevR=right;prevMapped=g.wButtons;
                logf("activity pad: Frame=%d/%d filtered L=%08x R=%08x mapped=%04x LT=%u RT=%u",frameLeft,frameRight,
                    (unsigned)left,(unsigned)right,(unsigned)g.wButtons,(unsigned)g.bLeftTrigger,(unsigned)g.bRightTrigger);
            }
        }
        lastPoll=now;return true;
    }
    // 0.22.80 while a ghost weapon is held X / Y only cycle them: the game gets neither. 0.22.97 any throwable (the kunai too), and a button down at the
    // take / the let-go stays held back until released (thr::XYGate); xyGateY tells the stance specials (stg) their Y is not theirs now
    const bool pouchDuel = thrOn && duel_pouch::active(g_base);
    if (pouchDuel) { lessonKunaiHands=0;cancelDuelThrows(); }
    const bool gwRawX = (hd[0].buttons & GV_BTN_PRIMARY) != 0, gwRawY = (hd[0].buttons & GV_BTN_SECONDARY) != 0;
    {   static thr::XYGate xyg; bool xo = false, yo = false; const bool anyHeld = thrHeld[0].load() != (int)thr::NONE || thrHeld[1].load() != (int)thr::NONE;
        xyg.step(gwRawX, gwRawY, anyHeld, xo, yo); if (!xo) hd[0].buttons &= ~(u32)GV_BTN_PRIMARY; if (!yo) hd[0].buttons &= ~(u32)GV_BTN_SECONDARY; xyGateY = gwRawY && !yo ? 1 : 0; }
    const float dt = lastPoll && now > lastPoll ? fminf(0.1f, (now - lastPoll) * 0.001f) : 0.0f; lastPoll = now;
    if (nowMs() < simTrigUntil.load()) { hd[0].trigger = simTrig[0].load(); hd[1].trigger = simTrig[1].load(); }   // 0.22.236 near.txt "trig L R MS" (simulator research: the simulator has no triggers - getting on the horse)
    if (nowMs() < simStUntil.load()) { hd[0].stick[0] = simSt[0].load(); hd[0].stick[1] = simSt[1].load(); hd[1].stick[0] = simSt[2].load(); hd[1].stick[1] = simSt[3].load(); }   // 0.22.165 near.txt "stick LX LY RX RY MS" (simulator research: the simulator has no thumbsticks - Jin walked / turned for AFW captures while moving)
#ifdef GOTVR_ISOLATED_VR_TEST
    const u64 simArmed = simDrawNeutralArmedAt.load(), simDraw = g_modeDrawAt.load();
    const int neutralMs = simDrawNeutralMs.load();
    if (neutralMs > 0 && simArmed && simDraw >= simArmed && now >= simDraw
        && now - simDraw >= 240 && now - simDraw < (u64)(240 + neutralMs)) {
        hd[0].stick[0] = 0.0f;
        hd[0].stick[1] = 0.0f;
    }
#endif
    float ls[2], rs[2]; radial(hd[0].stick, cfg.dead, ls); radial(hd[1].stick, cfg.dead, rs);
    { static bool firstCap = false; if (!firstCap) { firstCap = true; moveCapture(0); } }   // the first live poll: forward = where you look
    {   // a move from rest: forward = the headset's forward now (before the stick is turned below)
        static u64 idleSince = 0; static bool stickIdle = true; const bool idleNow = ls[0] * ls[0] + ls[1] * ls[1] < 1e-4f;
        if (idleNow) { if (!stickIdle) { stickIdle = true; idleSince = now; } }
        else if (stickIdle) { stickIdle = false; if (now - idleSince >= 250 && headYawOk.load() && !ctxFlat) { moveYaw = headYawNow.load(); moveYawOk = 1; nMoveCaps++; nMoveStarts++; } }
    }
    // 0.18.22: with move_follows_head (default) the stick is turned by the headset's yaw on every poll - forward is always where you look
    { const float m = sqrtf(ls[0] * ls[0] + ls[1] * ls[1]); stickMag = m;
      if (!ctxFlat) stickSampleAt = now;
      // 0.19.63 (owner, v66: "I believe the movement bug happens after you hit guard to keep the sword drawn ... if I move to the right (hold left
      // stick to the right), it rotates my camera to the right as well"): with the game's sword drawn its camera follows Jin's strafe; while the
      // sword is drawn and the stick is pushed, every degree the game camera turns goes into the view offset (as for 0.8 s after a guard tap) -
      // your view stays put and the catch-up turns the game camera back behind it
      if (m > 0.3f && now - drawnSeenAt.load() < 250) { const u64 bu = now + 200; if (bleedUntil.load() < bu) { bleedUntil = bu; nDrawnBleed++; } }
      // 0.22.9 (owner: "Im also still having the movement issue where Jin's body rotates my camera"; log v0.22.8 MOVE/s, katana in the sheath: game camera
      // -9 -> 15 -> -21 deg while running, view offset fixed at -0.8 - the game camera swings round behind Jin as he runs and that swing went into your view;
      // 0.19.63 held it only with the game's sword drawn): with view_hold_moving (default 1) the same hold applies whenever the left stick is pushed in
      // gameplay, sword drawn or not - your view turns only with your head and your own snap / smooth turns, and the catch-up turns the game camera back
      else if (m > 0.3f && cfg.viewHoldMoving && !ctxFlat) { const u64 bu = now + 200; if (bleedUntil.load() < bu) bleedUntil = bu; nMoveBleed++; } }
    { static u64 seenTurn = 0; const u64 ts = turnSeq.load(); if (ts != seenTurn) { seenTurn = ts; if (moveFix.load() != 0.0f) { moveFix = 0.0f; logf("controls: movement direction correction cleared (a turn / menu exit resets the game's own frame)"); } } }
    const bool headMove = cfg.moveHead && headYawOk.load() && gameYawOk.load();
    if (headMove) nHeadMoves++;
    // 23 Nov (owner: "add a task for making the setting for walking either be head-based (default) or controller direction based, using the VR modding
    // playbook"). Playbook 03-input-and-locomotion: where "forward" is for locomotion is its own setting with its own source (DeusExHRVR's
    // MovementDirection: Headset / Controller); "unset means native" - a missing key keeps today's head-based walking; and redirecting movement means
    // evaluating BOTH stick axes against the chosen forward and emitting the pair (movement_policy::rotate below already does, for any basis).
    // move_direction = controller ([controls]): the left stick's forward is where the LEFT controller points, on the ground plane - its pointing (aim)
    // ray's yaw against the headset's in the same tracking sample, added to the head's world yaw (both move with the player, so turning and walking
    // cancel: playbook INPUT-010's "difference between two tracked points"). A controller pointing within 15 deg of straight up / down, or not tracked,
    // keeps its last direction; with none yet, the head's. Everything downstream (the body's follow, the stick's world yaw) reads the same basis.
    static float ctrlYawW = 0.0f; static bool ctrlYawHave = false; static u64 ctrlToldAt = 0; bool ctrlMove = false;
    // 29 Nov (owner: "we need a setting to drive the horse by left controller direction, not head"): ride_direction - while Jin rides (his mode 15) the
    // same choice has its own key; unset = whatever walking uses (so nothing changes for a player who never sets it).
    const int dirNow = ridingNow && cfg.rideDir >= 0 ? cfg.rideDir : cfg.moveDir;
    { static int toldRide = -2; if (ridingNow && cfg.rideDir >= 0 && toldRide != cfg.rideDir) { toldRide = cfg.rideDir; logf("controls: riding - the left stick's forward is %s (ride_direction)", cfg.rideDir == 1 ? "where the LEFT controller points" : "where your head faces"); } }
    if (dirNow == 1 && headYawOk.load() && gameYawOk.load() && !ctxFlat) {
        auto fwd = [](const GvPose &p, float &yawDeg, float &horiz) { const float x = p.q[0], y = p.q[1], z = p.q[2], w = p.q[3]; const float fx = -2.0f * (x * z + w * y), fy = -2.0f * (y * z - w * x), fz = -(1.0f - 2.0f * (x * x + y * y));
            horiz = sqrtf(fx * fx + fz * fz); yawDeg = atan2f(-fx, -fz) * 57.2957795f; return std::isfinite(fx + fy + fz) && fabsf(fx * fx + fy * fy + fz * fz - 1.0f) < 0.05f; };
        float cy = 0, ch = 0, hy = 0, hh = 0; const bool aimOk = hv && (hd[0].poseValid & 2u) != 0 && fwd(hd[0].aim, cy, ch) && fwd(head, hy, hh);
        if (aimOk && ch > 0.2588f && hh > 0.2588f) { const float wy = wrap180(headYawNow.load() + wrap180(cy - hy));
            ctrlYawW = ctrlYawHave ? wrap180(ctrlYawW + wrap180(wy - ctrlYawW) * 0.35f) : wy; ctrlYawHave = true; }
        ctrlMove = ctrlYawHave;
        if (now - ctrlToldAt > 30000) { ctrlToldAt = now; logf("controls: %s follows the left controller's pointing direction (%s controller) - %s, %.0f deg from where your head faces", ridingNow ? "riding" : "walking", ridingNow && cfg.rideDir >= 0 ? "ride_direction" : "move_direction", ctrlMove ? "live" : "no controller direction yet: the head's is used", ctrlMove ? wrap180(ctrlYawW - headYawNow.load()) : 0.0f); } }
    else ctrlYawHave = false;
    // One horizontal reference, also used by body follow. The camera publisher
    // handles the near-vertical singularity; no second 45-degree heading latch.
    // Actual root motion is diagnostic only: collision/animation must not learn
    // a persistent rotation of the user's stick.
    moveFix = 0.0f;
    const float basis = ctrlMove ? ctrlYawW : headMove ? headYawNow.load() : moveYawOk.load() ? moveYaw.load()
                       : gameYaw.load() + viewTurn.read().hold;
    const float yoStick = gameYawOk.load() ? wrap180(basis - gameYaw.load()) : viewTurn.read().hold;
    if (!ctxFlat && stickMag.load() > 0.05f && gameYawOk.load()) {
        stickWorldYaw = movement_policy::intendedYaw(basis, ls[0], ls[1]); stickAt = now;
    }
    if (!ctxFlat) movement_policy::rotate(ls[0], ls[1], yoStick);
    {   // 0.18.24 room-scale drive (see rsOff): only while your own stick rests, in gameplay, when the game DLL says it is safe
        static bool driving = false; const float ux = rsOff[0].load(), uy = rsOff[1].load(), d = sqrtf(ux * ux + uy * uy);
        const bool userIdle = ls[0] * ls[0] + ls[1] * ls[1] < 0.0025f;
        const bool allowed = rsOn && now < rsOkUntil.load() && !ctxFlat && !wheel.open && userIdle && gameYawOk.load() && now >= rsBlockUntil.load();
        if (!allowed) driving = false; else { if (!driving && d > rsDeadCm) driving = true; if (driving && d < rsStopCm) driving = false; }
        if (driving && d > 1e-3f) {
            const float rel = wrap180(atan2f(uy, ux) * 57.2957795f - gameYaw.load()) / 57.2957795f;
            float m = 0.5f + (d - rsStopCm) / 30.0f; m = m < 0.5f ? 0.5f : m > 1.0f ? 1.0f : m;   // 0.18.25: faster (0.35..0.85 -> 0.5..1)
            ls[0] = -sinf(rel) * m; ls[1] = cosf(rel) * m; rsDir[0] = ux / d; rsDir[1] = uy / d; rsMag = m; rsDriveUntil = now + 100; nRsDrive++;
        } else rsMag = 0.0f;
    }
    if (stickMag.load() > 0.05f) lungeUntil = 0; // explicit locomotion wins over an assisted sword step
    if (now < lungeUntil.load() && !ctxFlat && !wheel.open && gameYawOk.load()) {   // 0.18.48 the lunge
        const float rel = wrap180(lungeYaw.load() - gameYaw.load()) / 57.2957795f, lm = fminf(1.0f, fmaxf(0.0f, lungeMag.load())); ls[0] = -sinf(rel) * lm; ls[1] = cosf(rel) * lm; }
    // 27 Nov (tester, video 27 Nov 23:18: "the left stick still moves the circles"): in the game's look-at mode the left stick turns the game's look too -
    // not passed there (Jin stands; the head does the looking: lookSteer below)
    const bool lookAtNow = cfg.lookSteer && !ctxFlat && !g_mythStandoff.load() && !g_gameCamView.load() && scoutUse();
    if (lookAtNow) { ls[0] = 0.0f; ls[1] = 0.0f; }
    g.sThumbLX = axis(ls[0]); g.sThumbLY = axis(ls[1]);
    // 29 Nov move_trace.h (read only by the trace): the left stick as it is passed on, the look-at rule above, a turn kick due or running, a sword request's flick playing
    lookZero.store(lookAtNow ? 1 : 0, std::memory_order_relaxed); padOutLX.store(g.sThumbLX, std::memory_order_relaxed); padOutLY.store(g.sThumbLY, std::memory_order_relaxed);
    kickNow.store(kickAt && now >= kickAt ? 1 : 0, std::memory_order_relaxed); chordNow.store(now < extUntil ? 1 : 0, std::memory_order_relaxed);
    auto btn = [&](int h, u32 bit) { return (hd[h].buttons & bit) != 0; };
    const bool lsc = btn(0, GV_BTN_STICK), rsc = btn(1, GV_BTN_STICK);
    if (lsc) apply(cfg.out[C_LSTICKCLICK].m, g);
    // 0.19.64 (owner, v67: "crouching still is broken, and either only works when I'm moving or only works when standing still"; v67: 3 of 5
    // presses standing still did nothing, every press jogging crouched - and at every press the camera catch-up had been pushing the right stick
    // just before): the right stick click reaches the game as a clean press - after 100 ms with the right stick left alone (no catch-up push, no
    // steering), held at least 150 ms - so the game never sees it together with a stick that was just moving
    static u64 r3From = 0, r3Until = 0; static bool r3Free = false;   /* r3Free: the bow / blowgun was not up when the stick was clicked */ { static bool w = false; if (rsc && !w) { r3From = now + 100; r3Until = r3From + 150; r3Free = !bowHeld.load(); } if (rsc && r3From && now + 0 > r3Until) r3Until = now; w = rsc; }
    if (r3From && now >= r3From && now <= r3Until) apply(cfg.out[C_RSTICKCLICK].m, g);
    if (r3Until && now > r3Until + 1000) r3From = r3Until = 0;
    /* 0.19.38: the 0.19.37 crouch stick release is gone - v56: Jin crouched after none of the 7 releases */
    static bool r3Log = false; static u64 r3Up = 0; { static bool rWas = false; if (rsc && !rWas) r3Log = true; if (!rsc && rWas) r3Up = now; rWas = rsc; }
    /* 0.19.48 (owner, v57: "now the VR game only lets me crouch while moving"; every crouch press standing still had the camera catch-up pushing the right stick
       0.38 - the one that worked, moving, had the stick at 0): the stick is clicked with no push from us - no catch-up while it is held and 250 ms after */
    const bool r3Quiet = rsc || (r3Up && now - r3Up < 250) || (r3Until && now <= r3Until + 250);   /* 0.19.42: logged at the end of the pad build (after the camera catch-up) */
    {   // 0.19.29 (owner: "make it so pressing down both sticks at once enters ghost mode like the regular game"): both stick clicks within
        // 250 ms of each other = the game's L3 + R3 together, held at least 150 ms (a thumb on each stick rarely lands in the same frame)
        // 0.22.64 the rule is gho::Chord (ghost.h, tested); ghost_chord_ms (250)
        static gho::Chord ch; static bool lW = false, rW = false; if (lsc && !lW) l3At = now; if (rsc && !rW) r3At = now; lW = lsc; rW = rsc;
        bool fired = false; const bool hold = ch.step(lsc, rsc, now, ghostChordMs, 150, &fired); if (fired) logf("controls: both sticks pressed -> L3 + R3 (Ghost Stance)");
        if (hold) g.wButtons |= XB_L3 | XB_R3; }
    {   // 30 Nov stance_switch_y.h. R2 here is your trigger past 0.6 with the right trigger bound to the game's own, the hand not at your head and no
        // fist (both send no R2); whether the game really gets R2 is checked again at the end of this pad build (the katana out: no R2, so no X / Y).
        // An interaction offered = one of the game's own prompts on something within 6 m in the last 0.5 s (the world UI's promptNearAt) or Jin
        // already using something (his mode 7). A press the rule takes is hidden from everything below until the button is let go.
        const u64 tS = GetTickCount64(); const u64 fzS = frozenSceneAt.load();
        // 30 Nov 13:16 (stance_switch_y.h tutorialOpen): a tutorial holds the game (a frozen scene) with the katana in the hand -> the stance buttons work
        const bool tutS = !ctxFlat && stanceSwitchY && (cfg.out[C_RTRIGGER].m & OX_RT) != 0 && stance_switch_y::tutorialOpen(stanceTutKatana != 0, blockByKatana.load() != 0, fzS && tS >= fzS && tS - fzS < 300);
        stTutR2 = stance_switch_y::tutorialR2(tutS, hd[1].trigger, atHeadWas[1]);
        { static bool was = false; if (tutS != was) { was = tutS; const u64 n = ++nStTut; if (n <= 40) logf("controls: %s (stance_tutorial_katana; %llu so far)", tutS ? "the game's clock stands still (a tutorial waiting for you) with the katana in your hand -> the right trigger is the game's R2 and R2 + A / B / X / Y pick a stance until the game runs again" : "the game runs again (or the katana is away) -> with the katana out the trigger and X / Y are held off again", (unsigned long long)n); } }
        const bool r2S = stTutR2 || (!ctxFlat && (cfg.out[C_RTRIGGER].m & OX_RT) != 0 && hd[1].trigger > 0.6f && !atHeadWas[1] && !trigFist[1]); const u64 pnS = promptNearAt.load();
        const bool useS = g_jinMode.load(std::memory_order_relaxed) == 7 || (pnS && tS >= pnS && tS - pnS < 500);
        const auto offers=readAssnOffers(tS);
        const bool offerS=assnOn.load()!=0 && (offers.first || offers.chain || offers.selecting);
        const bool blkS = ctxFlat || !stanceSwitchY || bowHeld.load() || offerS || g_jinMode.load(std::memory_order_relaxed) == 7 /* using something: the left X / Y are the game's own there (use_prompt_xy) */ || (!tutS && (blockMask.load() & (u32)(XB_X | XB_Y | OX_RT)) != 0);
        const stance_switch_y::Out so = stance_switch_y::step(stSw, r2S, btn(0, GV_BTN_SECONDARY), useS, blkS);
        const stance_switch_y::Out sx = stance_switch_y::step(stSwX, r2S, btn(0, GV_BTN_PRIMARY), useS, blkS || wheel.open || wheel.used || assnXHeld || promptXHeld || downForIronWill());   // X: not with the wheel up, an assassination's or a use prompt's X held, or Jin down (X revives)
        stSwHeld = so.y; stSwXHeld = sx.y;
        if (so.began || sx.began) { const u64 n = ++nStSw; if (n <= 60) logf("controls: the left %s button pressed with the right trigger held (the game's R2, its stance selector) -> the game's %s while both are held (the %s stance) (%llu so far; stance_switch_y)", so.began ? "Y" : "X", so.began ? "Y" : "X", so.began ? "Wind" : "Moon", (unsigned long long)n); }
        if (so.refused || sx.refused) { const u64 n = ++nStSwRefused; if (n <= 60) logf("controls: the left %s button pressed with the right trigger held -> its usual job, not the stance button: that pull of the trigger began while the game offered something to use (a prompt within 6 m %lld ms before now, Jin's mode %d) (%llu so far)", so.refused ? "Y" : "X", pnS ? (long long)(tS - pnS) : -1LL, g_jinMode.load(), (unsigned long long)n); }
        if (so.taken) hd[0].buttons &= ~(u32)GV_BTN_SECONDARY; if (sx.taken) hd[0].buttons &= ~(u32)GV_BTN_PRIMARY; }
    const bool quietLeftSecondary = quietY() && !ctxFlat; bool lsecAssn = false, consumedAssnY=false, selectionY=false;   /* 0.22.244 (owner, 16 Nov: "Y isn't working in menus now"): the quiet flag is set by the katana tick, which stands still in a menu - a flag left on from the gameplay before it silenced Y there. Never in the flat context */   /* 0.22.235 this pad build's left Y is an assassination press with the katana drawn */
    {   // 0.22.246 (owner, 16 Nov: "instead of Y triggering chain assassination, why not have X trigger regular assassination and Y trigger chain if available - thus,
        // when the assassination prompt is up, X doesn't heal or pull up the item wheel like it normally does"): an X press that begins while the game offers an
        // assassination is the assassination - the game's X (Square) from its edge to its release. Arm ownership waits for the native launch.
        const bool xNow = btn(0, GV_BTN_PRIMARY); static bool xW = false; const u64 tx = GetTickCount64(); const bool xMode = assnX.load() != 0 && assnOn.load() != 0 && !ctxFlat;
        if(ctxFlat)assnArmsRequested=0;
        const auto offers=readAssnOffers(tx);
        // During native selection X is not a new opener. The Dec 13 X press
        // overwrote the chain target and also blocked later attempts at Y.
        if (xNow && !xW) {
            chainXHeld=xMode && offers.selecting && !bowHeld.load();
            assnXHeld=xMode && !chainXHeld && offers.first && (!offers.following || offers.first!=assnPressTarget.load());
            promptXHeld = !assnXHeld && useAnimNow(ctxFlat); if (promptXHeld) { const u64 n = ++nPromptXY; if (n <= 40) logf("controls: the left X button while Jin uses something in the world (mode 7) -> the game's X (no wheel, no heal) (%llu so far; use_prompt_xy)", (unsigned long long)n); }
            if (xMode && !assnXHeld && !chainXHeld && !promptXHeld && (offers.markedBelow || offers.xLabel || offers.yLabel)){
                static unsigned misses=0;
                if(++misses<=40)logf("ASSN: X no opener, lower marker %d labels X %d Y %d following %d mode %d",
                    int(offers.markedBelow),int(offers.xLabel),int(offers.yLabel),int(offers.following),g_jinMode.load());
            }
            if (assnXHeld && offers.elevated)logf("ASSN: X via live native label and marked lower target %p",(void*)offers.first);
            if (assnXHeld) { beginAssn(offers.first,tx,false,!bowHeld.load()); const u64 n = ++nAssnX; if (n <= 40) logf("controls: the left X button while the game offers an assassination -> requested (the game's X, no heal or wheel) (%llu so far)", (unsigned long long)n); } }
        if (!xNow || ctxFlat) { assnXHeld = false; promptXHeld = false; chainXHeld=false; } xW = xNow; if (assnXHeld || promptXHeld) g.wButtons |= XB_X; }
    if (btn(0, GV_BTN_PRIMARY) && !assnXHeld && !promptXHeld && !chainXHeld) apply(cfg.out[C_LPRIMARY].m, g); { const bool secNow = btn(0, GV_BTN_SECONDARY) && !stanceY() && !stSwHeld;   /* 30 Nov: a stance-switch press is nothing else */ static bool secW = false; const u64 tc = GetTickCount64(); const bool secEdge = secNow && !secW;
        static bool swallowed=false;
        static u64 heldChain=0,alternateChain=0,selectionPress=0;
        if (!secNow || ctxFlat) { swallowed=false; heldChain=selectionPress=0; }
        const auto offers=readAssnOffers(tc);
        if (secEdge) promptYHeld=useAnimNow(ctxFlat);
        if (promptYHeld && secNow && !ctxFlat && !useAnimNow(false)) {
            // The interaction ended while Y was still down. Do not carry
            // Triangle or fall through to a quick attack in the next mode.
            promptYHeld=false; swallowed=true;
        }
        if (!secNow || ctxFlat) promptYHeld=false;
        static AssnY ay;
        const bool xMode=assnX.load()!=0, aOn=assnOn.load()!=0 && !ctxFlat;
        const bool chainNow=aOn && offers.chain;
        const bool selectNow=aOn && offers.selecting && !promptYHeld && !bowHeld.load();
        if (!aOn || xMode || selectNow) { ay={}; alternateChain=0; }
        const bool offerNow=aOn && !selectNow && offers.first && (secEdge ? (!offers.following || offers.first!=assnPressTarget.load())
            : (ay.cur==1 && offers.first==assnPressTarget.load()));
        const bool continuingAlternate=alternateChain && !secEdge && offers.held==alternateChain &&
            ((secNow && ay.cur==2) || tc<ay.pulseUntil);
        if (!continuingAlternate) alternateChain=0;
        const bool mapsAttack=(cfg.out[C_LSECONDARY].m & (XB_X|XB_Y))!=0;
        if (secEdge && aOn && !promptYHeld && (chainNow || offers.following ||
            (xMode && (offerNow || (chainOnlyY.load() && mapsAttack && !bowHeld.load()))))) swallowed=true;
        if (secEdge && selectNow && pressChainSelection(tc)) {
            // Leave target choice to the native selector. No face request,
            // fabricated target, queued press or automatic retry.
            selectionPress=tc;
            ++nChainY;   // ownership is already bound to the live selector
            logf("controls: Y -> native chain selection (marker %p, game selects target)",(void*)offers.first);
        }
        if (secEdge && xMode && chainNow && !promptYHeld && !bowHeld.load()) {
            if(offers.elevated)logf("ASSN: Y via live native chain label and marked lower target %p",(void*)offers.chain);
            heldChain=offers.chain; beginAssn(heldChain,tc,true,true);
            ++nChainY; logf("controls: Y -> chain assassination on %p (native chain label and living target)",(void*)heldChain);
        }
        if(!selectNow || !secNow || tc<selectionPress || tc-selectionPress>=100) selectionPress=0;
        selectionY=selectionPress!=0;
        assnYTri=selectionY || (aOn && xMode && secNow && heldChain && (secEdge ? offers.chain==heldChain : offers.held==heldChain));
        if (!assnYTri || selectionPress) heldChain=0;
        const int ar=aOn && !xMode && !selectNow ? ay.step(secNow,secEdge,offerNow,chainNow || continuingAlternate,tc,assnDoubleMs.load()) : 0;
        if (ar==2 && chainNow && (secEdge || ay.pulsed)) { alternateChain=offers.chain; beginAssn(offers.chain,tc,true,!bowHeld.load()); }
        lsecAssn=ar==1 || (ar==2 && secNow);
        consumedAssnY=swallowed;
        if (secEdge && ar==1) { beginAssn(offers.first,tc,false,!bowHeld.load() && (cfg.out[C_LSECONDARY].m & OX_ANIMS)); const u64 n = ++nAssnY; if (n <= 40) logf("controls: the left Y button while the game offers an assassination (%s) -> its usual output, the assassination (%llu so far)", quietLeftSecondary ? "Y otherwise quiet" : "Y not quiet", (unsigned long long)n); }
        if (aOn && ay.dbl) { const u64 n = ++nAssnDouble; if (n <= 40) logf("controls: the left Y button tapped twice - Triangle (the chain assassination) is sent as soon as the game offers the chain, for up to %llu ms (%llu so far)", (unsigned long long)(ay.wantUntil > tc ? ay.wantUntil - tc : 0), (unsigned long long)n); }
        if (aOn && ay.pulsed) { const u64 n = ++nAssnChain; if (n <= 40) logf("controls: the double tap -> Triangle (the chain assassination, press %d of 3 at most; %s)", ay.pulses, "the game's prompt on another enemy"); }
        if (assnYTri) g.wButtons |= XB_Y;
        else if (ar==2 && (chainNow || continuingAlternate)) { g.wButtons |= XB_Y; if (secEdge) { nChainY++; logf("controls: the assassinate button -> Triangle (the chain assassination, %s)", "the game's prompt on another enemy"); } }
        else if (secNow && ctxFlat) apply(cfg.menuLSecondary.m & ~(u32)(OX_WHEEL | OX_HUD | OX_RECENTER | OX_ANIM | OX_ANIMS), g);   // 0.22.244 a menu / the map: Quest Y = the game's Y
        else if (secNow && promptYHeld) { g.wButtons |= XB_Y; if (secEdge) { const u64 n = ++nPromptXY; if (n <= 40) logf("controls: the left Y button while Jin uses something in the world (mode 7) -> the game's Y (%llu so far; use_prompt_xy)", (unsigned long long)n); } }
        else if (secNow) {
            if (ar==1 || (!quietLeftSecondary && !consumedAssnY)) apply(cfg.out[C_LSECONDARY].m, g);
            else if (secEdge) {
                if (!consumedAssnY) assnWhy=1;
                const u64 n=++nYQuiet;
                if (n<=40 || offers.following) logf("controls: Y ignored (no live %s offer, marker %p, previous %p, mode %d) lower marker %d labels X %d Y %d",
                    xMode ? "chain" : "assassination", (void*)offers.first,(void*)assnPressTarget.load(),g_jinMode.load(),int(offers.markedBelow),int(offers.xLabel),int(offers.yLabel));
            }
        }
        secW = secNow; } if (btn(0, GV_BTN_MENU)) apply(cfg.out[C_LMENU].m, g);
    if (btn(1, GV_BTN_PRIMARY)) apply(cfg.out[C_RPRIMARY].m, g); if (btn(1, GV_BTN_SECONDARY)) apply(cfg.out[C_RSECONDARY].m, g); if (btn(1, GV_BTN_MENU)) apply(cfg.out[C_RMENU].m, g);
    { static bool dW = false; const bool dN = !ctxFlat && (g.wButtons & XB_B) != 0; if (dN && !dW) g_dodgeAt = GetTickCount64(); dW = dN; }   // 22 Nov: the dodge press in play (flank_rule.h: a dodge, then a blow not from the enemy's front)
    {   // 0.18.9: press edges of outputs that hand Jin's arms to the game's animation (anim / anim_short)
        static const struct { int h; u32 bit; int c; } eb[] = {{0, GV_BTN_PRIMARY, C_LPRIMARY}, {0, GV_BTN_SECONDARY, C_LSECONDARY}, {1, GV_BTN_PRIMARY, C_RPRIMARY}, {1, GV_BTN_SECONDARY, C_RSECONDARY}};
        for (auto &x : eb) if ((hd[x.h].buttons & x.bit) && !(prevBtn[x.h] & x.bit) && !(x.c == C_LPRIMARY && (assnXHeld || promptXHeld || chainXHeld)) && !(x.c == C_LSECONDARY && (assnYTri || promptYHeld || stanceY() || stSwHeld || lsecAssn || consumedAssnY || quietLeftSecondary))) { const u32 m = cfg.out[x.c].m; if (!bowHeld.load()) { if (m & OX_ANIM) animHold(0); if (m & OX_ANIMS) animHold(1); }   /* 0.19.63 (owner, v66: "when switching bows ... gets rid of VR arm control"): the bow switch (Y) is no takedown */ if (x.c == C_RSECONDARY) animMoved(); }
        if (ls[0] * ls[0] + ls[1] * ls[1] > 0.25f) animMoved();
    }
    // 0.19.17 (owner: "make the heal button (B) work for getting the player revived when dead"): the game's Iron Will (a lethal blow survived for
    // 1 resolve) is D-pad down. Only a currently downed hero outside flat/menu contexts may receive it; a recent death is not permission.
    if (cfg.ironWill && !ctxFlat && downForIronWill() && (btn(1, GV_BTN_SECONDARY) || btn(0, GV_BTN_PRIMARY))) { g.wButtons |= XB_DOWN; static u64 lastIw = 0; if (now - lastIw > 1500) { lastIw = now; logf("controls: current Jin is down - Iron Will (D-pad down) sent"); } }
    if (ctxFlat) {   // menus / theatre / cutscenes: right stick and triggers as on a pad (tabs, map zoom), no gestures, no wheel, no turn
        snap.on = false; catching = false; cancelContextActions(); ovPublish(atHeadWas, false);
        g.sThumbRX = axis(rs[0]); g.sThumbRY = axis(rs[1]);
        // 0.22.120 (owner: "Dance of Wrath randomly played even though I didn't trigger it"; u0.22.119: a letterbox on the HUD image at low health was read
        // as a cinematic -> this flat mapping, where the grips are LB / RB - both hands closed on the katana = L1 + R1, the game's Dance of Wrath, resolve
        // 6.6 -> 3.6): a grip or trigger already held when the flat context begins sends nothing until it is let go - only a new press counts
        { static bool armPrev = false, arm[4] = {true, true, true, true}; const bool enter = !armPrev; armPrev = true; static u64 nHeld = 0;
          const bool lt = flatArm(arm[0], enter, hd[0].trigger, 0.0f, 0.2f), rt = flatArm(arm[1], enter, hd[1].trigger, 0.0f, 0.2f), lb = flatArm(arm[2], enter, hd[0].squeeze, 0.6f, 0.4f), rb = flatArm(arm[3], enter, hd[1].squeeze, 0.6f, 0.4f);
          g.bLeftTrigger = lt ? (BYTE)(hd[0].trigger * 255.0f) : 0; g.bRightTrigger = rt ? (BYTE)(hd[1].trigger * 255.0f) : 0;
          if (lb) g.wButtons |= XB_LB; if (rb) g.wButtons |= XB_RB;
          if (enter && (!arm[2] || !arm[3])) { if (nHeld++ < 20) logf("controls: flat-style mapping - the grips held as it began (left %.2f, right %.2f) send nothing until let go (no L1 + R1 from a katana held in both hands)", hd[0].squeeze, hd[1].squeeze); }
          flatArmReset = &armPrev; }
        if (btn(0, GV_BTN_PRIMARY)) apply(cfg.menuLPrimary.m & ~(u32)(OX_WHEEL | OX_HUD | OX_RECENTER | OX_ANIM | OX_ANIMS), g);   // This fresh menu press uses the configured menu X binding.
        return true;
    }
    {   // 0.22.244 menu_gesture (menu_gesture.h; off by default) -> the game's menu button
        // 0.22.277 (owner, 17 Nov: "Change it so, if the setting is active, holding left trigger and Y (or the selected headset controller's equivalent) pull up
        // the menu"): the left trigger and the left upper button (Quest Y, Index left B, Steam Frame D-pad up, Pimax Y - GV_BTN_SECONDARY on the left hand)
        // held together for menu_gesture_hold_ms with nothing in your hands. Was: both grips + both triggers with both hands in front of your face
        static u64 nMgLog = 0;
        const bool all4 = hd[0].trigger > 0.6f && (hd[0].buttons & GV_BTN_SECONDARY) != 0;   /* the combination held (the name kept from the old gesture) */
        const bool unarmed = thrKatanaFree.load() != 0 && thrLeftFree.load() != 0 && !bowHeld.load() && thrSys.h[0].held == thr::NONE && thrSys.h[1].held == thr::NONE;
        // 0.22.250 also on by itself where the menu button cannot arrive: SteamVR keeps the left menu button of streamed controllers for its dashboard
        const char *pf = S->inProfile[0];
        // SteamVR: every controller. Quest-type controllers reach it through a streaming app whose left menu button opens the dashboard; Pimax controllers are
        // presented as Index controllers but have no trackpad to press (Index's pause button here), and cannot be told from a real Index by the profile
        (void)pf; const bool gestOn = cfg.menuGest || (cfg.menuGestSteam && cfg.steamRuntime);
        const bool ok = gestOn && all4 && unarmed;
        bool edge = false, started = false; const bool press = mg.step(gestOn && all4, ok, now, (u32)cfg.menuGestMs, &edge, &started);
        if (started) { pulse(0, 0.15f, 20); pulse(1, 0.15f, 20); }
        if (edge) { pulse(0, 0.6f, 60); pulse(1, 0.6f, 60); if (nMgLog++ < 40) logf("controls: the left trigger + the left upper button (Quest Y) held %d ms with nothing in your hands -> the menu button (menu_gesture; %u so far)", cfg.menuGestMs, mg.fires); }
        if (press) g.wButtons |= XB_START;
    }
    // 0.18.74 a fist: the trigger is ignored from the moment the grip closes with it pulled until the trigger is let go
    // 0.19.77 (owner: "for focus mode, it isn't detecting my trigger input correctly - sometimes I have to hold it down, sometimes it doesn't register"): a
    // resting hold on the left controller often has the grip past 0.3, which made every left pull a "fist" (nothing sent) - the left trigger now
    // counts as a fist only with the grip closed past 0.75
    for (int h = 0; h < 2; h++) { if (hd[h].trigger < 0.05f) { trigFist[h] = false; trigFrom[h] = 0; } else { if (!trigFrom[h]) trigFrom[h] = now; if (cfg.fistOff && hd[h].squeeze > (h == 0 ? fmaxf(cfg.fistGrip, 0.75f) : cfg.fistGrip)) { if (!trigFist[h]) nFistHeld++; trigFist[h] = true; } } }
    // a fist closes trigger and grip together: with the grip already moving (> 0.1) the trigger waits up to 80 ms to see if it is a fist
    auto fistWait = [&](int h) { return cfg.fistOff && hd[h].squeeze > (h == 0 ? 0.5f : 0.1f) && trigFrom[h] && now - trigFrom[h] < 80; };
    // ---- head gestures (hand by the head + its trigger) ----
    bool atHead[2] = {false, false};
    for (int h = 0; h < 2; h++) {
        atHead[h] = hv && (hd[h].poseValid & 1) && dist(hd[h].grip.p, head.p) < cfg.headM && !(h == 0 && bowHeld.load() && blowgunOn.load());   /* 0.22.65 review: the blowgun at your mouth is not the left hand's head gesture (its LT is Concentration) */
        const bool tr = hd[h].trigger > 0.6f && !trigFist[h] && !fistWait(h);
        if (atHead[h] && tr && !trigWas[h]) {   // edge while at the head: one gesture, held for 0.4 s
            const u32 m = cfg.out[h ? C_GEST_RHEAD : C_GEST_LHEAD].m; nGest++;
            if (m & OX_HUD) { hudToggle(); nHud++; } if (!bowHeld.load()) { if (m & OX_ANIM) animHold(0); if (m & OX_ANIMS) animHold(1); }
            gestMask[h] = m & ~(u32)(OX_HUD | OX_WHEEL | OX_ANIM | OX_ANIMS); gestStart[h] = now; gestUntil[h] = now + 450; pulse(h, 0.4f, 30);
            ovGesture(h, (m & OX_HUD) ? "HUD" : h ? "GUIDING WIND" : "GESTURE");
        }
        // A raised grip can cross the head zone repeatedly while walking.
        // Suppress only the passive proximity tick. Keep explicit trigger cues.
        if (atHead[h] && !atHeadWas[h] && (h ? thrKatanaFree.load() && !thrRightOnHilt.load() : thrLeftFree.load()))
            pulse(h, 0.15f, 12);
        atHeadWas[h] = atHead[h];
        if (now < gestUntil[h]) applyStaged(gestMask[h], gestStart[h], gestUntil[h], now, g);   // 0.18.6: chord played in order
        else gestMask[h] = 0;
    }
    // ---- triggers and grips (not while that hand is at the head) ----
    bool challengePulse = false;
    const u32 swordMask = blockMask.load();
    const bool hiltAllowsChallenge = !(swordMask & XB_UP) || (swordMask & standoffAtSheathedHilt);
    const bool inStandoff = g_mythStandoff.load() || g_jinMode.load() == 21;
    const bool challengeAllowed = hiltAllowsChallenge && !ridingNow && !inStandoff && !g_onSheathNow.load() &&
        !bowHeld.load() && !thrHeld[0].load() && !thrHeld[1].load() && !wheel.open;
    if (atHead[0] || now < gestUntil[0] || trigFist[0] || fistWait(0) || (cfg.out[C_LTRIGGER].m & OX_WHEEL))
        standoffTrigger.interrupt(hd[0].trigger > .6f && !fistWait(0));
    auto trig = [&](int h, int c) {
        const u32 m = cfg.out[c].m; const float v = hd[h].trigger;
        if(h==0 && !ctxFlat && sheathTriggerReserved.load()){standoffTrigger.interrupt(v>.6f);return;}
        if (atHead[h] || (trigWas[h] && now < gestUntil[h])) return;
        if (trigFist[h] || fistWait(h)) return;   // 0.18.74 a fist sends nothing
        if (m & OX_WHEEL) return;   // the wheel reads it below
        if (c == C_LTRIGGER && cfg.ltStandoff && !ctxFlat) {
            if (inStandoff) { standoffTrigger.interrupt(v > .6f); return; }
            if (v <= .6f && standoffTrigger.held && now-standoffTrigger.from < 220) ++nFocusTaps;
            const auto stage = standoffTrigger.step(now, v > .6f, !trigWas[h], challengeAllowed);
            if (stage == input_context::StandoffTrigger::Challenge) { challengePulse = true; return; }
            if (stage == input_context::StandoffTrigger::Quiet) return;
            if (stage == input_context::StandoffTrigger::FocusTap) {
                apply(m & ~(u32)(OX_LT | OX_RT), g); return;
            }
        }
        if (m & (OX_LT | OX_RT)) apply(m & (OX_LT | OX_RT), g, v > 0.05f ? v : 0.0f);
        if (v > 0.6f) apply(m & ~(u32)(OX_LT | OX_RT), g);
    };
    trig(0, C_LTRIGGER); trig(1, C_RTRIGGER);
    // Mounted LB is arbitrated after both hands have had a chance to take gear.
    const u32 leftGripMask=cfg.out[C_LGRIP].m;
    // ride_grip_reins: the squeeze that took the reins is no LB either while the horse jumps (not mode 15) or after getting off, until it opens.
    if (hd[0].squeeze > 0.6f && !(cfg.reinGrip && rideReins.grip[0].used)) apply(ridingNow ? leftGripMask & ~(u32)XB_LB : leftGripMask, g);
    if (hd[1].squeeze > 0.6f) apply(cfg.out[C_RGRIP].m, g);
    // ---- item wheel: the control bound to "wheel" (X by default) holds it open; the right stick picks; stick back to centre confirms ----
    // 0.18.24 (owner's CONTROL_SCHEME: "X - weapon wheel"): any control bound to "wheel" holds it open - a trigger, a grip or a button
    int wheelHand = -1; bool wheelHeld = false; u32 wheelButtons[2]{};
    {   static const struct { int c, h; u32 bit; } wb[] = {{C_LPRIMARY, 0, GV_BTN_PRIMARY}, {C_LSECONDARY, 0, GV_BTN_SECONDARY}, {C_LMENU, 0, GV_BTN_MENU}, {C_LSTICKCLICK, 0, GV_BTN_STICK},
                                                           {C_RPRIMARY, 1, GV_BTN_PRIMARY}, {C_RSECONDARY, 1, GV_BTN_SECONDARY}, {C_RMENU, 1, GV_BTN_MENU}, {C_RSTICKCLICK, 1, GV_BTN_STICK}};
        for (auto &x : wb) if (cfg.out[x.c].m & OX_WHEEL) { if (wheelHand < 0) wheelHand = x.h; if ((hd[x.h].buttons & x.bit) && !(x.c == C_LPRIMARY && (assnXHeld || promptXHeld || chainXHeld))) { wheelHeld = true; wheelHand = x.h; wheelButtons[x.h] |= x.bit; } }   /* 0.22.246 not the assassination's X */
        for (int h = 0; h < 2; h++) {
            if ((h || ctxFlat || !sheathTriggerReserved.load()) && (cfg.out[h ? C_RTRIGGER : C_LTRIGGER].m & OX_WHEEL)) { if (wheelHand < 0) wheelHand = h; if (!atHead[h] && hd[h].trigger > 0.6f && !trigFist[h] && !fistWait(h)) { wheelHeld = true; wheelHand = h; } }
            if (cfg.out[h ? C_RGRIP : C_LGRIP].m & OX_WHEEL) { if (wheelHand < 0) wheelHand = h; if (hd[h].squeeze > 0.6f) { wheelHeld = true; wheelHand = h; } }
        }
    }
    {   // 0.18.61 a quick press = heal (cfg.wheelTap), the wheel only once the button has been held cfg.wheelHoldMs
        if (wheelNeedsRelease) { if (!wheelHeld) wheelNeedsRelease = false; wheelHeld = false; }
        bool &wPrev = wheelPrevious; u64 &wAt = wheelPressedAt; if (wheelHeld && !wPrev) wAt = now;
        if (!wheelHeld && wPrev && !wheel.open && !wheel.used && now - wAt < (u64)cfg.wheelHoldMs && cfg.wheelTap.m) {
            wheel.tapMask = cfg.wheelTap.m & ~(u32)(OX_RECENTER | OX_HUD | OX_WHEEL | OX_ANIM | OX_ANIMS); wheel.tapStart = now; wheel.tapUntil = now + 150; pulse(wheelHand < 0 ? 0 : wheelHand, 0.35f, 25);
            if (bowHeld.load() && blowOnCfg && pouchOwnsSelection(now)) {
                wheel.tapMask=0;wheel.tapUntil=0;
            } else if (bowHeld.load() && bowSwapBlocked) {   // as Y: no other weapon with an arrow on the string (it would let the game's draw go in its aim: a shot)
                wheel.tapMask=0;wheel.tapUntil=0;
                logf("controls: quick press of the wheel button refused - an arrow is on the string");
            } else if (bowHeld.load() && blowOnCfg) { blowSel.xPress(GetTickCount64()); blowgunOn = blowSel.on; logf("controls: quick press of the wheel button with the bow up -> the game's L2 + D-pad down: the BLOWGUN now"); }   /* 0.22.67 (blow::Sel): the game's D-pad down while aiming is always the blowgun */
            else logf("controls: quick press of the wheel button -> heal"); }
        wPrev = wheelHeld; if (wheelHeld && now - wAt < (u64)cfg.wheelHoldMs) wheelHeld = false; else if (!wheelHeld) wPrev = false; }
    if (ghostLock.load() && wheelHeld) { wheelHeld = false; static u64 told = 0; if (now - told > 3000) { told = now; logf("controls: the item wheel stays shut - Ghost Stance (your katana only until it ends)"); } }   // 0.22.64 (owner: nothing else until it runs out)
    if (wheelHeld && !wheel.open && !wheel.used) { wheel.open = true; wheel.sel = -1; nWheelOpen++; pulse(wheelHand, 0.25f, 15); }
    if (!wheelHeld) { wheel.open = false; wheel.used = false; wheel.sel = -1; }
    bool stickBusy = false;
    if (wheel.open) {
        stickBusy = true;
        const int selected=item_wheel_selection::highlighted(rs[0],rs[1],cfg.nWheel,wheel.sel);
        if(selected!=wheel.sel){wheel.sel=selected;pulse(1,0.3f,15);}
        else if(item_wheel_selection::committed(rs[0],rs[1],wheel.sel)){
            const u32 wm = cfg.wheel[wheel.sel].m; if (wm & OX_RECENTER) recenterView(); if (wm & OX_ANIM) animHold(0); if (wm & OX_ANIMS) animHold(1);
            wheel.tapMask = wm & ~(u32)(OX_RECENTER | OX_HUD | OX_WHEEL | OX_ANIM | OX_ANIMS); wheel.tapStart = now;
            { const u32 STK = OX_RSU | OX_RSD | OX_RSL | OX_RSR | OX_LSU | OX_LSD | OX_LSL | OX_LSR; wheel.tapUntil = now + (((wheel.tapMask & STK) && (wheel.tapMask & ~STK)) ? 450 : 150); }
            // The opening button (usually X) is still physically down when Start
            // reaches the game. Consume only that binding until its real release,
            // across context changes and repeated polls of the same XR sample.
            if (wheel.tapMask & XB_START) for (int h=0;h<2;++h) {
                // A Vive wand centre click is turned into Primary after the
                // carry filter. Consume the physical click at the source.
                if ((wheelButtons[h]&GV_BTN_PRIMARY) && wandClick[h]==vive_wand::Click::centre)
                    wheelButtons[h]|=GV_BTN_STICK;
                carried[h].buttons |= wheelButtons[h];
            }
            nWheelPick++; pulse(1, 0.6f, 40);
            logf("controls: wheel -> %s", cfg.wheelName[wheel.sel]); wheel.open = false; wheel.used = true; wheel.sel = -1;
        }
    }
    if (now < wheel.tapUntil) applyStaged(wheel.tapMask, wheel.tapStart, wheel.tapUntil, now, g);
    { const u64 sq = extReqSeq.load(); if (sq != extSeen) { extSeen = sq;
          const bool release = now < extUntil && (extMask & XB_RIGHT);
          extMask = extReqMask.load();
          // Repeated polls in the same clock tick must see the release too.
          extStart = now + ((release && (extMask & XB_RIGHT)) ? 1 : 0);
          extUntil = extStart + 450; nExt++;
          // 0.18.72 (owner, session 26: "the turning bug happens sometimes after I unsheathe my sword"): the draw / sheathe chord pushes the
          // right stick, which turns the game camera - every degree it turns is taken into the view offset (as in a snap's catch-up) so the view
          // holds still, and the turn ends like a snap (movement forward re-taken)
          if (extMask & (OX_RSU | OX_RSD | OX_RSL | OX_RSR)) {
              bleedUntil = extUntil + 300; chordTurnAt = extUntil + 320;
              chordNeedsTurnKick = extMask != (XB_RIGHT | OX_RSR);
          } }
      if (chordTurnAt && now >= chordTurnAt) {
          chordTurnAt = 0; moveCapture(30);
          // The sword swipe already finished. A second right-stick command
          // would steer Jin 820 ms later, even if both controllers were still.
          if(chordNeedsTurnKick){turnSeq++;kickAt = now + 50;}
      } }
    if (now >= extStart && now < extUntil) applyStaged(extMask, extStart, extUntil, now, g);
    // ---- turning: the view turns at once (snap or smooth); the game camera follows in the background ----
    // 0.19.77 (owner: "make it so right stick doesn't snap turn when holding a bow, but changes arrow type (corresponds to dpad)"): with the bow up the
    // right stick taps the D-pad of its direction (90 ms; again after it is let back to the middle) and never turns
    // 0.19.78 (owner: "I didn't mean right stick as dpad, I meant it as x, y, a, and b buttons"): the face button on that side of the diamond -
    // up Y, down A, left X, right B
    // 0.22.234 (owner: "when I died ... the camera didn't face the right direction, and when I turned my head it kept swinging ... like it rotated around
    // an orbit"; the same in a hot spring): while the picture is the GAME'S OWN camera (third person when Jin is down, a cutscene camera) the view offset and
    // its catch-up do not apply - the catch-up pushed the game's orbiting camera round Jin to close an offset that only means something in first person.
    // There the right stick is the game's own camera stick, nothing turns the VR view, and the mod pushes nothing (no catch-up, no start-up kick).
    const bool gameCam = g_gameCamView.load(std::memory_order_relaxed) != 0;
    if (gameCam) { snap.on = false; catching = false; turnArmed = fabsf(rs[0]) < 0.35f; if (!stickBusy && !actionStickBusy(now)) { g.sThumbRX = axis(rs[0]); g.sThumbRY = axis(rs[1]); } nGameCamPolls++; }
    else if (bowHeld.load() && !stickBusy) { static bool aArmed = true; const float m = fmaxf(fabsf(rs[0]), fabsf(rs[1]));
        if (m < 0.35f) aArmed = true;
        else if (aArmed && m > 0.7f && !pouchOwnsSelection(now) && !rangedLoadPending &&
                (!rangedRestore.active||(!rangedRestore.start&&!ranged_slot::wrong(rangedRestore.last)))) { aArmed = false; bowArrowDir = bowStickButton(rs[0], rs[1]); bowArrowUntil = now + 90; nBowArrowType++; if (blowOnCfg && blowgunOn.load()) { dartL.forget(); dartItem = -1; blowEventAt = now; } else { arrowL.forget(); arrowItem = -1; }   /* 0.22.66 another ammo type: its item is not known until the next shot */
            logf("BOW: right stick %s -> the game's %s button (arrow type)", fabsf(rs[0]) >= fabsf(rs[1]) ? (rs[0] > 0 ? "right" : "left") : (rs[1] > 0 ? "up" : "down"), bowArrowDir == XB_B ? "B" : bowArrowDir == XB_X ? "X" : bowArrowDir == XB_Y ? "Y" : "A"); }
        turnArmed = false; }
    else if (!stickBusy) {
        if (cfg.turnSmooth) { if (rs[0] != 0.0f) { userTurn(-rs[0] * cfg.smoothGain * 150.0f * dt); turnSeq++; turnAt = now; moveCapture(30); } }   // stick right = turn right = yaw down (Z up)
        else {
            if (fabsf(rs[0]) < 0.35f) turnArmed = true;
            if (turnArmed && fabsf(rs[0]) > 0.7f) { userTurn(rs[0] > 0 ? -cfg.snapDeg : cfg.snapDeg); turnArmed = false; nSnaps++; turnSeq++; turnAt = now; moveCapture(30); }
        }
    }
    // 0.18.30 (owner: "the headset forward isn't set properly / keeps moving until I do a snap turn; at the start of the game do two very
    // quick, unnoticeable snap turns, one left and one right"): 1.2 s into gameplay (game start, and after any menu / load of 8 s or
    // more) the right stick is pushed left for 0.2 s and right for 0.2 s - what a snap turn's catch-up does to the game camera - while
    // every degree the game camera turns is taken off the view offset (as in a snap's catch-up), so the view itself does not move;
    // the turn counters / forward capture of a snap run too. Not while you are using the right stick.
    bool kicking = false;
    // The touchpad modifier plus a left camera kick is the game's FLUTE command.
    // Action chords own both right-stick axes, including their neutral lead/tail.
    const bool actionOwnsStick = actionStickBusy(now);
    if (now < wheel.tapUntil || now < gestUntil[0] || now < gestUntil[1] || now < extUntil) actionStickUntil = now + 150;
    if (lookAtNow) kickAt=0;
    if (kickAt && now >= kickAt && (actionOwnsStick || gameCam)) kickAt = now + 150;
    if (kickAt && now >= kickAt && gameYawOk.load() && !actionOwnsStick && !(g.wButtons & XB_RIGHT)) {
        const u64 t = now - kickAt;
        if (!r3Quiet && (t == 0 || (t < 400 && fabsf(rs[0]) < 0.2f))) { kicking = true; g.sThumbRX = axis(t < 200 ? -0.6f : 0.6f); bleedUntil = now + 250;
            static u64 lastKick = 0; if (lastKick != kickAt) { lastKick = kickAt; turnSeq++; moveCapture(30); nKicks++; logf("controls: start-up turn kick (right stick left then right under a still view)"); } }
        else if (t >= 400) { kickAt = 0; turnSeq++; moveCapture(30); }
        else kickAt = 0;   // you took the right stick: no kick
    }
    const bool chordBusy = kicking || actionOwnsStick || (g.wButtons & XB_RIGHT);   // 0.18.7: a played stick flick owns the stick
    const float yawOff = viewTurn.read().hold;
    // catch-up with hysteresis (0.18.12): starts above 2 deg, stops below 0.5 deg - the game camera's own inertia after the stick is
    // released only moves the offset (invisible), it no longer re-triggers small back-and-forth stick corrections
    if (fabsf(yawOff) > 2.0f) catching = true; else if (fabsf(yawOff) < 0.5f) catching = false;
    // 0.19.64 (owner, v67: "it doesn't shoot where it's pointing"; v67: no missile was made after any shot - the player's arrows are not the
    // CMissiles 0.19.60 / 0.19.63 turned): the game shoots along ITS camera (its aim reticle). While the bow is up, the game camera is steered
    // onto your bow's line - yaw by the right stick's x, pitch by its y - instead of onto your view; every degree it turns goes into the view
    // offset (as in the catch-up), so your view does not move. Its pitch direction is checked against the camera's answer and flipped if the
    // game's look is inverted (logged).
    const bool bowSteer = !gameCam && bowHeld.load() && bowWOk.load() && gameYawOk.load() && !chordBusy && !r3Quiet && !g_mythStandoff.load() && fabsf(rs[0]) < 0.2f && fabsf(rs[1]) < 0.2f;
    // 27 Nov (tester's video 27 Nov 23:18: the look-at circle "moves the wrong way" - look up and it drops, look left and it slides right): the game's
    // look-at mode works on the GAME camera (its arcs close onto a target as that camera comes onto it) and nothing turned that camera to the head: only
    // snap / smooth turns move it, and its pitch is never driven on foot. While the mode is up the camera is steered onto where your head looks, yaw and
    // pitch, by the right stick. As with the bow every degree it
    // turns goes into the view offset, so your view does not move. Your own right stick wins (a snap turn as ever). look_at_steer 0 = off.
    const bool lookSteer = !bowSteer && lookAtNow && !gameCam && headYawOk.load() && gameYawOk.load() && !chordBusy && !r3Quiet && !g_mythStandoff.load() && fabsf(rs[0]) < 0.2f && fabsf(rs[1]) < 0.2f;
    if (bowSteer) { const float ey = wrap180(bowYawW.load() - gameYaw.load()), ep = bowPitchW.load() - gamePitch.load();
        auto gain = [](float e) { const float a = fabsf(e); return a < 0.6f ? 0.0f : fminf(0.85f, fmaxf(0.12f, a / 18.0f)); };
        const float ky = gain(ey), kp = gain(ep); if (ky > 0.0f) g.sThumbRX = axis(ey > 0 ? -ky : ky); if (kp > 0.0f) g.sThumbRY = axis((ep > 0 ? kp : -kp) * bowPitchSign);
        if (ky > 0.0f || kp > 0.0f) { bleedUntil = now + 250; nBowSteer++; }
        /* 0.19.65: the 0.19.64 pitch-direction flip is gone - v68 flipped it back and forth (the camera's lag, not an inverted look) */ }
    else if (lookSteer) {
        const u64 ta=lookTgtAt.load();
        const float hy=headYawNow.load(), hp=headPitchNow.load();
        const float ty=lookTgtYawW.load(), tp=lookTgtPitchW.load();
        const bool onTarget=ta && now>=ta && now-ta<100 && lookTgtUse.load()==lookUse.load() &&
            lookTgtConfirm.load()==lookConfirmSeq.load() && world_ui_pieces::scoutFacing(hy,hp,ty,tp);
        const float ey=wrap180((onTarget?ty:hy)-gameYaw.load()), ep=(onTarget?tp:hp)-gamePitch.load();
        const float ky=world_ui_pieces::scoutAxis(ey,onTarget), kp=world_ui_pieces::scoutAxis(ep,onTarget);
        g.sThumbRX=axis(-ky); g.sThumbRY=axis(kp*bowPitchSign);
        if (ky!=0.f || kp!=0.f) { bleedUntil=now+250; ++nLookSteer; }
        static u64 told=0, lastUse=~u64(0);
        if(lastUse!=lookUse.load() || now-told>=3000) {
            lastUse=lookUse.load(); told=now;
            logf("controls: look-at mode use=%llu drive=%s head=%.1f %.1f camera=%.1f %.1f error=%.1f %.1f stick=%.2f %.2f steps=%llu",
                (unsigned long long)lastUse,onTarget?"assist":"head",hy,hp,gameYaw.load(),gamePitch.load(),ey,ep,-ky,kp*bowPitchSign,(unsigned long long)nLookSteer.load());
        }
    }
    else if (catching && gameYawOk.load() && !chordBusy && !r3Quiet && !g_mythStandoff.load() && !gameCam) {   /* 0.19.29 (owner, v49: "the camera kept fighting itself trying to turn to the right enemy"): no catch-up stick in a standoff */   // catch-up: the stick turns the game camera toward the view (right stick + = right)
        const float k = fminf(0.8f, fmaxf(0.25f, fabsf(yawOff) / 25.0f)); g.sThumbRX = axis(yawOff < 0 ? k : -k); bleedUntil = now + 250; }
    // The attack mask can outlast the hand animation. Only exempt the Y
    // owned by an active post-kill selection, never an ordinary face button.
    { const u32 bm = blockMask.load() & ~(selectionY ? (u32)XB_Y : 0u); if (bm && (g.wButtons & (WORD)(bm & 0xFFFF))) { g.wButtons &= (WORD)~(bm & 0xFFFF); nBlocked++; }
      if ((bm & OX_RT) && g.bRightTrigger) { g.bRightTrigger = 0; nBlocked++; } if ((bm & OX_LT) && g.bLeftTrigger) { g.bLeftTrigger = 0; nBlocked++; } }
    // Separate the pre-equipment modifier from long-bow Right until
    // all selections have been resolved. Camera gating above sees both.
    bool earlyRight=(g.wButtons&XB_RIGHT)!=0;
    g.wButtons&=(WORD)~XB_RIGHT;
    bow::In bi{};
    if (bowOn || ridingNow) {
        bi.bodyYawOffset=itemBodyOffset(now);
        const bool freeForBow=thrLeftFree.load() && !thrHeld[0].load() && !thrHeld[1].load();
        for (int h=0;h<2;++h)
            bi.permitPress[h]=(itemPress&(1u<<h)) && freeForBow && gotHead;
        for (int k=0;k<3;++k) bi.head[k]=head.p[k];
        for (int k=0;k<4;++k) bi.headQ[k]=head.q[k];
        for (int h=0;h<2;++h) {
            bi.valid[h]=bow::trackedGrip(hd[h].poseValid,hd[h].grip.p,hd[h].squeeze,gotHead);
            for (int k=0;k<3;++k) bi.hand[h][k]=hd[h].grip.p[k];
            bi.grip[h]=hd[h].squeeze;
        }
    }
    if (bowOn) {
        if (bowCfg.guarded()) {   // a lost hand is published at the room's origin: the bow and the arrow stay where it was last seen (bow::HandKeep holds its grip)
            static float seen[2][3] = {}; static bool have[2] = {false, false};
            for (int h = 0; h < 2; h++) { if (bi.valid[h]) { memcpy(seen[h], bi.hand[h], 12); have[h] = true; } else if (have[h]) memcpy(bi.hand[h], seen[h], 12); } }
        // Nocking always tests the calibrated, unsteered grip. Feeding the
        // drawn line back here would move the catch and draw reference.
        if (hd[0].poseValid & 2)
            sampleRangedAxes(hd[0].aim.q, blowOnCfg && blowgunOn.load(), bi);
        // The input owner retains the last valid basis during a short loss.
        // Other threads only see complete samples through readBowPose().
        static BowPose bowNext{};
        const float ctrlRay[3] = {0, 0, -1}, ctrlUp[3] = {0, 1, 0};
        if (hd[1].poseValid & 2) qRot(hd[1].aim.q, ctrlRay, bowNext.arrowDir);
        if (hd[0].poseValid & 2) {
            qRot(hd[0].aim.q, ctrlRay, bowNext.ctrlFwd);
            qRot(hd[0].aim.q, ctrlUp, bowNext.gripUp);
        }
        int invNow[ammo::N_ITEMS]; {   // 0.22.66 (docs/OPEN_ISSUES_0_22_6x.md §3; ammo.h): the bow's / blowgun's ammo item, learned from the game's payment after our shot; its count from the inventory
            static u64 seenSeq = 0; const u64 sq = paySeq.load(); if (sq != seenSeq) { seenSeq = sq; const int it = payItem.load(), am = payAmt.load(); const u64 at = payAt.load(); const bool bl = blowOnCfg && blowgunOn.load() != 0;
                // Never learn the inventory cost of a pouch item as an arrow or dart.
                bool pouchPayment=false;
                for(int k=1;k<GW_N;++k)pouchPayment|=it==gwInfo[k].item;
                if (!pouchPayment && (bl ? dartL : arrowL).paid(it, am, at)) { (bl ? dartItem : arrowItem) = it; logf("AMMO: the %s shoots inventory item %d (%d left after this shot)", bl ? "blowgun" : "bow", it, invCnt[it].load()); } }
            const bool fresh = invAt.load() && now - invAt.load() < 1000; for (int k = 0; k < ammo::N_ITEMS; k++) invNow[k] = fresh ? invCnt[k].load() : -1; }
        bi.lTrig = hd[0].trigger; bi.yBtn = (hd[0].buttons & GV_BTN_SECONDARY) != 0 && !pouchOwnsSelection(now); bi.allowed = !ctxFlat && hv && bowAllowed.load() != 0; bi.longbow = bowLong.load() != 0; bi.dt = bowDt; bi.haveBow = bowUnlocked.load() == 1; bi.arrows = arrowL.count(invNow) >= 0 ? arrowL.count(invNow) : bowArrows.load(); { static u64 seenGs = 0; const u64 gs = bowGameShotAt.load(); bi.gameShot = gs != seenGs; seenGs = gs; }
        { const int g = gameBlowgun.load(); if (!gwReadingBusy(now) && blowSel.gameRead(g, now)) logf("BLOWGUN: the game's ranged weapon reading changed to the %s - not followed (0.22.109: your last X / Y decides; the mod keeps the %s)", g ? "blowgun" : "bow", blowSel.on ? "blowgun" : "bow"); }   /* 0.22.67 only a change (Jin+0x2618 is the last aimed) */
        const bool blowNow = blowOnCfg && blowgunOn.load() != 0; if (blowNow) bi.arrows = 0;   // 0.22.65 the blowgun: no arrows over the right shoulder, no string, no draw - its own machine below
        const bool physicalBow=bowCfg.vrHandling && releaseSolveReady.load();
        bi.stow = blowNow;
        bi.gameDrawing = drawnInput == ArmedRange::Ready || drawnInput == ArmedRange::Bow;
        // Avoid switching to another slot underneath a committed shot.
        if (bowPress.active) { bi.yBtn=false; bi.permitPress[1]=false; }
        bow::Out bo;
        const bool wasHeld = bowSys.bowSt == bow::B_HELD;
        const bool hadArrow = bowSys.arrow != bow::A_NONE;
        if (bowSamples.interrupted) bowSys.returnS=bowSys.offStringS=bowSys.slackS=0;
        bowSys.step(bi, bowCfg, bo);
        blow::Out blo; {   // the blowgun (blow.h): the tube at your mouth, a breath on the right trigger, let go to shoot
            blow::In wi; const float *q = bi.headQ; const float x = q[0], y = q[1], z = q[2], w = q[3];
            const float fwd[3] = {-(2 * (x * z + w * y)), -(2 * (y * z - w * x)), -(1 - 2 * (x * x + y * y))}, upv[3] = {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)};
            for (int k = 0; k < 3; k++) { wi.mouth[k] = bi.head[k] + fwd[k] * blowMouthFwdM - upv[k] * blowMouthDownM; wi.headFwd[k] = fwd[k]; wi.tubeAxis[k] = bi.bowFwd[k]; wi.mouthpiece[k] = bi.hand[0][k] - bi.bowFwd[k] * blowPieceM; }
            wi.rTrig = hd[1].trigger; wi.rStick[0] = rs[0]; wi.rStick[1] = rs[1]; wi.darts = dartL.count(invNow); wi.held = blowNow && bowSys.bowSt == bow::B_HELD && bi.fwdOk; wi.allowed = bi.allowed; wi.dt = dt; wi.t = now;
            blowSys.step(wi, blowCfg, blo);
            if(blo.fire && drawnInput!=ArmedRange::Tube){
                blo.fire=false;blo.pulseL=blo.pulseR=0;blo.ev="release while ranged input was waiting";
            }
            if (blo.ev && *blo.ev) logf("BLOWGUN: %s (breath %.0f %%)", blo.ev, 100.0f * blo.breath);
            if (blo.fire) { blowKickAt = now; blowKickBreath = blo.breath; }   // 0.22.112 the shot's kick
            blowBreathing = blowSys.breathing ? 1 : 0; blowBreathNow = blowSys.breath; blowBreathAt = blowSys.breathAt;
            if (blo.fire) { nBlowShots++; dartL.shot(now); bowReleaseAt = 0; blowEventAt = now; for (int c = 0; c < 3; c++) bowShotDir[c] = bowAim[c].load(); bowShotDraw = 1.0f; /* a dart has no draw: the last bow shot's draw must not set its power */ bowShotAt = now; }
            if (blo.aimRestart) { nBlowLetOut++; blowL2DropUntil = now + 60; blowEventAt = now; }
            if (blo.fire) { pulseHeld(0, fmaxf(blo.pulseL, 0.6f), 90u); pulseHeld(1, fmaxf(blo.pulseR, 0.5f), 60u); } else { if (blo.pulseL > 0.0f) pulse(0, blo.pulseL, 30u); if (blo.pulseR > 0.0f) pulse(1, blo.pulseR, 40); }   /* 0.22.112 the shot held through the game's rumble */   /* 0.22.68 (owner: "have rumble in the left hand when firing the bowgun as well" - 0.4 for 30 ms went unnoticed): the shot 0.6 for 90 ms in the left hand */
            { static u64 lh = 0; if (blo.hum > 0.0f && now - lh > 120) { lh = now; pulse(1, blo.hum, 40); } }
            // 0.22.113 (owner: "the left controller rumble when firing the bowgun takes way too long to begin - have it start once you begin holding down the
            // shoot trigger"): the left hand rumbles from the breath's first moment, growing with it, until the shot (its own kick then) or the let-out
            { static u64 ll = 0; if (blowSys.breathing && now - ll >= 40) { ll = now; pulseHeld(0, blowLeftHum(blowSys.breath), 70u); } }
            { static u64 ls = 0; if (wi.held && now - ls > 1000) { ls = now; logf("   BLOW/s: %s | the mouthpiece %.1f cm from your mouth | shots %llu, breaths let out %llu | grip roll %.0f deg, flip %d, along %.1f cm, up %.1f cm, wrist turned %.0f deg to face the forearm + %.0f yours | hand poses kept off the turn %llu, put back on the IK wrist %llu (last %.1f cm off) | the tube as drawn %.0f deg from the aim line, %.0f deg above level (the aim line %.0f)", blowSys.atMouth ? "at your mouth" : "away from your mouth",
                  100.0f * sqrtf((wi.mouthpiece[0] - wi.mouth[0]) * (wi.mouthpiece[0] - wi.mouth[0]) + (wi.mouthpiece[1] - wi.mouth[1]) * (wi.mouthpiece[1] - wi.mouth[1]) + (wi.mouthpiece[2] - wi.mouth[2]) * (wi.mouthpiece[2] - wi.mouth[2])),
                  (unsigned long long)nBlowShots.load(), (unsigned long long)nBlowLetOut.load(), blowRollDeg.load(), blowFlip.load(), blowAlongCm.load(), blowUpCm.load(), blowAutoDeg.load(), blowHandDeg.load(), (unsigned long long)nBlowHandKept.load(), (unsigned long long)nBlowWristFixed.load(), blowWristCm.load(),
                  blowTubeDrawnOk.load() ? 57.2958f * acosf(fmaxf(-1.0f, fminf(1.0f, blowTubeDrawn[0].load() * wi.tubeAxis[0] + blowTubeDrawn[1].load() * wi.tubeAxis[1] + blowTubeDrawn[2].load() * wi.tubeAxis[2]))) : -1.0f,
                  57.2958f * asinf(fmaxf(-1.0f, fminf(1.0f, blowTubeDrawn[1].load()))), 57.2958f * asinf(fmaxf(-1.0f, fminf(1.0f, wi.tubeAxis[1])))); } } }
        // Read the native attachment exactly once for both the release decision
        // and slot selection. A late replacement must never drop RT under LT.
        if(loadBowLazy.exchange(0)){rangedLoadPending=true;gwGameSel=-1;rangedRestore.stop(rangedChannel);}
        if(bo.aimHold && !pouchOwnsSelection(now))shoulderScope.observe(now);
        const bool lostSlot=bi.gameDrawing && bo.aimHold && bowCfg.guarded() &&
            (!shoulderScope.reached || ranged_slot::wrong(shoulderScope.seen) || rangedLoadPending || blowNow);
        if(lostSlot){
            bo.cancelDraw=true;bo.fired=false;
            bo.pulseHand=-1;bo.ev="bow draw cancelled before native weapon reselection";
        }
        if(bo.fired && drawnInput!=(physicalBow?ArmedRange::Ready:ArmedRange::Bow)){
            bo.fired=false;bo.pulseHand=-1;bo.ev="draw released while ranged input was waiting";
        }
        if (bo.ev) { logf("BOW: %s", bo.ev); if (bowSys.bowSt == bow::B_HELD && !wasHeld) nBowTaken++; if (!hadArrow && bowSys.arrow == bow::A_HAND) bowArrowTakenAt = now; }   /* 0.22.27 the arrow-count scan's before-picture */
        if (bo.fired && !physicalBow) { nBowShots++; logf("BOW: shot at %.0f %% of the draw (%s)", 100.0f * (bowDraw.load()), bowLong.load() ? "long bow" : "half bow"); }
        if (bo.pulseHand >= 0) { if (!wasHeld && bowSys.bowSt == bow::B_HELD) pulseGrab(bo.pulseHand, bo.pulseAmp, (u32)bo.pulseMs); else pulse(bo.pulseHand, bo.pulseAmp, (u32)bo.pulseMs); if (bo.pulseBoth) pulse(1 - bo.pulseHand, bo.pulseAmp, (u32)bo.pulseMs); }   /* 0.22.33 the draw's tension in both hands */
        if (bo.tapConcentrate) { bowTapR3Until = now + ranged_slot::FocusTap::waitMs; nBowConc++; }   /* the request's deadline; the 80 ms press is made by FocusTap once the game's aim is steady */
        if (bo.tapSwitch) { arrowL.forget(); arrowItem = -1; const bool fromBlow = blowgunOn.load() != 0; blowSel.bowSwitch(now); blowgunOn = 0; bowTapSwUntil = now + 90; if (!fromBlow) bowLong = !bowLong.load();   /* 0.22.107 Y from the blowgun: back to the bow you had (no half / long flip) */ bowSwitchDir = bowLong.load() ? bowLongDir : bowHalfDir; nBowSwitch++; logf("BOW: switch -> the %s (the game's L2 + D-pad %s); its draw length, speed and weight from now on", bowLong.load() ? "long bow" : "half bow", bowSwitchDir == 0x8u ? "right" : bowSwitchDir == 0x1u ? "up" : bowSwitchDir == 0x4u ? "left" : "down"); }
        // Save the direction and power actually shown before easing off the string.
        static bow::BowAim aim;
        const bool blowUpNow = blowOnCfg && blowgunOn.load();
        if (!wasHeld || bowNext.blowgun != blowUpNow) aim = {};
        if (blowUpNow != blowNow && (hd[0].poseValid & 2))
            sampleRangedAxes(hd[0].aim.q, blowUpNow, bi);
        if (bo.fired && physicalBow) {
            if (aim.ready && bowNext.aim.valid && !bowPress.active && !blowUpNow) {
                float pos[3];
                for(int k=0;k<3;++k) pos[k]=bowHandPos[k].load();
                bowPress.start(now,bowNext.aim.direction,pos,bowDraw.load());
            }
        } else if (bo.fired) {
            arrowL.shot(now);
            if (aim.ready) {
                for (int k = 0; k < 3; ++k) bowShotDir[k] = bowNext.aim.direction[k];
                bowReleaseAt=0; bowShotDraw = bowDraw.load(); bowShotAt = now;
            }
        }
        bowNext.blowgun = blowUpNow;
        bowNext.longBow = bowLong.load() != 0;
        if (bowSys.bowSt != bow::B_HELD) aim = {};
        else if (bi.fwdOk) {
            if (blowUpNow) {
                // Darts keep the tube's own calibration, weight and polling time.
                bowSteadyTauNow = aim.step(bi.bowFwd, dt, blowWeight.load(), false, bowSteadyS, bowSteadySlow, bowSteadyFast);
            } else {
                bowSteadyTauNow = aim.update(bowSys, bowCfg, bi, bo.fired,
                    bowNext.longBow ? bowWeightLong : bowWeight, bowSteady, bowSteadyS, bowSteadySlow, bowSteadyFast);
                if (aim.steering && bi.dt > 0) {
                    nBowAnchored++;
                    if (bowSteady) nBowSteady++;
                }
            }
        }
        bowNext.pivot = !blowUpNow && aim.pivot();
        bowNext.aim.valid = aim.ready && bowSys.bowSt == bow::B_HELD;
        auto &shown = bowNext.aim.direction;
        memcpy(shown, aim.direction, sizeof shown);
        if (bo.tremor > 0.f) {
            static float shake = 0;
            shake = fmodf(shake + bi.dt, 1.f);
            bow::tremble(aim.direction, bo.tremor, shake, shown);
        }
        for (int k = 0; k < 3; ++k) {
            bowNext.gripRot[k] = blowUpNow ? blowRot[k].load() : bowRot[k].load();
            bowAim[k] = shown[k]; bowRet[k] = bi.hand[0][k] + shown[k] * bowRetM;
            bowHandPos[k] = bi.hand[0][k];
        }
        bowNext.gripRot[2] += bowTurnZDeg;
        { float r[3], f[3]; bow::yawBasis(bi.headQ, r, f); for (int c = 0; c < 3; c++) { bowAmmo[c] = bi.hand[0][c] + r[c] * bowAmmoSideM; bowTypePos[c] = bi.hand[0][c] - r[c] * bowAmmoSideM; } }
        bowAimOk = bowNext.aim.valid ? 1 : 0;
        // Before the arrow's state, so a pose that sees it nocked also sees when
        if (!bowCfg.vrHandling || bowSys.arrow != bow::A_NOCKED) bowNockedAt = 0; else if (bowArrowSt.load() != bow::A_NOCKED) bowNockedAt = GetTickCount64();
        // An ordinary grip opened just after a release still owes the
        // game an RT-up edge. Never keep aim across a menu, a slot
        // replacement or loss of control.
        const bool finishing=bowPress.active && drawnInput==ArmedRange::Bow && !bo.aimHold &&
            bi.allowed && !ctxFlat && !blowNow && !rangedLoadPending && !pouchOwnsSelection(now);
        if(finishing)shoulderScope.observe(now);
        const bool finishHere=finishing && !ranged_slot::wrong(shoulderScope.seen);
        const bool abortPress=bowPress.active && (!physicalBow || !bi.allowed || blowUpNow ||
            lostSlot || (!bo.aimHold && !finishHere) || !shoulderScope.reached || bi.gameShot);
        if(abortPress)bowPress={};
        // Only an interrupted *native* press needs a cancel. Easing off
        // a held string never drops LT, even after repeated re-draws.
        if (!bowCfg.guarded() || ctxFlat) bowCancel = {};
        const int cancelStep = bowCfg.guarded() && !ctxFlat ? bowCancel.step(now, drawnInput == ArmedRange::Bow, bo.cancelDraw || abortPress, bo.aimHold || finishHere) : (int)bow::CancelGate::Idle;
        const bool aimLetGo = cancelStep == bow::CancelGate::AimOff || cancelStep == bow::CancelGate::BothOff;
        bowSwapBlocked = bowCfg.guarded() && (bowSys.arrow == bow::A_NOCKED || bowPress.active || cancelStep);
        if (aimLetGo && now < bowTapSwUntil) bowTapSwUntil = now + 90;   // Y just now: its D-pad waits for the aim (without it, it is another button)
        if (!bo.aimHold || !wasHeld || ctxFlat || blowNow || !bowCfg.guarded()) bowCancelAt = 0;
        else if (bo.cancelDraw && cancelStep == bow::CancelGate::AimOff) bowCancelAt = GetTickCount64();
        bowHeld = bo.aimHold ? 1 : 0; bowDraw = bo.draw; bowArrowSt = bowSys.arrow;
        bowNext.arrowState = bowSys.arrow; bowNext.draw = bo.draw;
        bowNext.nockedAt = bowNockedAt.load(); bowNext.cancelAt = bowCancelAt.load();
        publishBowPose(bowNext);
        if (bo.aimHold && S) S->bowHeldMs = (LONG)(u32)GetTickCount64();   // 0.22.27 (owner: "make sure the forearm HUD doesn't appear when holding the bow"; shared v23): the host keeps the forearm panel off
        static u64 bowHeldFrom = 0; if (!bo.aimHold) bowHeldFrom = 0; static ranged_slot::FocusTap bowConcTap; if (!bo.aimHold) { bowConcTap = {}; bowTapR3Until = 0; }   /* 29 Nov when your bow came up (the aim re-press below) */
        if (bo.aimHold) {
            g.wButtons &= (WORD)~(XB_BACK | XB_X | XB_Y | XB_R3);   // Focus (left trigger), quick attack (Y): not while the bow is up
            // 0.22.34 the game's draw starts only once the game has its next arrow back on the bow after the last shot (bow::gameDrawReady)
            static bool pressing = false; static u64 waitFrom = 0;
            if (!bo.drawHold) { if (waitFrom && !pressing) logf("BOW: the draw was let go while the game was still putting its next arrow on the string (%llu ms waited)", (unsigned long long)(now - waitFrom)); pressing = false; waitFrom = 0; }
            else if (!pressing) { if (bow::gameDrawReady(now, bowShotAt.load() > bowGameShotAt.load() ? bowShotAt.load() : bowGameShotAt.load(), gameArrowAwayAt.load(), gameArrowRestAt.load(), 2500)) { pressing = true; if (waitFrom) logf("BOW: the game's arrow is back on the bow - draw ready now (%llu ms after your draw began)", (unsigned long long)(now - waitFrom)); waitFrom = 0; }
                                  else if (!waitFrom) { waitFrom = now; nDrawWaits++; logf("BOW: drawn %llu ms after the last shot - the game is still putting its next arrow on the string; its draw waits for it", (unsigned long long)(now - bowShotAt.load())); } }
            g.bLeftTrigger = 255;
            g.bRightTrigger = (physicalBow ? bowPress.active : pressing) ? 255 : 0;
            bool gameBowGone = false;
            if (cancelStep) bowHeldFrom = GetTickCount64();   // the aim let go on purpose: the game brings its bow up afresh, so the re-press below waits as after a take
            // 29 Nov (owner: "stop the bow from vanishing"; tester's videos 28 Nov 04:10 / 12:42 / 12:34): the game's aim is the left trigger HELD, and the mod
            // holds it for as long as your bow is up. When the game drops its aim by itself - a hit's stagger, its own sword coming out on the horse - it does
            // not always take the still-held trigger as a new aim: your bow stayed up with no bow in the game. While the pose job reports the game's bow NOT
            // at Jin's hand (bowApply, fresh within 200 ms, and not at the hand for 400 ms) the trigger is let go for 130 ms, at most every 1.5 s - a new press -
            // until the game has its bow up again. Never for the blowgun (its own trigger rules), never in the first 600 ms after you took the bow.
            { static u64 repAt = 0; static std::atomic<u64> nRep{0}; const u64 t = GetTickCount64(); if (!bowHeldFrom) { bowHeldFrom = t; repAt = 0; } const u64 heldFrom = bowHeldFrom;
              const u64 at = bowGameAtHandAt.load(), aw = bowGameAwayAt.load();
              /* never while the game is still bringing its bow up: only once it HAD the bow at the hand since you took yours and lost it, or after 2.5 s without it; and 1.5 s between presses, so its raise is never cut short */
              const bool hadIt = at && at >= heldFrom; const bool away = !blowNow && aw && t >= aw && t - aw < 200 && (!at || at < aw) && (!at || t - at > 400) && (hadIt ? t - heldFrom > 600 : t - heldFrom > 2500);
              if (away && t - repAt > 1500) { repAt = t; const u64 n = ++nRep; if (n <= 30 || n % 50 == 0) logf("BOW: your bow is up but the game has no bow at Jin's hand (its bow joint %.0f cm away) - the game's aim (left trigger) is let go for 130 ms and pressed again (%llu so far)", (double)bowGameAwayCm.load(), (unsigned long long)n); }
              gameBowGone = away; if (away && repAt && t - repAt < 130) { g.bLeftTrigger = 0; g.bRightTrigger = 0; } }
            if (blowNow) { g.bRightTrigger = blo.rtHold ? 255 : 0; if (now < blowL2DropUntil) g.bLeftTrigger = 0; }   // 0.22.65 the blowgun: R2 is the breath, an early let-out takes the game's aim again
            if (aimLetGo) g.bLeftTrigger=g.bRightTrigger=0; else if (cancelStep && !blowNow) g.bRightTrigger = 0;   // the draw undone without a shot, then aimed again
            // A crouch / stand click made before the bow came up finishes first, with the aim off: masked it would be lost, and with the aim it would be Concentration
            if ((cfg.out[C_RSTICKCLICK].m & XB_R3) && ranged_slot::finishClick(now, r3From, 150, r3Free)) { g.bLeftTrigger = g.bRightTrigger = 0; if (now >= r3From) g.wButtons |= XB_R3; }
            const bool selecting=now<bowTapSwUntil && !aimLetGo;
            if(selecting)g.wButtons|=(WORD)bowSwitchDir;
            const bool manual=selecting || (blowNow && now<wheel.tapUntil && (wheel.tapMask & XB_DOWN));
            const bool inhibit=restoreShoulder(shoulderScope,now,g.bLeftTrigger>=128,manual,blowNow,g,earlyRight);
            // Concentration (the left trigger): only on an aim the game has been sent long enough to be aiming, else this click is its crouch / stand
            if(bowConcTap.step(now,g.bLeftTrigger>=128,!inhibit && !gameBowGone,bowTapR3Until))g.wButtons|=XB_R3;   // nor while the game has no bow in its hand: it is not aiming then
            const bool aimReady=!inhibit && g.bLeftTrigger>=128 && !cancelStep;
            if(bowPress.active && !aimReady) {
                // The slot changed after RT-down. Cancel before reselection.
                if(drawnInput==ArmedRange::Bow && !cancelStep) {
                    bowCancel.step(now,true,true,false);
                    g.bLeftTrigger=0;g.bRightTrigger=255;
                }
                bowPress={};
            }
            drawnInput=aimReady && g.bRightTrigger>=128 ?
                (blowNow?ArmedRange::Tube:ArmedRange::Bow) :
                (physicalBow && aimReady && !blowNow && pressing && !lostSlot ?
                    ArmedRange::Ready : ArmedRange::None);
            if(!inhibit && now<bowArrowUntil && g.bLeftTrigger>=128)g.wButtons|=(WORD)bowArrowDir;   // an arrow type only with the aim: without it this button is jump / dodge / attack
            else if(inhibit)bowArrowUntil=0;
        }
        if (bowPress.active && !cancelStep && (finishHere || bowPress.due(now,freshInput))) {
            // The native shot is the falling edge. Publish the saved line
            // and timestamp the reload once, on that edge.
            g.bLeftTrigger=255;g.bRightTrigger=0;
            for (int k=0;k<3;++k) {
                bowShotDir[k]=bowPress.dir[k];bowReleaseHand[k]=bowPress.origin[k];
            }
            bowShotDraw=bowPress.draw;
            bowReleaseAt=now; bowShotAt=now;
            arrowL.shot(now);++nBowShots;
            logf("BOW: shot at %.0f %% of the draw (%s), release press %llu ms",
                100.0f*bowPress.draw,bowLong.load()?"long bow":"half bow",(unsigned long long)(now-bowPress.at));
            bowPress={};drawnInput=ArmedRange::None;
        }
    }
    {   // 0.22.71 bow_select_on_load: after a load, the game's L2 held 450 ms with the mod's bow's D-pad tapped from 150 to 300 ms - the bow selected (not drawn: no R2)
        const u64 lb = loadBowAt.load(); if (lb && bowCancel.phase==bow::CancelGate::Idle && !bowHeld.load() && !thrHeld[0].load() && !thrHeld[1].load() && !aimedReleaseBusy(now) && now >= lb && now - lb < 450) { gwGameSel = 0; if (thrHudUntil.load() < lb + 1500) thrHudUntil = lb + 1500; g.bLeftTrigger = 255;   /* 0.22.101 (owner: "whenever I load into the game, the bow HUD pops up") the HUD off through it */ g.bRightTrigger = 0; if (now - lb >= 150 && now - lb < 300) g.wButtons |= (WORD)(bowLong.load() ? bowLongDir : bowHalfDir); } }
    static LONG64 bowGestureSample=-1;
    const bool newBowGestureSample=smp!=bowGestureSample;
    if(newBowGestureSample)bowGestureSample=smp;
    if (newBowGestureSample && hv && bowGestCfg.load() && (head.q[0] != 0.0f || head.q[1] != 0.0f || head.q[2] != 0.0f || head.q[3] != 0.0f)) {   // 0.22.67 THE BOW (owner: "bowing never triggered"; wipe.h bowg had no glue)
        // 0.22.228: head down past 30 deg, the NECK 8 cm forward and not down more than twice that, hands low beside where you stand, 0.4 s -> the game's bow (touchpad swipe down with the sword sheathed,
        // research R2: action 0xA2B5F396F686B6AD). Allowed from the game thread (sheathed, nothing held, no fight near, not riding / aiming)
        static bowg::Sys bgs; static bowg::Cfg bgc; static float ref[3] = {0, 0, 0}, lastH[2][3]; static bool refOk = false, lastOk = false; static u64 lastT = 0; static std::atomic<u64> nBows{0};
        const float x = head.q[0], y = head.q[1], z = head.q[2], w = head.q[3]; const float fwd[3] = {-(2 * (x * z + w * y)), -(2 * (y * z - w * x)), -(1 - 2 * (x * x + y * y))};
        // 0.22.228 the neck pivot (13 cm under / 8 cm behind the eyes, turned with the head): a pitched head alone moves the eyes, not this
        float neck[3]; { const float v[3] = {0.0f, -0.13f, 0.08f}; const float tx = 2 * (y * v[2] - z * v[1]), ty = 2 * (z * v[0] - x * v[2]), tz = 2 * (x * v[1] - y * v[0]);
            neck[0] = head.p[0] + v[0] + w * tx + (y * tz - z * ty); neck[1] = head.p[1] + v[1] + w * ty + (z * tx - x * tz); neck[2] = head.p[2] + v[2] + w * tz + (x * ty - y * tx); }
        bowg::In gi{}; for (int k = 0; k < 3; k++) gi.head[k] = neck[k]; gi.pitchDeg = asinf(fmaxf(-1.0f, fminf(1.0f, -fwd[1]))) * 57.29578f;
        { const float l = sqrtf(fwd[0] * fwd[0] + fwd[2] * fwd[2]); if (l > 1e-3f) { gi.fwd[0] = fwd[0] / l; gi.fwd[1] = 0; gi.fwd[2] = fwd[2] / l; } else { gi.fwd[0] = 0; gi.fwd[1] = 0; gi.fwd[2] = -1; } }
        const float dts = lastT && now > lastT ? (float)(now - lastT) / 1000.0f : 0.0f; lastT = now;
        if (!refOk) { memcpy(ref, neck, 12); refOk = true; } else if (gi.pitchDeg < bgc.releaseDeg && dts > 0.0f) { const float k = fminf(1.0f, dts / 1.5f); for (int c = 0; c < 3; c++) ref[c] += (neck[c] - ref[c]) * k; }
        memcpy(gi.standRef, ref, 12); const bool hOk = (hd[0].poseValid & 1) && (hd[1].poseValid & 1);
        for (int h = 0; h < 2; h++) { for (int c = 0; c < 3; c++) gi.hand[h][c] = hd[h].grip.p[c]; if (lastOk && dts > 0.0f) { const float d[3] = {hd[h].grip.p[0] - lastH[h][0], hd[h].grip.p[1] - lastH[h][1], hd[h].grip.p[2] - lastH[h][2]}; gi.handV[h] = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / dts; } memcpy(lastH[h], hd[h].grip.p, 12); }
        lastOk = hOk; gi.allowed = hOk && bowGestOk.load() != 0 && now - bowGestOkAt.load() < 300 && !bowHeld.load(); gi.t = now;
        bowg::Out go; bgs.step(gi, bgc, go);
        const bool bowTest = bowGestTest.exchange(0) != 0;
        if (go.fire || bowTest) { nBows++; requestChord(XB_RIGHT | OX_RSD); pulse(0, 0.3f, 40); pulse(1, 0.3f, 40); bowGestAt = now; { const u64 e = now + 3000; if (bowGestMaskUntil.load() < e) bowGestMaskUntil = e; } bowTraceFrom = now; bowTraceUntil = now + 6000;
            logf("BOW (gesture): %s - the game's bow asked for (touchpad swipe down); its animation is kept off the drawn body; bows %llu", bowTest ? "near.txt bowtest" : "you bowed", (unsigned long long)nBows.load()); }
        { static u64 ls = 0; if (go.held || (gi.pitchDeg > bgc.pitchDeg && now - ls > 1000)) { if (now - ls > 1000) { ls = now; logf("   BOWG/s: head %.0f deg down, neck %.0f cm forward / %.0f cm down from standing | hands (from where you stand) left %.0f cm below, %.0f ahead; right %.0f below, %.0f ahead; %.1f / %.1f m/s | %s", gi.pitchDeg,
              100.0f * ((neck[0] - ref[0]) * gi.fwd[0] + (neck[2] - ref[2]) * gi.fwd[2]), 100.0f * (ref[1] - neck[1]),
              100.0f * (ref[1] - gi.hand[0][1]), 100.0f * ((gi.hand[0][0] - ref[0]) * gi.fwd[0] + (gi.hand[0][2] - ref[2]) * gi.fwd[2]), 100.0f * (ref[1] - gi.hand[1][1]), 100.0f * ((gi.hand[1][0] - ref[0]) * gi.fwd[0] + (gi.hand[1][2] - ref[2]) * gi.fwd[2]), gi.handV[0], gi.handV[1],
              go.held ? "holding the bow" : go.why ? go.why : ""); } } } }
    if (thrOn) {   // 0.22.57 throwables (throw.h): stepped once per new pose snapshot, at the poses' own display time
        static LONG64 thrSmp = -1; static int64_t t0 = 0; const int64_t it=handTime;
        if (smp != thrSmp && it) { thrSmp = smp; if (!t0) t0 = it;
            thr::In ti{}; for (int k = 0; k < 3; k++) ti.head[k] = head.p[k]; for (int k = 0; k < 4; k++) ti.headQ[k] = head.q[k];
            grab_zone::bodyForward(head.q,itemBodyOffset(now),ti.bodyFwd);
            for (int h=0;h<2;++h)
                ti.permitPress[h]=(itemPress&(1u<<h)) && gotHead;
            for (int h = 0; h < 2; h++) { ti.valid[h] = (hd[h].poseValid & 1) != 0; for (int k = 0; k < 3; k++) ti.hand[h][k] = hd[h].grip.p[k]; ti.grip[h] = hd[h].squeeze; }
            ti.allowed = !pouchDuel && !ctxFlat && hv && thrAllowed.load() != 0 && !bowHeld.load(); ti.handFree[1] = thrKatanaFree.load() != 0; ti.handFree[0] = thrLeftFree.load() != 0;   // 0.22.58 either hand, either place, when that hand is free
            // Either poll order: an available sheath wins the overlap on
            // the left hip. A center/deep reach still uses the normal pouch.
            if(ti.allowed && ti.handFree[0] && gotHead && live && (physical[1].poseValid&21u)==21u &&
               movingSheath.reserves(now,headTime,handTime,head,physical[0]))ti.handFree[0]=false;
            { const u64 sa = thrKStockAt.load(); ti.kunai = sa && now - sa < 1000 ? thrKStock.load() : -1; }   // 0.22.59 the kunai in stock (inventory item 15); not read lately: -1 (the game's own throw decides)
            {   // 0.22.80 the ghost weapons you can throw now: unlocked (a capacity) and in stock, in cycling order; none while the inventory is not read (fail closed)
                int gn = 0; const u64 ia = invAt.load(); const bool fresh = ia && now - ia < 1000;
                if (gwOn && fresh) for (int k = 1; k < GW_N; k++) { const int it = gwInfo[k].item; if (invCap[it].load() > 0 && invCnt[it].load() > 0 && !(thrQuickHip && !gwInfo[k].aimed)) ti.gadgetList[gn++] = k; }   // 0.22.92 the pouch: the aimed three only
                if (thrQuickHip) {   // 0.22.92 the hip's quick list: the kunai, the sticky bomb, the smoke bomb (unlocked, in stock); the selection follows the game's quick-fire choice when nothing from the hip is held
                    int qn = 0; if (ti.kunai != 0) ti.quickList[qn++] = thr::QK_KUNAI;
                    if (gwOn && fresh) for (int k : {GW_STICKY, GW_SMOKE}) { const int it = gwInfo[k].item; if (invCap[it].load() > 0 && invCnt[it].load() > 0) ti.quickList[qn++] = k; }
                    ti.quickN = qn; bool heldQ = false; for (int h = 0; h < 2; h++) heldQ |= thrSys.h[h].held != thr::NONE && thrSys.h[h].src == 0;
                    bool inQ = false; for (int i = 0; i < qn; i++) inQ |= ti.quickList[i] == qkSel;
                    if (!heldQ && (!inQ || !qkSel)) { const int q = thrSelected(); int pick = qn ? ti.quickList[0] : 0; for (int i = 0; i < qn; i++) { const int k = ti.quickList[i]; if ((k == thr::QK_KUNAI && q == THR_KUNAI_AMMO) || (k != thr::QK_KUNAI && gwInfo[k].qf == q)) pick = k; }
                        if (pick != qkSel) { qkSel = pick; if (pick) logf("THROW: the hip holds the %s now", pick == thr::QK_KUNAI ? "kunai" : gwInfo[pick].name); } }
                    ti.quickKind = qkSel; ti.quickCount = qkSel > 0 && qkSel < GW_N ? invCnt[gwInfo[qkSel].item].load() : 0;
                    ti.quickSpeed = qkSel > 0 && qkSel < GW_N ? gadgetArcSpeed(qkSel, false, gwSpeed, gwQuickArc != 0, gwQuickSpeed) : 0.0f; }
                ti.gadgetN = gn; const bool heldG = thrSys.h[0].held == thr::GADGET || thrSys.h[1].held == thr::GADGET;
                bool in = false; for (int i = 0; i < gn; i++) in |= ti.gadgetList[i] == gwSel;
                if (!in && !heldG) { const int q = thrSelected(); int pick = gn ? ti.gadgetList[0] : 0; for (int i = 0; i < gn; i++) if (gwInfo[ti.gadgetList[i]].qf == q) pick = ti.gadgetList[i];   // the game's quick-fire choice if it is one of them
                    if (pick != gwSel) { gwSel = pick; if (pick) logf("THROW: the pouch behind your back holds the %s now (%d left)", gwInfo[pick].name, invCnt[gwInfo[pick].item].load()); } }
                ti.gadgetKind = gwSel; ti.gadgetCount = gwSel ? invCnt[gwInfo[gwSel].item].load() : 0;
                ti.gadgetSpeed = gadgetArcSpeed(gwSel, gwSel > 0 && gwSel < GW_N && gwInfo[gwSel].aimed, gwSpeed, gwQuickArc != 0, gwQuickSpeed); ti.gadgetGravity = gwGravity;   // v1: the arc for the aimed class (the game's own lob); 0.22.83 the quick class too (its 25 m/s, the same projectile class - throw_arc_quick)
                ti.btnX = gwRawX; ti.btnY = gwRawY; ti.trig[0] = hd[0].trigger; ti.trig[1] = hd[1].trigger;
                for (int h = 0; h < 2; h++) for (int k = 0; k < 4; k++) ti.handQ[h][k] = (hd[h].poseValid & 1) ? hd[h].grip.q[k] : 0.0f; }
            ti.t = (float)((double)(it - t0) * 1e-9);
            thr::Enemy en[16]; int nEn=0;
            thr::RoomFloor floor{};
            const u64 enAt=thrEnAt.load();
            if (enAt && now>=enAt && now-enAt<500) {
                AcquireSRWLockShared(&thrEnLock);
                floor=thrFloor;
                if (floor.origin==throwRoom) for (int i=0;i<thrEnN && i<16;++i) {
                    memcpy(en[nEn].p,thrEn[i].p,sizeof en[nEn].p);
                    en[nEn].attacking=thrEn[i].attacking!=0;
                    en[nEn++].id=i;
                }
                ReleaseSRWLockShared(&thrEnLock);
            }
            // Use one plane for the preview and release, local to this poll.
            auto throwCfg=thrCfg;
            throwCfg.floorY=floor.resolve(ti.head[1],throwRoom,now);
            const bool heldAimed=gwHeldKind.load()>=GW_POWDER;
            thr::Out to; thrSys.step(ti, throwCfg, en, nEn, to);
            const bool heldDuringLesson=trackLessonKunai(to);
            for (int h = 0; h < 2; h++) { if (to.pulse[h]) { if (!thrHeld[h] && thrSys.h[h].held != thr::NONE) pulseGrab(h, to.pulseAmp[h], (u32)to.pulseMs[h]); else pulseHeld(h, to.pulseAmp[h], (u32)to.pulseMs[h]); }   /* 0.22.113 held through the game's rumble (the zone ticks were lost under it) */ thrHeld[h] = thrSys.h[h].held; }
            if (to.quickTo && to.quickTo != qkSel) { qkSel = to.quickTo; nGwCycle++; logf("THROW: X / Y at the hip - the %s now", qkSel == thr::QK_KUNAI ? "kunai" : gwInfo[qkSel].name); }   // 0.22.92
            auto kindOf = [&](int hand) { return thrQuickHip && hand >= 0 && thrSys.h[hand].src == 0 ? (qkSel == thr::QK_KUNAI ? 0 : qkSel) : (to.cycleTo ? to.cycleTo : gwSel); };   // 0.22.92 the gadget kind of what that hand holds / held
            { int gh = -1; for (int h = 0; h < 2 && gh < 0; h++) if (thrSys.h[h].held == thr::GADGET) gh = h; gwHeldKind = gh >= 0 ? kindOf(gh) : 0; }   // 0.22.81 the held model's kind
            if(heldAimed && gwHeldKind.load()<GW_POWDER && !to.threw)
                cancelPouchSelection(now);
            if (to.ev) logf("THROW: %s", to.ev);
            if (to.took == thr::KUNAI) { nThrTakes++; const int sel = thrSelected();
                // 0.22.60 direct: the game's quick-fire is not used - its wheel is not opened (owner: "don't have the HUD activate when I grab / am holding kunai")
                if (sel != THR_KUNAI_AMMO && !(thrDirectMode.load() && thrDirectReady.load()) && !kunaiClockStopped()) { thrPress(OX_RT, now, 900, true); thrPress(XB_LEFT, now + 450, 250, true); nThrSelect++; logf("THROW: the game's quick-fire holds ammo kind %d, not the kunai (%d) - its wheel pressed (right trigger + D-pad left)", sel, THR_KUNAI_AMMO); } }
            if (to.cancelled) nThrCancel++;
            if (to.kind == thr::KUNAI && to.dropped) { nThrDrops++; logf("THROW: the kunai went back (no swing: %.1f m/s) - nothing thrown", to.speed); }
            if (to.kind == thr::KUNAI && to.threw) { thrKAt = 0; nThrThrows++; if (to.targetId >= 0) nThrAssisted++;
                for (int k = 0; k < 3; k++) { thrKDir[k] = to.dir[k]; thrKFrom[k] = to.from[k]; }
                float f = thrFullMps > 0.0f ? to.speed / thrFullMps : 1.0f; thrKFactor = f < 0.5f ? 0.5f : f > 1.0f ? 1.0f : f;
                int tid = -1; u32 tg = 0; if (to.targetId >= 0) { AcquireSRWLockShared(&thrEnLock); if (to.targetId < thrEnN) { tid = thrEn[to.targetId].id; tg = thrEn[to.targetId].gen; } ReleaseSRWLockShared(&thrEnLock); }
                thrKTarget = tid; thrKTargetGen = tg;
                // 29 Nov (owner: "once the tester throws the kunai, it doesn't damage the enemy" - "the section is unpassable"; the kunai's introduction stops the
                // game's clock and waits for ITS quick-fire: the mod's own launch flew in stopped time, spent the only kunai and the scene never went on). While
                // the clock stands still the throw is the game's own quick-fire press - the game throws, counts it and goes on.
                const bool frozenThrow = frozenKunaiScene();
                if (kunaiClockStopped()) releaseLessonKunai(now,ti.allowed && !pouchDuel,ti.kunai,ti.headQ,to.dir);
                else if (heldDuringLesson) {
                    // A pause can remove reason 22 for several seconds. A
                    // release then must not spend the item on a direct spawn.
                    logf("THROW LESSON: released during transition, no kunai spent");
                }
                else if (!frozenThrow && thrDirectMode.load() && thrDirectReady.load()) { thrDAt = now; thrDHand = to.hand; thrDSeq++; }   // 0.22.59 direct: launched from your hand by the game thread now (gotvr.cpp thrk::directTick), paid there
                // the game's quick-fire: pressed now, or once its wheel has switched to the kunai (at most 1 s)
                else if (thrSelected() == THR_KUNAI_AMMO) { thrPress(XB_RB, now, 120); thrKAt = now; thrKSeq++; } else { thrRbPendAt = now; thrRbPendUntil = now + 1000; }
                logf("THROW: kunai thrown at %.1f m/s (the game's speed x%.2f) along %.2f %.2f %.2f%s (%.1f deg turned toward it)", to.speed, thrKFactor.load(), to.dir[0], to.dir[1], to.dir[2], to.targetId >= 0 ? " - AT the enemy you meant" : " - no enemy in the cones", to.assistDeg); }
            // 0.22.80 the ghost weapons: cycling, the take (the aimed class selected in the game), the release (thrown / put back), the arc for drawing
            if (to.cycleTo && to.cycleTo != gwSel) { gwSel = to.cycleTo; nGwCycle++; logf("THROW: X / Y - the %s now (%d left)", gwInfo[gwSel].name, invCnt[gwInfo[gwSel].item].load());
                // 0.22.83 (docs/THROWABLES_REVIEW_0_22_82.md 1.4): one selection in flight - a fast X X X sends the last one when the first has gone through (gwSelPend), not three
                if (gwInfo[gwSel].aimed && !gwAimHold) { if (now < gwSelBusy) { gwSelPend = gwSel; nGwSelDeferred++; } else { const GwPlan pl = gwSelPlan(gwGameSel, gwSel); if (pl.l2Ms) { gwL2Until = now + (u64)pl.l2Ms; if (pl.dLeftAt >= 0) thrPress(XB_LEFT, now + (u64)pl.dLeftAt, 120); thrPress(gwInfo[gwSel].face, now + (u64)pl.faceAt, 120); gwSelBusy = now + (u64)pl.l2Ms; gwGameSel = gwSel; } gwSelPend = 0; } }   // 0.22.99
                else if (gwInfo[gwSel].aimed) { if (now < gwSelBusy) { gwSelPend = gwSel; nGwSelDeferred++; }
                    else { if (!gwThrowSel) { thrPress(XB_LEFT, now + 120, 120); gwThrowSel = true; thrPress(gwInfo[gwSel].face, now + 320, 120); gwSelBusy = now + 470; } else { thrPress(gwInfo[gwSel].face, now, 120); gwSelBusy = now + 170; } gwSelPend = 0; gwGameSel = gwSel; }
                    if (!gwAimHold) gwL2Until = now + 500; }
                else { gwSelPend = 0; gwThrowSel = false; } }   // to the quick-fire class: the game's aim let go (0.22.99: the slot keeps its ghost weapon - the bow comes back when you raise it)
            if (gwSelPend && now >= gwSelBusy) { const int p = gwSelPend; gwSelPend = 0; if (p == gwSel && gwInfo[p].aimed && gwThrowSel) { thrPress(gwInfo[p].face, now, 120); gwSelBusy = now + 170; gwGameSel = p; }
                else if (p == gwSel && gwInfo[p].aimed && !gwAimHold) { const GwPlan pl = gwSelPlan(gwGameSel, p); if (pl.l2Ms) { gwL2Until = now + (u64)pl.l2Ms; if (pl.dLeftAt >= 0) thrPress(XB_LEFT, now + (u64)pl.dLeftAt, 120); thrPress(gwInfo[p].face, now + (u64)pl.faceAt, 120); gwSelBusy = now + (u64)pl.l2Ms; gwGameSel = p; } } }
            if (to.took == thr::GADGET) { nGwTakes++; const int tk = kindOf(to.tookHand); const GwInfo &gi = gwInfo[tk > 0 && tk < GW_N ? tk : 0];
                logf("THROW: the %s taken from %s (%s hand; %d left)%s", gi.name, thrSys.h[to.tookHand].src == 0 ? "your hip" : "behind your back", to.tookHand ? "right" : "left", gi.item >= 0 ? invCnt[gi.item].load() : 0, gi.aimed ? " - the game's THROW selected (L2 + D-pad left + its button)" : "");
                if (gi.aimed && gwAimHold) { thrPress(XB_LEFT, now + 120, 120); thrPress(gi.face, now + 320, 120); gwThrowSel = true; gwGameSel = tk; gwSelBusy=now+470; gwSelPend=0; }
                else if (gi.aimed) { const GwPlan pl = gwSelPlan(gwGameSel, tk);   // 0.22.99 L2 only for the selection, and none when the slot already holds it
                    if (pl.l2Ms) { gwL2Until = now + (u64)pl.l2Ms; if (pl.dLeftAt >= 0) thrPress(XB_LEFT, now + (u64)pl.dLeftAt, 120); thrPress(gi.face, now + (u64)pl.faceAt, 120); gwSelBusy = now + (u64)pl.l2Ms; gwGameSel = tk; } else nGwSelSkipped++; } }
            const int evK = kindOf(to.hand);   // 0.22.92 the released gadget's kind (its hand's source: the hip's quick selection or the pouch's)
            if (to.kind == thr::GADGET && (to.dropped || to.cancelled)) { nGwPutBack++;
                gwThrowSel = false; thrHudUntil = now + 1500; logf("THROW: the %s went back (%s%s) - nothing thrown", gwInfo[evK > 0 && evK < GW_N ? evK : 0].name, to.dropped ? "no swing" : "put away", to.dropped ? fmtSpeed(to.speedRaw) : ""); }
            if (to.kind == thr::GADGET && to.threw && evK > 0 && evK < GW_N) { nGwThrows++; if (to.usedArc) nGwArc++; const GwInfo &gi = gwInfo[evK];
                const bool nativeMode=gwGameArcMode.load()!=0;
                const bool usedAim=gwGameAimAt(to.usedArc,gwArcUp.load()!=0,nativeMode);
                preparePouch(to,throwCfg,ti.gadgetGravity,evK,nativeMode && usedAim);
                for (int k = 0; k < 3; k++) { gwLand[k] = to.landing[k]; gwFrom[k] = to.from[k]; gwDir[k] = to.dir[k]; } gwSpeedOut = to.speed; gwKind = evK; gwThrowHand = to.hand; gwUsedArc = usedAim ? 1 : 0;
                int tid = -1; u32 tg = 0; if (to.targetId >= 0) { AcquireSRWLockShared(&thrEnLock); if (to.targetId < thrEnN) { tid = thrEn[to.targetId].id; tg = thrEn[to.targetId].gen; } ReleaseSRWLockShared(&thrEnLock); }
                gwTarget = tid; gwTargetGen = tg; gwAt = now;
                GwRelease release{now, ++gwSeq, evK, to.hand, tid, tg};
                for (int i=0;i<3;++i) { release.from[i]=to.from[i]; release.dir[i]=to.dir[i]; release.land[i]=to.landing[i]; }
                release.speed=to.speed; release.assisted=nativeMode && usedAim;
                release.preview=to.usedArc;
                rememberThrow(release);
                if (gi.aimed) {   // R2 with the game's aim (L2) held: at once when it is held, else L2 first
                    finishAimedSelection(now,evK); }   // 0.22.99 nothing put back after: the slot keeps it (the bow comes back when you raise it)
                else { gwQfPrev = thrSelected(); gwQfMine = gi.qf; if (g_base) *(volatile int *)(g_base + GV_RVA(0x1CE2D44)) = gi.qf; thrPress(XB_RB, now, 120); gwQfRestoreAt = now + 1500;   // the quick-fire: its selection written, RB, put back after
                }
                const float dx = to.landing[0] - to.from[0], dz = to.landing[2] - to.from[2];
                logf("THROW: the %s THROWN %s at %.1f m/s (you threw %.1f), along %.2f %.2f %.2f - lands %.1f m out%s | %s hand, height %.2f m above %s, katana free=%d, raw up %+.2f", gi.name, to.usedArc ? "along the arc shown" : gwUsedArc.load() ? "onto the game's arc (shown at the release)" : "where you threw it", to.speed, to.speedRaw, to.dir[0], to.dir[1], to.dir[2],
                     sqrtf(dx * dx + dz * dz), to.targetId >= 0 ? " - at the enemy you meant" : "",
                     to.hand ? "right" : "left",to.from[1]-throwCfg.floorY,
                     floor.usable(ti.head[1],throwRoom,now)?"mapped floor":"estimated floor",thrKatanaFree.load(),to.rawDir[1]); }
            if ((to.threw || to.dropped || to.cancelled) && to.kind != thr::NONE) { const u64 hu = (gwL2Until > now ? gwL2Until : now) + 1500; if (hu > thrHudUntil.load()) thrHudUntil = hu; }   // 0.22.99 the HUD stays off through the game's throw
            {   // the arc for drawing (and its count)
                static bool was = false; if (to.arcShown && !was) nGwArcShown++; was = to.arcShown;
                { const int ak = to.arcShown ? kindOf(to.arcHand) : 0; gwArcUp = (to.arcShown && ak > 0 && ak < GW_N && gwInfo[ak].aimed) ? 1 : 0; }   // 0.22.104 the game's arc shown while this is up
                InterlockedIncrement(&gwArc.seq); gwArc.n = to.arcShown ? to.arcN : 0; gwArc.snapped = to.arcSnapped ? 1 : 0; gwArc.kind = to.arcShown ? kindOf(to.arcHand) : gwSel; if (to.arcShown) { memcpy(gwArc.pts, to.arcPts, sizeof(float) * 3 * (size_t)(to.arcN < 24 ? to.arcN : 24)); memcpy(gwArc.end, to.arcEnd, sizeof gwArc.end); } InterlockedIncrement(&gwArc.seq); } }
        { const u64 rq = thrRbReq.exchange(0);
          // Discard stale direct fallback or wheel wait on lesson entry.
          // Only a new hand release may press the scripted quick-fire.
          if ((rq || thrRbPendAt) && kunaiClockStopped()) thrRbPendAt=thrRbPendUntil=0;
          else if (!pouchDuel && rq && now - rq < 500) { if (thrSelected() == THR_KUNAI_AMMO) { thrPress(XB_RB, now, 120); thrKAt = now; thrKSeq++; } else { thrRbPendAt = now; thrRbPendUntil = now + 1000; } logf("THROW: the direct throw goes the game's way - its quick-fire pressed"); } }   // 0.22.59
        if (thrRbPendAt && (thrSelected() == THR_KUNAI_AMMO || now >= thrRbPendUntil)) { const bool ok = thrSelected() == THR_KUNAI_AMMO; if (ok) { thrPress(XB_RB, now, 120); thrKAt = now; thrKSeq++; }
            logf("THROW: %s", ok ? "the wheel switched to the kunai - the game's quick-fire pressed" : "the game's wheel never switched to the kunai in 1 s - nothing pressed"); thrRbPendAt = 0; }
        const u32 tm = thrMask(now); if (tm) { g.wButtons |= (WORD)(tm & 0xFFFF); if (tm & OX_RT) g.bRightTrigger = 255; if (tm & OX_LT) g.bLeftTrigger = 255; }
        {   // 0.22.80 the ghost weapons: the game's aim (L2) held while an aimed one is in your hand (throw_aim_hold) and around its throw; the mod's bow / blowgun
            // selected back after (L2 + its D-pad, as on a load); the quick-fire selection put back
            const bool aimedHeld = gwThrowSel && gwAimHold && (thrSys.h[0].held == thr::GADGET || thrSys.h[1].held == thr::GADGET);
            if (aimedHeld || now < gwL2Until) g.bLeftTrigger = 255;
            { const int tk = gwTestKind.load(); if (gwTestStart.exchange(0) && tk > 0 && tk < GW_N && gwInfo[tk].aimed) { const GwPlan pl = gwSelPlan(gwGameSel, tk); if (pl.dLeftAt >= 0) thrPress(XB_LEFT, now + (u64)pl.dLeftAt, 120); if (pl.faceAt >= 0) thrPress(gwInfo[tk].face, now + (u64)pl.faceAt, 120); gwGameSel = tk; logf("THROW RESEARCH: gwaim - the %s selected (D-pad %d ms, face %d ms) and L2 held", gwInfo[tk].name, pl.dLeftAt, pl.faceAt); }
              if (tk > 0) g.bLeftTrigger = 255; }   // 0.22.102 research gwaim
            gwFreezeView = (aimedHeld || now < gwL2Until) ? 1 : 0;   // 0.22.101 the game's aim pose (Jin lowers his head ~35 cm) does not move your view
            if (thrHudNow() && S) S->bowHeldMs = (LONG)(u32)now;   // 0.22.99 the forearm HUD held off as with the bow up (the host: xrwrist.h)
            if (gwQfRestoreAt && now >= gwQfRestoreAt) { gwQfRestoreAt = 0; if (g_base && gwQfPrev >= 0 && *(volatile int *)(g_base + GV_RVA(0x1CE2D44)) == gwQfMine) *(volatile int *)(g_base + GV_RVA(0x1CE2D44)) = gwQfPrev; } }
        { static u64 lastG = 0; if (now - lastG >= 10000) { lastG = now; if (nGwTakes.load()) logf("THROW GADGETS/10s: taken %llu, thrown %llu (along the arc %llu), back in the pouch %llu, X / Y %llu, the arc shown %llu times | the pouch: the %s",
              (unsigned long long)nGwTakes.load(), (unsigned long long)nGwThrows.load(), (unsigned long long)nGwArc.load(), (unsigned long long)nGwPutBack.load(), (unsigned long long)nGwCycle.load(), (unsigned long long)nGwArcShown.load(), gwInfo[gwSel].name); } }
        { static u64 lastL = 0; if (now - lastL >= 10000) { lastL = now; if (nThrTakes.load() || nThrCancel.load()) logf("THROW/10s: kunai taken %llu, thrown %llu (at an enemy %llu), put back %llu, cancelled %llu, the wheel pressed %llu", (unsigned long long)nThrTakes.load(), (unsigned long long)nThrThrows.load(), (unsigned long long)nThrAssisted.load(), (unsigned long long)nThrDrops.load(), (unsigned long long)nThrCancel.load(), (unsigned long long)nThrSelect.load()); } }
    }
    for (int h = 0; h < 2; h++) { trigWas[h] = hd[h].trigger > 0.6f && !trigFist[h] && !fistWait(h); prevBtn[h] = hd[h].buttons; }   // 0.18.74 a held-back pull is not a press yet
    bool reinCharge=false;
    if (cfg.reinGrip) {
        // Bow and throwables have first refusal. The left hand keeps its sheath reservation.
        // Mounted gestures own the charge while physical reins are available. Preserve other LB bindings.
        using ride_reins::Grip;
        ride_reins::In ri; ri.tick=GetTickCount64(); ri.mode=g_jinMode.load(std::memory_order_relaxed);
        ri.seen=ride_reins::fresh(reinSeenAt.load(std::memory_order_relaxed),ri.tick,ride_reins::SeenFreshMs);
        ri.bowReach=bi.valid[0] && bow::bowReach(bi,bowCfg);
        ri.gesture=true; ri.off=bowCfg.gripOff; ri.room=throwRoom; if (gotHead && hv) { float ahead[3]; bow::yawBasis(head.q,ri.side,ahead); ri.headY=head.p[1]; }
        for (int h=0;h<2;++h) {
            ride_reins::HandIn &i=ri.hand[h]; i.allowed=cfg.reinHand[h];
            i.tracked=gotHead && hv && (hd[h].poseValid&5u)==5u; i.press=(itemPress&(1u<<h))!=0;
            if (h) {
                // The sword tick consumed this exact grip and tested both
                // distances. Never re-test a moved hand or an old hover here.
                i.fromHiltCheck=true;
                i.press=i.allowed && i.tracked && rightReinPress.take(rightReinOffer.load(std::memory_order_acquire),handTime,ri.tick);
                i.reach=i.press;
            } else {
                i.reach=ride_reins::fresh(reinReachAt[h].load(std::memory_order_relaxed),ri.tick,ride_reins::ReachFreshMs);
                i.itemReach=ri.bowReach || (i.press && movingSheath.reserves(now,headTime,handTime,head,physical[0]));
            }

            i.otherOwner=bowHeld.load()!=0 || thrHeld[h].load()!=0 || (h ? thrRightOnHilt.load() || !thrKatanaFree.load() : !thrLeftFree.load());
            i.squeeze=hd[h].squeeze; i.ns=handTime; for (int k=0;k<3;++k) i.pos[k]=hd[h].grip.p[k];
        }
        const auto ro=rideReins.step(ri);
        reinHeld.store(ride_reins::heldSample(ri.tick, rideReins.held()), std::memory_order_relaxed);
        static unsigned told=0, missed=0;
        for (int h=0;h<2;++h) {
            const auto &i = ri.hand[h];
            if (ride_reins::Seat::riding(ri.mode) && i.press && i.allowed && ro.event[h]==Grip::None &&
                !rideReins.grip[h].held && ++missed<=16)
                logf("controls: %s rein grip skipped (%s, %.1f cm, held mask %d)", h ? "right" : "left",
                     !i.tracked ? "tracking" : i.otherOwner ? "occupied" : i.itemReach ? "gear" : !i.reach ? "out of reach" : "open",
                     reinCm[h].load(std::memory_order_relaxed), rideReins.held());
            if (ro.event[h]==Grip::Took) pulseGrab(h,0.8f,70);
            else if (ro.event[h]==Grip::LetGo) pulse(h,0.3f,25);
            if (ro.event[h]!=Grip::None && (++told<=60 || told%50==0))
                logf("controls: reins %s the %s hand (%u so far) - held now by %s", ro.event[h]==Grip::Took ? "taken with" : ro.event[h]==Grip::LetGo ? "let go by" : "given up (off the horse, or it took something else) by", h ? "right" : "left", told,
                     rideReins.held()==3 ? "both hands" : rideReins.held()==2 ? "the right hand" : rideReins.held()==1 ? "the left hand" : "neither, over the saddle");
        }
        if (ro.started) {   // the motion was seen; whether the game has a charge to give is its own business
            for (int h=0;h<2;++h) if (rideReins.grip[h].held) pulse(h,0.75f,70);
            if (++told<=60 || told%50==0) logf("controls: gallop motion, the reins held by %s -> LB held for the horse charge until 0.9 s after the last stroke (%u so far)", rideReins.held()==3 ? "both hands" : rideReins.held()==2 ? "the right hand" : "the left hand", told); }
        if (ro.ownsGrip) horseCharge={};   // the block below then needs a new press for it
        reinCharge=ro.charge;   // given to the game after that block: it clears LB while the left controller is not tracked, and the right hand may be riding alone
    }
    if (ridingNow) {
        // Use the bow's exact calibrated reach even when it is locked, disabled,
        // or just picked up on this poll. A held grip cannot change owners.
        const bool tracked=hv && bi.valid[0] && (head.q[0]!=0 || head.q[1]!=0 || head.q[2]!=0 || head.q[3]!=0);
        const bool bowReserved=!tracked || bow::bowReach(bi,bowCfg) || bowHeld.load();
        const bool occupied=thrHeld[0].load()!=0 || (thrRightOnHilt.load() && !thrLeftFree.load());
        const bool useGrip=!leftGripMask || (leftGripMask&XB_LB);
        const bool wasDown=horseCharge.state==input_context::HorseCharge::Held;
        if (bowReserved) g.wButtons&=(WORD)~XB_LB;
        if (horseCharge.step(useGrip && !bowReserved && !occupied,hd[0].squeeze,bowCfg.gripOn,bowCfg.gripOff)) {
            g.wButtons|=XB_LB;
            if (!wasDown) logf("controls: mounted left grip -> hold LB for horse charge");
        }
    }
    if (reinCharge) g.wButtons|=XB_LB;
    // Finish cancellation after every VR trigger writer, including the slot
    // selector. Keep RT on while LT drops, even if either grip has opened.
    // The game fires if RT goes up under LT. Never ask it to do both at once.
    if (bowOn && !ctxFlat && (bowCancel.phase==bow::CancelGate::AimOff || bowCancel.phase==bow::CancelGate::BothOff)) {
        g.bLeftTrigger=0;
        g.bRightTrigger=bowCancel.phase==bow::CancelGate::AimOff ? 255 : 0;
    } else if (lessonKunaiPress(now,thrOn && !pouchDuel && !ctxFlat && hv && thrAllowed.load() && !bowHeld.load())) {
        g.wButtons |= XB_RB;
        g.bRightTrigger = 0; // no simultaneous stance wheel while accepting the forced throw
        if(!g.sThumbLX && !g.sThumbLY && !lookAtNow && !wheel.open && frozenKunaiScene()){
            g.sThumbLX=axis(lessonKunaiX);g.sThumbLY=axis(lessonKunaiY);
        }
    } else if (stTutR2 && !ctxFlat && !bowHeld.load()) g.bRightTrigger = 255;   /* 30 Nov 13:16 a tutorial holds the game with the katana in your hand: the trigger is the game's R2 (stance_switch_y.h tutorialR2); here, after the block mask - outside the region tools/sword_draw_chord_test.py compiles */
    if (challengePulse && !bowHeld.load() && !thrHeld[0].load() && !thrHeld[1].load() && !wheel.open) {
        g.wButtons |= XB_UP;
        if (soTryAt.exchange(standoffTrigger.from) != standoffTrigger.from) {
            static unsigned requests=0;
            if (++requests<=16 || requests%32==0)
                logf("STANDOFF INPUT: left trigger delivered D-pad Up%s", (swordMask & standoffAtSheathedHilt) ? " with sheathed hilt held" : "");
        }
    } else if (challengePulse) {
        // Equipment acquired later in this same poll owns the whole pull.
        standoffTrigger.interrupt(hd[0].trigger > .6f);
    }
    if (!ctxFlat && g.bRightTrigger >= 128) { if (stSwHeld) g.wButtons |= XB_Y; if (stSwXHeld) g.wButtons |= XB_X; }   // 30 Nov stance_switch_y.h: only together with an R2 the game really gets
    finishActionStick(g,now,earlyRight);
    if (g.wButtons & XB_BACK) focusAt = now;   /* 0.19.34 */
    if (r3Log) { r3Log = false; logf("controls: right stick click (crouch; to the game 100 ms later, a clean press of 150 ms or more) -> the game gets buttons 0x%04x now | left stick %.2f %.2f | right stick %.2f %.2f (camera catch-up %d, view offset %.1f) | Jin's mode %d | menu %d", (unsigned)g.wButtons, g.sThumbLX / 32767.0f, g.sThumbLY / 32767.0f, g.sThumbRX / 32767.0f, g.sThumbRY / 32767.0f, catching ? 1 : 0, viewTurn.read().hold, g_jinMode.load(), ctxFlat ? 1 : 0); }
    { static bool aWas = false; const bool a = (g.wButtons & XB_A) != 0 && !(now < bowArrowUntil && bowArrowDir == (u32)XB_A);
      if (a && !aWas) { if (lookAtNow) { ++lookConfirmSeq; lookTgtAt=0; } else jumpAt = now; }
      aWas = a; }   // Neither arrow selection nor confirming an investigation is a jump.
    // Generated guard/heading-catch-up inputs are not physical player activity.
    // They otherwise prevent idle suppression for the whole time a sword is held.
    const u32 idleActionMask=GV_BTN_PRIMARY|GV_BTN_SECONDARY|GV_BTN_MENU|GV_BTN_STICK|GV_BTN_TRIGGER;
    const bool physicalActive=input_context::idleActivity(hd[0].buttons,idleActionMask|(cfg.out[C_LGRIP].m?GV_BTN_GRIP:0u),hd[0].trigger,hd[0].stick[0],hd[0].stick[1],cfg.dead)
        ||input_context::idleActivity(hd[1].buttons,idleActionMask|(cfg.out[C_RGRIP].m?GV_BTN_GRIP:0u),hd[1].trigger,hd[1].stick[0],hd[1].stick[1],cfg.dead);
    if (physicalActive) lastAct = now;   // 0.18.13: idle hold lets go
    ovPublish(atHead, true, wheelHand);
    return true;
}
// rumble from the game: low-frequency motor -> left hand, high -> right hand
static void rumble(const XINPUT_VIBRATION *v) {
    if (!S || !v) return; const float k = cfg.rumble;
    gameLv[0] = k * v->wLeftMotorSpeed / 65535.0f; gameLv[1] = k * v->wRightMotorSpeed / 65535.0f; const u64 tn = nowMs();
    for (int h = 0; h < 2; h++) S->hapLevel[h] = hapLevelAt(h, tn);   // 0.22.112 a held pulse kept
    const int m = (int)((v->wLeftMotorSpeed > v->wRightMotorSpeed ? v->wLeftMotorSpeed : v->wRightMotorSpeed) * 100 / 65535); if (m > rumbleMax.load()) rumbleMax = m;
}
} // namespace vrin
