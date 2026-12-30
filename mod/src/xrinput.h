#include "afw_stillness.h"
// GoTVRHost VR controllers (v12). Included by host.cpp after the OpenXR function table.
// Playbook ch03 "OpenXR actions: keep physical transport and game semantics separate" / INPUT-001 / XR-002:
//   one action set, per-hand subaction paths, suggested bindings for every supported profile, attach once, sync while focused,
//   read only active states, log the profile the runtime actually chose, neutral on focus loss.
// The host publishes ONE CANONICAL CONTROLLER per hand (stick, stick click, trigger, squeeze, primary, secondary, menu,
// thumbrest, grip and aim poses). Adding a controller = adding one entry to kProfiles below; the game DLL never changes.
#pragma once

namespace xin {
enum Act { A_STICK, A_STICKCLICK, A_TRIGGER, A_SQUEEZE, A_PRIMARY, A_SECONDARY, A_MENU, A_THUMBREST, A_GRIP, A_AIM, A_HAPTIC, A_THUMBTOUCH, A_TRIGTOUCH, A_SQZFORCE, A_PAD_UP, A_PAD_LEFT, A_PAD_RIGHT, A_PAD_X, A_PAD_Y, A_PAD_MENU, A_PAD_SHOULDER, A_N };
struct ActDef { const char *name, *loc; XrActionType type; };
static const ActDef kActs[A_N] = {
    {"stick", "Thumbstick / trackpad", XR_ACTION_TYPE_VECTOR2F_INPUT}, {"stick_click", "Thumbstick click", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"trigger", "Trigger", XR_ACTION_TYPE_FLOAT_INPUT}, {"squeeze", "Grip", XR_ACTION_TYPE_FLOAT_INPUT},
    {"primary", "Lower face button (A / X)", XR_ACTION_TYPE_BOOLEAN_INPUT}, {"secondary", "Upper face button (B / Y)", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"menu", "Menu button", XR_ACTION_TYPE_BOOLEAN_INPUT}, {"thumbrest", "Thumb rest touch", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"grip_pose", "Hand (grip) pose", XR_ACTION_TYPE_POSE_INPUT}, {"aim_pose", "Pointer (aim) pose", XR_ACTION_TYPE_POSE_INPUT},
    {"haptic", "Vibration", XR_ACTION_TYPE_VIBRATION_OUTPUT},
    {"thumb_touch", "Thumb on the stick / buttons", XR_ACTION_TYPE_BOOLEAN_INPUT}, {"trigger_touch", "Finger on the trigger", XR_ACTION_TYPE_BOOLEAN_INPUT},   // 0.14.3: VR fingers
    // 0.22.250 the grip's FORCE sensor (Index). There squeeze/value is the capacitive grip: it reads well above 0.3 from merely holding the
    // controller (RE4 AFW "[GRIP_FORCE]", Crysis VR binds Index grip buttons to squeeze/force), so every grip rule here (draw, grab, fist,
    // L1 / R1) would fire from a resting hand. Where the force is bound it replaces the value, scaled so SteamVR's own click point (0.3) reads 0.67.
    {"squeeze_force", "Grip force", XR_ACTION_TYPE_FLOAT_INPUT},
    {"pad_up","D-pad up",XR_ACTION_TYPE_BOOLEAN_INPUT},{"pad_left","D-pad left",XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"pad_right","D-pad right",XR_ACTION_TYPE_BOOLEAN_INPUT},{"pad_x","Gamepad X",XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"pad_y","Gamepad Y",XR_ACTION_TYPE_BOOLEAN_INPUT},{"pad_menu","Gamepad Start",XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"pad_shoulder","Gamepad shoulder",XR_ACTION_TYPE_BOOLEAN_INPUT},
};
// Binding: hand 0 = left, 1 = right, 2 = both; path below /user/hand/<h>
struct Bind { int act; int hand; const char *path; };
struct Profile { const char *path; const char *ext; const Bind *b; int n; bool core11Only = false; };
#define B(a, h, p) {a, h, p}
static const Bind kTouch[] = {   // Quest 1/2/3 Touch, Rift S, Touch Plus/Pro through their own profiles below
    B(A_STICK, 2, "/input/thumbstick"), B(A_STICKCLICK, 2, "/input/thumbstick/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/value"),
    B(A_PRIMARY, 0, "/input/x/click"), B(A_SECONDARY, 0, "/input/y/click"), B(A_MENU, 0, "/input/menu/click"), B(A_PRIMARY, 1, "/input/a/click"), B(A_SECONDARY, 1, "/input/b/click"),
    B(A_THUMBREST, 2, "/input/thumbrest/touch"), B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic"),
    B(A_THUMBTOUCH, 2, "/input/thumbstick/touch"), B(A_THUMBTOUCH, 2, "/input/thumbrest/touch"), B(A_THUMBTOUCH, 0, "/input/x/touch"), B(A_THUMBTOUCH, 0, "/input/y/touch"),
    B(A_THUMBTOUCH, 1, "/input/a/touch"), B(A_THUMBTOUCH, 1, "/input/b/touch"), B(A_TRIGTOUCH, 2, "/input/trigger/touch")};
// Index (and Pimax controllers, which SteamVR presents as Index): A = the lower button (Quest X / A), B = the upper (Quest Y / B).
// 2026-11-08 (owner: every Quest 3 button must exist on the other controllers): Index has no menu button (system belongs to SteamVR), so the
// Quest's left menu button is a firm press of the LEFT trackpad (its scalar force, thresholded by the runtime); the trackpad is otherwise unused.
static const Bind kIndex[] = {
    B(A_STICK, 2, "/input/thumbstick"), B(A_STICKCLICK, 2, "/input/thumbstick/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/value"),
    B(A_PRIMARY, 2, "/input/a/click"), B(A_SECONDARY, 2, "/input/b/click"), B(A_MENU, 0, "/input/trackpad/force"), B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic"),
    B(A_THUMBTOUCH, 2, "/input/thumbstick/touch"), B(A_THUMBTOUCH, 2, "/input/a/touch"), B(A_THUMBTOUCH, 2, "/input/b/touch"), B(A_TRIGTOUCH, 2, "/input/trigger/touch"), B(A_SQZFORCE, 2, "/input/squeeze/force")};
static const Bind kVive[] = {    // no stick: the trackpad is the stick, its click the stick click; menu = the upper button
    B(A_STICK, 2, "/input/trackpad"), B(A_STICKCLICK, 2, "/input/trackpad/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/click"),
    B(A_SECONDARY, 2, "/input/menu/click"), B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic")};
static const Bind kWmr[] = {     // trackpad click = lower button, menu = upper button
    B(A_STICK, 2, "/input/thumbstick"), B(A_STICKCLICK, 2, "/input/thumbstick/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/click"),
    B(A_PRIMARY, 2, "/input/trackpad/click"), B(A_SECONDARY, 2, "/input/menu/click"), B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic")};
static const Bind kHp[] = {
    B(A_STICK, 2, "/input/thumbstick"), B(A_STICKCLICK, 2, "/input/thumbstick/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/value"),
    B(A_PRIMARY, 0, "/input/x/click"), B(A_SECONDARY, 0, "/input/y/click"), B(A_PRIMARY, 1, "/input/a/click"), B(A_SECONDARY, 1, "/input/b/click"), B(A_MENU, 2, "/input/menu/click"),
    B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic")};
static const Bind kPico[] = {
    B(A_STICK, 2, "/input/thumbstick"), B(A_STICKCLICK, 2, "/input/thumbstick/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/value"),
    B(A_PRIMARY, 0, "/input/x/click"), B(A_SECONDARY, 0, "/input/y/click"), B(A_MENU, 0, "/input/menu/click"), B(A_PRIMARY, 1, "/input/a/click"), B(A_SECONDARY, 1, "/input/b/click"),
    B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic")};
// Steam Frame controllers (XR_VALVE_frame_controller_interaction, Steamworks "Steam Frame Input"): the left hand has a D-pad and View, the
// right hand A / B / X / Y and Menu. Laid out the way SteamVR itself maps a Touch-only game onto the Frame controller (Touch menu -> View, the
// upper Touch button -> the three upper buttons): left D-pad down = Quest X, D-pad up / left / right = Quest Y, View = Quest menu;
// right A = Quest A, B / X / Y = Quest B. The bumpers stay free.
static const Bind kFrame[] = {
    B(A_STICK, 2, "/input/thumbstick"), B(A_STICKCLICK, 2, "/input/thumbstick/click"), B(A_TRIGGER, 2, "/input/trigger/value"), B(A_SQUEEZE, 2, "/input/squeeze/value"),
    B(A_PRIMARY, 0, "/input/dpad_down/click"), B(A_PAD_UP, 0, "/input/dpad_up/click"), B(A_PAD_LEFT, 0, "/input/dpad_left/click"), B(A_PAD_RIGHT, 0, "/input/dpad_right/click"),
    B(A_MENU, 0, "/input/view/click"), B(A_PRIMARY, 1, "/input/a/click"), B(A_SECONDARY, 1, "/input/b/click"), B(A_PAD_X, 1, "/input/x/click"), B(A_PAD_Y, 1, "/input/y/click"), B(A_PAD_MENU, 1, "/input/menu/click"), B(A_PAD_SHOULDER, 2, "/input/bumper/click"),
    B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic"),
    B(A_THUMBTOUCH, 2, "/input/thumbstick/touch"), B(A_THUMBTOUCH, 0, "/input/dpad_up/touch"), B(A_THUMBTOUCH, 0, "/input/dpad_down/touch"), B(A_THUMBTOUCH, 1, "/input/a/touch"),
    B(A_THUMBTOUCH, 1, "/input/b/touch"), B(A_TRIGTOUCH, 2, "/input/trigger/touch")};
// PlayStation VR2 Sense controllers have no OpenXR profile of their own: SteamVR presents them as Touch controllers (kTouch), so
// square / triangle = Quest X / Y and cross / circle = Quest A / B, as SteamVR maps them.
static const Bind kSimple[] = {
    B(A_TRIGGER, 2, "/input/select/click"), B(A_MENU, 2, "/input/menu/click"), B(A_GRIP, 2, "/input/grip/pose"), B(A_AIM, 2, "/input/aim/pose"), B(A_HAPTIC, 2, "/output/haptic")};
#undef B
#define P(path, ext, arr) {path, ext, arr, (int)(sizeof arr / sizeof arr[0])}
#define TOUCH11(path) {path, nullptr, kTouch, (int)(sizeof kTouch / sizeof kTouch[0]), true}
static const Profile kProfiles[] = {
    P("/interaction_profiles/oculus/touch_controller", nullptr, kTouch),
    TOUCH11("/interaction_profiles/meta/touch_controller_quest_2"),
    TOUCH11("/interaction_profiles/meta/touch_plus_controller"),
    TOUCH11("/interaction_profiles/meta/touch_pro_controller"),
    P("/interaction_profiles/meta/touch_controller_plus", "XR_META_touch_controller_plus", kTouch),
    P("/interaction_profiles/facebook/touch_controller_pro", "XR_FB_touch_controller_pro", kTouch),
    P("/interaction_profiles/valve/index_controller", nullptr, kIndex),
    P("/interaction_profiles/valve/frame_controller_valve", "XR_VALVE_frame_controller_interaction", kFrame),
    P("/interaction_profiles/htc/vive_controller", nullptr, kVive),
    P("/interaction_profiles/microsoft/motion_controller", nullptr, kWmr),
    P("/interaction_profiles/hp/mixed_reality_controller", "XR_EXT_hp_mixed_reality_controller", kHp),
    P("/interaction_profiles/bytedance/pico4_controller", "XR_BD_controller_interaction", kPico),
    P("/interaction_profiles/khr/simple_controller", nullptr, kSimple),
};
#undef P
#undef TOUCH11
static const int NPROF = (int)(sizeof kProfiles / sizeof kProfiles[0]);
static const char *kWantExt[] = {"XR_VALVE_frame_controller_interaction", "XR_META_touch_controller_plus", "XR_FB_touch_controller_pro", "XR_EXT_hp_mixed_reality_controller", "XR_BD_controller_interaction", "XR_FB_display_refresh_rate", "XR_KHR_composition_layer_depth"};   // 0.15.10: + the depth layer (xr_depth_layer)   // 0.15.9: + the display refresh rate (host, xr_display_hz)

static PFN_xrStringToPath sToPath; static PFN_xrPathToString sPathToStr; static PFN_xrCreateActionSet sCreateSet; static PFN_xrCreateAction sCreateAct;
static PFN_xrSuggestInteractionProfileBindings sSuggest; static PFN_xrAttachSessionActionSets sAttach; static PFN_xrSyncActions sSync;
static PFN_xrGetActionStateBoolean sBool; static PFN_xrGetActionStateFloat sFloat; static PFN_xrGetActionStateVector2f sVec2; static PFN_xrGetActionStatePose sPose;
static PFN_xrCreateActionSpace sActSpace; static PFN_xrApplyHapticFeedback sHapOn; static PFN_xrStopHapticFeedback sHapOff; static PFN_xrGetCurrentInteractionProfile sCurProf;
static XrActionSet set = XR_NULL_HANDLE; static XrAction act[A_N]; static XrPath handPath[2]; static XrSpace gripSp[2], aimSp[2];
static bool ready = false, profDirty = true, hapOn[2] = {false, false}; static LONG hapSeen[2] = {0, 0};
// The game mixer owns amplitudes. The host preserves a one-shot's deadline
// instead of replacing it with the next frame's short continuous request.
static u64 hapPulseUntil[2] = {}, hapLastAt = 0;
static float hapPulseLevel[2] = {};
// 29 Nov (owner: "make a setting (100% as default) under controls in the launcher to change rumble intensity as a multiplier of current values"):
// rumble_multiplier ([controls], gotvr.ini, read only; percent, 0 - 300, a missing key = 100). One place - the strength handed to the runtime, so
// every rumble (the game's own, hits, blocks, the bow, grabs) is scaled the same; full strength stays the most a controller gives.
static float hapMult = 1.0f;
static void readHapMult() { wchar_t ini[MAX_PATH], b[32] = L""; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); GetPrivateProfileStringW(L"controls", L"rumble_multiplier", L"100", b, 32, ini);
    wchar_t *e = nullptr; const float v = wcstof(b, &e); hapMult = (e != b && std::isfinite(v)) ? (v < 0.0f ? 0.0f : v > 300.0f ? 3.0f : v * 0.01f) : 1.0f;
    if (hapMult != 1.0f) logf("controllers: rumble strength x%.2f (rumble_multiplier %.0f %%)", hapMult, hapMult * 100.0f); }
static bool hapSuspended = false;
static LONG64 suspendedPadPoll = 0;
static float sentPulseAmp[2]{};
static u64 sentPulseUntil[2]{};
static u32 loggedStrong[2]{};
static void suspendHaptics() {
    hapSuspended = true;
    suspendedPadPoll = S->padPollMs;
    sentPulseUntil[0]=sentPulseUntil[1]=0;
    for (int h = 0; h < 2; ++h) { hapSeen[h] = S->hapPulseSeq[h]; hapPulseUntil[h] = 0; hapPulseLevel[h] = 0; }
    // No runtime calls here: neutral() can run inside the shared pose transaction.
    // Stop outstanding output on the next focused frame, where XR permits it.
}
static std::vector<const char *> enabledExt;
static u64 nSync = 0, nSyncFail = 0;
static float gripForceFull = 0.45f;   // 0.22.250 index_grip_force_full: the grip force that reads as a full squeeze (0 = use the capacitive value as before)

// before xrCreateInstance: which optional controller extensions the runtime offers (enabled when present)
static void pickExtensions(PFN_xrGetInstanceProcAddr gpa, bool *hasVisibility=nullptr) {
    PFN_xrEnumerateInstanceExtensionProperties en = nullptr; gpa(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties", (PFN_xrVoidFunction *)&en);
    if (!en) return; u32 n = 0; if (XR_FAILED(en(nullptr, 0, &n, nullptr)) || !n) return;
    std::vector<XrExtensionProperties> ep(n, {XR_TYPE_EXTENSION_PROPERTIES}); en(nullptr, n, &n, ep.data());
    if(hasVisibility)for(const auto& e:ep)
        if(!strcmp(e.extensionName,XR_KHR_VISIBILITY_MASK_EXTENSION_NAME))*hasVisibility=true;
    for (const char *w : kWantExt) for (auto &e : ep) if (!strcmp(e.extensionName, w)) { enabledExt.push_back(w); break; }
    std::string l; for (auto *e : enabledExt) { l += " "; l += e; } logf("controllers: optional profile extensions offered and enabled:%s", l.empty() ? " none" : l.c_str());
    // WRIST_HUD.md W1/W3: every extension the runtime offers, logged once (does it have XR_FB_composition_layer_depth_test /
    // XR_KHR_composition_layer_depth - can a quad be hidden behind the game's world?)
    std::string all; for (auto &e : ep) { all += " "; all += e.extensionName; } logf("runtime extensions (%u):%s", n, all.c_str());
}
static bool extOn(const char *e) { if (!e) return true; for (auto *x : enabledExt) if (!strcmp(x, e)) return true; return false; }

// OpenXR 1.1 names the Quest 2, Touch Plus and Touch Pro profiles directly.
static constexpr XrVersion api10=XR_MAKE_VERSION(1,0,0), api11=XR_MAKE_VERSION(1,1,0);
static XrResult createInstance(PFN_xrCreateInstance create, XrInstanceCreateInfo &ci, XrInstance *out) {
    XrResult r=create(&ci,out);
    if(r==XR_ERROR_API_VERSION_UNSUPPORTED && ci.applicationInfo.apiVersion==api11){
        ci.applicationInfo.apiVersion=api10;
        logf("controllers: runtime requires OpenXR 1.0; using legacy profiles");
        r=create(&ci,out);
    }
    return r;
}
#include "xr_controller_prompts.inc"
static bool init(XrVersion version=api10) {
    profDirty=true;
    readHapMult();
#define L(fn, var) gipa(inst, #fn, (PFN_xrVoidFunction *)&var)
    L(xrStringToPath, sToPath); L(xrPathToString, sPathToStr); L(xrCreateActionSet, sCreateSet); L(xrCreateAction, sCreateAct);
    L(xrSuggestInteractionProfileBindings, sSuggest); L(xrAttachSessionActionSets, sAttach); L(xrSyncActions, sSync);
    L(xrGetActionStateBoolean, sBool); L(xrGetActionStateFloat, sFloat); L(xrGetActionStateVector2f, sVec2); L(xrGetActionStatePose, sPose);
    L(xrCreateActionSpace, sActSpace); L(xrApplyHapticFeedback, sHapOn); L(xrStopHapticFeedback, sHapOff); L(xrGetCurrentInteractionProfile, sCurProf);
    L(xrEnumerateBoundSourcesForAction,promptSources); L(xrGetInputSourceLocalizedName,promptLocalized);
#undef L
    if (!sToPath || !sCreateSet || !sCreateAct || !sSuggest || !sAttach || !sSync || !sBool || !sFloat || !sVec2 || !sPose || !sActSpace || !sCurProf) { logf("controllers: action functions missing -> no VR controllers"); return false; }
    sToPath(inst, "/user/hand/left", &handPath[0]); sToPath(inst, "/user/hand/right", &handPath[1]);
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy(si.actionSetName, "gameplay"); strcpy(si.localizedActionSetName, "Ghost of Tsushima VR"); si.priority = 0;
    if (!ok(sCreateSet(inst, &si, &set), "xrCreateActionSet")) return false;
    for (int a = 0; a < A_N; a++) {
        XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO}; strcpy(ai.actionName, kActs[a].name); strcpy(ai.localizedActionName, kActs[a].loc);
        ai.actionType = kActs[a].type; ai.countSubactionPaths = 2; ai.subactionPaths = handPath;
        if (!ok(sCreateAct(set, &ai, &act[a]), "xrCreateAction")) return false;
    }
    int nOk = 0;
    for (int p = 0; p < NPROF; p++) {
        const Profile &pr = kProfiles[p]; if ((pr.core11Only && version<api11) || !extOn(pr.ext)) continue;
        std::vector<XrActionSuggestedBinding> sb;
        for (int i = 0; i < pr.n; i++) for (int h = 0; h < 2; h++) {
            if (pr.b[i].hand != 2 && pr.b[i].hand != h) continue;
            char path[160]; snprintf(path, sizeof path, "/user/hand/%s%s", h ? "right" : "left", pr.b[i].path);
            XrPath xp; if (XR_FAILED(sToPath(inst, path, &xp))) continue; sb.push_back({act[pr.b[i].act], xp});
        }
        XrPath pp=XR_NULL_PATH;
        const XrResult pathResult=sToPath(inst,pr.path,&pp);
        if(XR_FAILED(pathResult) || pp==XR_NULL_PATH){logf("controllers: profile path %s unavailable (%d)",pr.path,(int)pathResult);continue;}
        XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING}; s.interactionProfile = pp; s.countSuggestedBindings = (u32)sb.size(); s.suggestedBindings = sb.data();
        XrResult r = sSuggest(inst, &s);
        if(r==XR_ERROR_PATH_UNSUPPORTED && pr.b==kFrame){
            // Valve runtimes have exposed the shoulder as bumper or shoulder.
            // Retry just those paths before dropping any touch inputs.
            for(int h=0;h<2;++h){
                const char *hand=h?"/user/hand/right/input/":"/user/hand/left/input/";
                char path[80];XrPath oldPath{},newPath{};
                snprintf(path,sizeof path,"%sbumper/click",hand);
                if(XR_FAILED(sToPath(inst,path,&oldPath)))continue;
                snprintf(path,sizeof path,"%sshoulder/click",hand);
                if(XR_FAILED(sToPath(inst,path,&newPath)))continue;
                for(auto &binding:sb)if(binding.action==act[A_PAD_SHOULDER] && binding.binding==oldPath)binding.binding=newPath;
            }
            r=sSuggest(inst,&s);
            if(r==XR_ERROR_PATH_UNSUPPORTED){
                std::vector<XrActionSuggestedBinding> noShoulder;
                for(auto &b:sb)if(b.action!=act[A_PAD_SHOULDER])noShoulder.push_back(b);
                auto proposal=s;proposal.countSuggestedBindings=(u32)noShoulder.size();proposal.suggestedBindings=noShoulder.data();
                r=sSuggest(inst,&proposal);
            }
        }
        if (XR_FAILED(r)) {   // 0.22.250 one refused path refuses the whole profile: try again with the buttons, sticks, poses and haptics only (no touches, no force)
            std::vector<XrActionSuggestedBinding> core; for (auto &b : sb) if (b.action != act[A_PAD_SHOULDER] && b.action != act[A_SQZFORCE] && b.action != act[A_THUMBREST] && b.action != act[A_THUMBTOUCH] && b.action != act[A_TRIGTOUCH]) core.push_back(b);
            if (core.size() != sb.size()) { s.countSuggestedBindings = (u32)core.size(); s.suggestedBindings = core.data(); const XrResult r2 = sSuggest(inst, &s);
                logf("controllers: bindings for %s REFUSED as a whole (%d) - without the touch and force inputs: %s (%u)", pr.path, (int)r, XR_SUCCEEDED(r2) ? "suggested" : "REFUSED", (u32)core.size()); if (XR_SUCCEEDED(r2)) { nOk++; continue; } r = r2; } }
        if (XR_SUCCEEDED(r)) nOk++;
        logf("controllers: bindings for %s: %s (%u), XR result %d", pr.path, XR_SUCCEEDED(r) ? "suggested" : "REFUSED", (u32)sb.size(), (int)r);
    }
    for (int h = 0; h < 2; h++) {
        XrActionSpaceCreateInfo ci{XR_TYPE_ACTION_SPACE_CREATE_INFO}; ci.poseInActionSpace.orientation.w = 1; ci.subactionPath = handPath[h];
        const auto createSpace=[&](int action,XrSpace &space) {
            space=XR_NULL_HANDLE;ci.action=act[action];
            const XrResult result=sActSpace(sess,&ci,&space);
            if(XR_FAILED(result)) {
                space=XR_NULL_HANDLE;
                logf("controllers: %s %s action space creation failed (%d); this pose unavailable",
                    h?"right":"left",kActs[action].name,(int)result);
            }
        };
        createSpace(A_GRIP,gripSp[h]);createSpace(A_AIM,aimSp[h]);
    }
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; at.countActionSets = 1; at.actionSets = &set;
    if (!ok(sAttach(sess, &at), "xrAttachSessionActionSets")) return false;
    ready = nOk > 0; logf("controllers: %d profile(s) suggested, action set attached", nOk);
    return ready;
}
static afw_stillness::History<GvPose> stillness;
static void neutral() { suspendHaptics(); gvWriteBegin(&S->inSeq); S->inActive = 0; S->handStill=0;stillness.reset(); for (auto &h : S->hand) h = GvHand{}; gvWriteEnd(&S->inSeq); }
// A successful sync can precede profile discovery for just one hand. Keep
// reading its ordinary actions and only retry the unresolved profile query.
// Never translate a Quest headset name into a forced Touch profile: VDXR
// can legitimately expose a different interaction profile to this session.
static u64 profileRetryAt=0;
static unsigned profileRetryDelay=1;
static bool readProfiles(char (&profiles)[2][XR_MAX_PATH_LENGTH],bool refresh) {
    static bool reported[2]{};
    bool pending=false,changed=false;
    for (int h = 0; h < 2; h++) {
        XrInteractionProfileState ps{XR_TYPE_INTERACTION_PROFILE_STATE}; auto &nm=profiles[h];
        memset(nm,0,sizeof nm);
        if(!refresh && S->inProfile[h][0]){
            snprintf(nm,sizeof nm,"%s",S->inProfile[h]);
        }else if (XR_SUCCEEDED(sCurProf(sess, handPath[h], &ps)) && ps.interactionProfile != XR_NULL_PATH && sPathToStr) {
            u32 n=0;
            if (XR_FAILED(sPathToStr(inst,ps.interactionProfile,sizeof nm,&n,nm)) ||
                n<2 || n>sizeof nm || nm[n-1]!=0 || n>sizeof S->inProfile[h]) nm[0]=0;
        }
        pending|=!nm[0];
        if (!reported[h] || strcmp(S->inProfile[h], nm)) { changed=true; reported[h]=true; logf("controllers: %s hand -> %s", h ? "right" : "left", nm[0] ? nm : "(none)"); }
    }
    if(refresh || changed)profileRetryDelay=1;
    profileRetryAt=pending?nSync+profileRetryDelay:0;
    if(pending && profileRetryDelay<64)profileRetryDelay*=2;
    if(!changed && !refresh)return false;
    refreshPrompts(profiles);
    gvWriteBegin(&S->promptSeq);
    S->controllerPrompts=vrprompt::current.map;
    S->controllerPromptNames=vrprompt::current.localized;
    gvWriteEnd(&S->promptSeq);
    return true;
}
// once per host frame, after xrWaitFrame; t = the display time the head pose was predicted for
template<class Commit> static void frame(XrTime t, bool focused, Commit commit) {
    if (!ready) { commit([] {}); return; }
    if (!focused) { suspendHaptics(); commit([] { if (S->inActive) neutral(); }); return; }
    XrActiveActionSet as{set, XR_NULL_PATH}; XrActionsSyncInfo sy{XR_TYPE_ACTIONS_SYNC_INFO}; sy.countActiveActionSets = 1; sy.activeActionSets = &as;
    const XrResult r = sSync(sess, &sy); if (XR_FAILED(r) || r == XR_SESSION_NOT_FOCUSED) { nSyncFail++; suspendHaptics(); commit([] { if (S->inActive) neutral(); }); return; }
    nSync++;
    const bool refresh=profDirty || !S->inActive;
    char profiles[2][XR_MAX_PATH_LENGTH];
    bool publishProfiles=false;
    const bool queriedProfiles=sCurProf && (refresh || (profileRetryAt && nSync>=profileRetryAt));
    if (queriedProfiles) {
        profDirty=false;publishProfiles=readProfiles(profiles,refresh);
    }
    const bool reportInputs=refresh || publishProfiles || nSync==1 || nSync%120==0;
    static u32 wakeState[2]{};
    static u64 nextWake[2][2]{};
    bool wake=false;
    u32 frameButtons[2]{};
    GvHand hd[2] = {};
    for (int h = 0; h < 2; h++) {
        GvHand &o = hd[h]; u32 activeInputs=0; XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.subactionPath = handPath[h];
        auto bl = [&](int a, u32 bit) { XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN}; gi.action = act[a]; if (XR_SUCCEEDED(sBool(sess, &gi, &s)) && s.isActive) {
            if(a==A_PRIMARY)activeInputs|=8;
            if(a==A_SECONDARY || a==A_PAD_UP || a==A_PAD_LEFT || a==A_PAD_RIGHT || a==A_PAD_X || a==A_PAD_Y)activeInputs|=16;
            if(s.currentState)o.buttons |= bit;
        } };
        auto fl = [&](int a) { XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT}; gi.action = act[a]; const bool active = XR_SUCCEEDED(sFloat(sess, &gi, &s)) && s.isActive; if (active && a==A_TRIGGER) activeInputs|=2; if (a == A_SQUEEZE && active) {o.poseValid |= 16u;activeInputs|=4;} return active ? s.currentState : 0.0f; };
        { XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F}; gi.action = act[A_STICK]; if (XR_SUCCEEDED(sVec2(sess, &gi, &s)) && s.isActive) { activeInputs|=1; o.stick[0] = s.currentState.x; o.stick[1] = s.currentState.y; } }
        o.trigger = fl(A_TRIGGER); o.squeeze = fl(A_SQUEEZE);
        if (gripForceFull > 0.0f) { XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT}; gi.action = act[A_SQZFORCE];   // Index: the force sensor, not the capacitive value
            if (XR_SUCCEEDED(sFloat(sess, &gi, &s)) && s.isActive) { const float v = s.currentState / gripForceFull; o.squeeze = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; o.poseValid |= 16u;
                static bool said[2] = {false, false}; if (!said[h]) { said[h] = true; logf("controllers: %s grip reads its force sensor (a force of %.2f = fully squeezed; index_grip_force_full, 0 = the capacitive value)", h ? "right" : "left", gripForceFull); } } }
        bl(A_STICKCLICK, GV_BTN_STICK); bl(A_PRIMARY, GV_BTN_PRIMARY); bl(A_SECONDARY, GV_BTN_SECONDARY); bl(A_MENU, GV_BTN_MENU); bl(A_THUMBREST, GV_BTN_THUMBREST); bl(A_THUMBTOUCH, GV_BTN_THUMBTOUCH); bl(A_TRIGTOUCH, GV_BTN_TRIGTOUCH);
        const char *profile=publishProfiles?profiles[h]:S->inProfile[h];
        // Only probe extra Frame inputs on an unnamed hand if the extension is
        // enabled and the runtime has activated its ordinary controller actions.
        // Keep those buttons private until the profile confirms their meaning.
        if(strstr(profile,"/frame_controller_valve") ||
           (!profile[0] && activeInputs && extOn("XR_VALVE_frame_controller_interaction"))){
            const u32 ordinary=o.buttons;
            if(h==0){
                bl(A_PAD_UP,1u<<16);bl(A_PAD_LEFT,4u<<16);bl(A_PAD_RIGHT,8u<<16);
            }else{
                bl(A_PAD_X,0x4000u<<16);bl(A_PAD_Y,0x8000u<<16);bl(A_PAD_MENU,16u<<16);
            }
            bl(A_PAD_SHOULDER,(h?0x200u:0x100u)<<16);
            frameButtons[h]=o.buttons&0xffff0000u;
            o.buttons=ordinary;
        }
        if (o.trigger > 0.6f) o.buttons |= GV_BTN_TRIGGER; if (o.squeeze > 0.6f) o.buttons |= GV_BTN_GRIP;
        // Catch a delayed wake even if the runtime omits a profile-change event.
        // No extra calls while disconnected or continuously held. Throttle
        // activation and actual presses separately so a wake on the frame
        // before the first button does not consume the button's retry.
        const u32 state=(activeInputs?1u:0u) | ((o.buttons&(GV_BTN_PRIMARY|GV_BTN_SECONDARY|GV_BTN_MENU|GV_BTN_STICK|GV_BTN_TRIGGER|GV_BTN_GRIP))<<1) | frameButtons[h];
        const u32 rising=state&~wakeState[h];
        const int lane=(rising&~1u)!=0;
        if(refresh)nextWake[h][0]=nextWake[h][1]=0;
        if(!profile[0] && !queriedProfiles && rising && nSync>=nextWake[h][lane]){
            wake=true;
            nextWake[h][lane]=nSync+8;
        }
        wakeState[h]=state;
        auto pose = [&](int a, XrSpace sp, GvPose &d, u32 bit) {
            // Action-space validity does not imply an active input binding (Meta PC
            // can keep inactive spaces tracked). Query this hand/action after sync;
            // preserve valid inferred poses and the separate tracked flags below.
            XrActionStatePose s{XR_TYPE_ACTION_STATE_POSE}; gi.action = act[a];
            if (!sp || XR_FAILED(sPose(sess, &gi, &s)) || !s.isActive) return;
            XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
            if (XR_SUCCEEDED(xrLocateSpace_(sp, local, t, &l)) && (l.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) && (l.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
                d.q[0] = l.pose.orientation.x; d.q[1] = l.pose.orientation.y; d.q[2] = l.pose.orientation.z; d.q[3] = l.pose.orientation.w; d.p[0] = l.pose.position.x; d.p[1] = l.pose.position.y; d.p[2] = l.pose.position.z; o.poseValid |= bit;
                const XrSpaceLocationFlags tracked = XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
                if ((l.locationFlags & tracked) == tracked) o.poseValid |= bit << 2;
            }
        };
        pose(A_GRIP, gripSp[h], o.grip, 1); pose(A_AIM, aimSp[h], o.aim, 2);
        if(reportInputs){
            static u32 lastReported[2]={~0u,~0u};
            if(lastReported[h]!=activeInputs){
                lastReported[h]=activeInputs;
                logf("controllers: %s active bindings: stick=%d trigger=%d grip=%d lower=%d upper=%d",
                     h?"right":"left",!!(activeInputs&1),!!(activeInputs&2),!!(activeInputs&4),!!(activeInputs&8),!!(activeInputs&16));
            }
        }
    }
    if(wake && sCurProf)publishProfiles=readProfiles(profiles,false);
    for(int h=0;h<2;++h){
        if(!strstr(publishProfiles?profiles[h]:S->inProfile[h],"/frame_controller_valve"))continue;
        auto &buttons=hd[h].buttons;
        buttons|=GV_BTN_FRAME_PAD|frameButtons[h];
        if(h==0){
            if(buttons&(13u<<16))buttons|=GV_BTN_SECONDARY;
            if(buttons&GV_BTN_PRIMARY)buttons|=2u<<16;
            if(buttons&GV_BTN_MENU)buttons|=32u<<16;
        }else{
            if(buttons&GV_BTN_PRIMARY)buttons|=0x1000u<<16;
            if(buttons&GV_BTN_SECONDARY)buttons|=0x2000u<<16;
            if(buttons&(0xc000u<<16))buttons|=GV_BTN_SECONDARY;
        }
    }
#ifdef GOTVR_FIRST_STEPS_HOST
    first_steps_host::sample(hd);
#endif
    const GvPose grips[2]={hd[0].grip,hd[1].grip};const unsigned gripValid=((hd[0].poseValid&1)?1u:0u)|((hd[1].poseValid&1)?2u:0u);
    const bool bothStill=stillness.update(t,grips,gripValid,(u32)S->renderEpoch);
    commit([&] {
        gvWriteBegin(&S->inSeq);
        // Readers must not consume the new profile with the previous packet's buttons.
        if(publishProfiles)for(int h=0;h<2;++h){
            memcpy(S->inProfile[h],profiles[h],sizeof S->inProfile[h]);
            S->inProfile[h][sizeof S->inProfile[h]-1]=0;
        }
        S->handStill=bothStill?1u:0u; S->inActive = 1; S->inTime = t; S->hand[0] = hd[0]; S->hand[1] = hd[1]; S->inSamples++;
        gvWriteEnd(&S->inSeq);
    });
    // A replacement XR vibration interrupts the prior one, so keep the pulse's
    // remaining lifetime rather than shortening it to the continuous 40 ms lease.
    if (sHapOn && sHapOff) {
        const u64 now = GetTickCount64();
        if (hapLastAt && now < hapLastAt) suspendHaptics();
        hapLastAt = now;
        // Only the game's pad poll expires continuous levels. A lost pad can leave
        // an old grab at full amplitude forever. Timed events own their own expiry.
        const LONG64 poll = S->padPollMs;
#ifdef GOTVR_FIRST_STEPS_HOST
        const bool inPractice=first_steps_host::room.active;
        static bool practiceOwnedLast=false;
        static first_steps::MotorEnvelope practiceEnvelope[2]{};
        if(practiceOwnedLast!=inPractice){
            for(int h=0;h<2;++h){hapPulseUntil[h]=0;hapPulseLevel[h]=0;practiceEnvelope[h]={};}
            practiceOwnedLast=inPractice;
        }
#else
        constexpr bool inPractice=false;
#endif
        const bool freshLevel = !inPractice && poll > 0 && poll != suspendedPadPoll && !hapSuspended
            && (u64)poll <= now && now - (u64)poll < 120;
        bool rejectedFocus = false;
        for (int h = 0; h < 2; ++h) {
            XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO}; hi.action = act[A_HAPTIC]; hi.subactionPath = handPath[h];
            if (hapSuspended) {
                // Discard even pulses queued after the last unfocused frame.
                hapSeen[h] = S->hapPulseSeq[h]; hapPulseUntil[h] = 0; hapPulseLevel[h] = 0;
                if (hapOn[h]) {
                    const XrResult stopped = sHapOff(sess, &hi);
                    if (stopped == XR_SESSION_NOT_FOCUSED) { suspendHaptics(); rejectedFocus = true; break; }
                    if (XR_SUCCEEDED(stopped)) hapOn[h] = false;
                }
            }
            const auto &clock=S->pulseClock[h];
            const LONG sequence=clock.sequence;MemoryBarrier();
            const LONG ps=S->hapPulseSeq[h];
            bool received=false,confirmedHit=false;u32 deliveryMs=0;
            if(inPractice)hapSeen[h]=ps;
            if (!inPractice && !(sequence&1) && ps!=hapSeen[h]) {
                const float amp=S->hapPulseAmp[h];const u32 ms=S->hapPulseMs[h];
                const u32 issued=clock.issuedMs;MemoryBarrier();
                // A game write can land between frame start and either hand,
                // especially while the previous OpenXR call is in flight.
                const u64 sampled=GetTickCount64();
                deliveryMs=u32(sampled)-issued;
                if(sequence==clock.sequence && deliveryMs<0x80000000u){
                    hapSeen[h]=ps;received=true;
                    confirmedHit=(u32(sequence)&0x40000000u)!=0;
                    hapPulseLevel[h]=std::isfinite(amp)&&amp>0 ? (amp>1.f?1.f:amp) : 0;
                    // A 30 Hz host can miss a quiet 21 ms collision tap completely.
                    // Only fresh, isolated collision events get a single short tail.
                    // A damage accent also has a bounded floor for a slow XR
                    // frame. Never start one following a long stall.
                    u32 left=deliveryMs<ms?ms-deliveryMs:0;
                    if(!left && sequence<0 && ms>=21 && ms<=32 && hapPulseLevel[h]<=.42f &&
                       deliveryMs<=34)left=8;
                    if(confirmedHit && ms && deliveryMs<=64 && deliveryMs<ms+24u && left<24)left=24;
                    hapPulseUntil[h]=hapPulseLevel[h]>0 && left ? sampled+left : 0;
                    if ((confirmedHit || hapPulseLevel[h]>=.99f) && !left && (loggedStrong[h]++<32 || !(loggedStrong[h]%64)))
                        logf("HAPTIC DELIVERY: hand %d request %ld expired before OpenXR, game-to-host %u ms, requested %u ms",
                             h,(long)ps,deliveryMs,ms);
                }
            }
#ifdef GOTVR_FIRST_STEPS_HOST
            if(inPractice){
                auto& motor=first_steps_host::room.gear.motor[h];
                if(hapSuspended)practiceEnvelope[h]={};
                else{
                    const auto event=practiceEnvelope[h].step(now,motor);
                    if(event.ms>0){hapPulseUntil[h]=now+event.ms;hapPulseLevel[h]=event.amp;received=true;}
                }
                motor={};
            }
#endif
            const u64 handNow=GetTickCount64();
            const u64 remaining = hapPulseUntil[h] > handNow ? hapPulseUntil[h] - handNow : 0;
            if (!remaining) { hapPulseUntil[h] = 0; hapPulseLevel[h] = 0; }
            const float raw = freshLevel ? S->hapLevel[h] : 0.f;
            const float level = std::isfinite(raw) && raw > .02f ? (raw > 1 ? 1 : raw) : 0;
            const float pulse = remaining ? hapPulseLevel[h] : 0;
            const float mixed = (pulse > level ? pulse : level) * hapMult, amp = mixed > 1 ? 1 : mixed;
            if (amp > 0) {
                const bool oneShot=pulse>=level && pulse>0;
                // OpenXR replaces any in-progress event on this hand. Reapplying the
                // same pulse every display frame restarts the runtime's effect.
                if(oneShot && !received && hapOn[h] && sentPulseUntil[h]==hapPulseUntil[h] &&
                   sentPulseAmp[h]==amp)continue;
                XrHapticVibration v{XR_TYPE_HAPTIC_VIBRATION}; v.amplitude = amp; v.frequency = XR_FREQUENCY_UNSPECIFIED;
                v.duration = pulse >= level && pulse > 0 ? (XrDuration)remaining * 1000000 : 40000000;
                const XrResult applied = sHapOn(sess, &hi, (XrHapticBaseHeader *)&v);
                if (applied == XR_SESSION_NOT_FOCUSED) { suspendHaptics(); rejectedFocus = true; break; }
                if (XR_SUCCEEDED(applied)){
                    hapOn[h]=true;sentPulseUntil[h]=oneShot?hapPulseUntil[h]:0;sentPulseAmp[h]=amp;
                }
                if(received && (confirmedHit || hapPulseLevel[h]>=.99f) && (loggedStrong[h]++<32 || deliveryMs>=60 || XR_FAILED(applied)))
                    logf("HAPTIC DELIVERY: hand %d request %ld game-to-OpenXR %u ms, remaining %llu ms, result %d",
                         h,(long)ps,deliveryMs,(unsigned long long)remaining,(int)applied);
            } else if (hapOn[h]) {
                const XrResult stopped = sHapOff(sess, &hi);
                if (stopped == XR_SESSION_NOT_FOCUSED) { suspendHaptics(); rejectedFocus = true; break; }
                if (XR_SUCCEEDED(stopped)) hapOn[h] = false;
            }
        }
        if (!rejectedFocus) hapSuspended = false;
    }
}
} // namespace xin
