#pragma once
#include "render_config.h"
#include "../../launcher/src/ofxr_discovery.h"
#include "ofxr_startup.h"
#include "render_policy.h"
#include "../../launcher/src/steamvr_manifest.h"
#include "ofxr_profile.h"
#include "ofxr_overlay.h"
#include "ofxr_history_restart.h"
#include "third_party/ofxr/provider_api.hpp"
namespace render_bridge {
static render_config::Settings cfg;
static const char *layerName = ofxr_startup::name;
static bool requested = false, active = false;
static ofxr_profile::Result multiplierProfile;
static wchar_t appProfile[MAX_PATH]{};
static bool checkCreatedProfile=false;
static int configuredMultiplier=0; // 0 unknown; configured request, not a delivery receipt
static decltype(&OFXR_GetControlSnapshotV2) getControl;
static decltype(&OFXR_RequestControlV2) setControl;
static decltype(&OFXR_PublishDlssGuidesV2) publish;
static decltype(&OFXR_RetireDlssGuideStreamV2) retire;
static decltype(&OFXR_GetDlssGuideStatisticsV2) statistics;
static uint32_t previousFrame[2] = {};
static uint64_t previousCut[2] = {};
static ofxr_history_restart::State historyRestart;
static uint64_t accepted = 0, rejected = 0, gapResets = 0, cutResets = 0;
// Preserve real guide discontinuities. The earlier ofxr_gap_bridge shortcut
// suppressed a reset without composing motion across the omitted render. Early
// projection-space priming now repairs the recovery path instead. Legacy INI
// text is left untouched, but no longer authorizes mismatched endpoints.
static int configuredHoldMs = -1; static uint32_t offHoldMs = 1500; static uint64_t offHoldSince = 0, offHoldKept = 0, offHoldExpired = 0; static bool everAllowed = false;   // 22 Nov ofxr_off_hold_ms (render_policy::fgKeepOn)
static bool file(const wchar_t *path) { const DWORD a = GetFileAttributesW(path); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool runtime(const wchar_t *dir) {
    wchar_t ini[MAX_PATH], value[MAX_PATH] = {}; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", dir); cfg.read(ini);
    {
        wchar_t global[MAX_PATH];
        swprintf(appProfile,MAX_PATH,L"%ls\\OFXR\\profiles\\Profiles\\GoTVRHost.exe.ini",dir);
        swprintf(global,MAX_PATH,L"%ls\\OFXR\\profiles\\ofxr-bridge.ini",dir);
        multiplierProfile=ofxr_profile::read(appProfile,global);
        checkCreatedProfile=cfg.frameGen && !multiplierProfile.app;
        cfg.ofxrTriple=multiplierProfile.triple;
        configuredMultiplier=0;
        if(cfg.frameGen)logf("OFXR startup multiplier: %s profile, generator %d backend %d, runtime factor %d triple %d, classification %s (startup settings only; provider V2 has no actual-factor query)",
            multiplierProfile.app?"app":"global",multiplierProfile.generator,multiplierProfile.backend,
            multiplierProfile.startup.runtime,int(cfg.ofxrTriple),multiplierProfile.startup.known?"known":"unknown");
    }
    wchar_t selection[32]; GetPrivateProfileStringW(L"gotvr", L"vr_runtime", L"", selection, 32, ini);
    // Preserve the older explicit-manifest option only when the new selector is absent.
    if ((!selection[0] && cfg.runtimeJson[0]) || !_wcsicmp(cfg.runtime, L"custom")) {
        if (!cfg.runtimeJson[0]) { logf("runtime: custom requires xr_runtime_json"); return false; }
        if (cfg.runtimeJson[1] == L':' || cfg.runtimeJson[0] == L'\\') wcsncpy(value, cfg.runtimeJson, MAX_PATH - 1);
        else swprintf(value, MAX_PATH, L"%ls\\%ls", dir, cfg.runtimeJson);
    } else if (!_wcsicmp(cfg.runtime, L"auto")) {
        logf("runtime: automatic (OpenXR loader selection)"); return true;
    } else if (!_wcsicmp(cfg.runtime, L"steamvr")) {
        const std::wstring selected=steamvr_manifest::installed();
        if (!steamvr_manifest::selectForProcess(selected)) {
            logf("runtime: explicit SteamVR selection unavailable: %ls", selected.c_str());
            return false;
        }
        logf("runtime: process-local selection %ls", selected.c_str()); return true;
    } else if (!_wcsicmp(cfg.runtime, L"virtualdesktop") || !_wcsicmp(cfg.runtime, L"oculus")) {
        wchar_t pf[MAX_PATH] = {}; GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
        swprintf(value, MAX_PATH, !_wcsicmp(cfg.runtime, L"oculus") ? L"%ls\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json" : L"%ls\\Virtual Desktop Streamer\\OpenXR\\virtualdesktop-openxr.json", pf);
    } else { logf("runtime: unknown vr_runtime=%ls", cfg.runtime); return false; }
    if (!file(value)) { logf("runtime: selected manifest missing: %ls; use custom for another install location", value); return false; }
    if (!SetEnvironmentVariableW(L"XR_RUNTIME_JSON", value)) return false;
    logf("runtime: process-local selection %ls", value); return true;
}
static void withoutLayer(const char *reason) {
    logf("OFXR unavailable: %s. Native VR without frame generation for this run. Saved mode %d unchanged.",
         reason, cfg.frameGen);
    requested = active = checkCreatedProfile = false;
    cfg.frameGen = 0; configuredMultiplier = 0;
    getControl=nullptr; setControl=nullptr; publish=nullptr; retire=nullptr; statistics=nullptr;
}
static bool setup(const wchar_t *dir) {
    { wchar_t gapIni[MAX_PATH]; swprintf(gapIni, MAX_PATH, L"%ls\\gotvr.ini", dir);
      wchar_t value[32]{};
      if(GetPrivateProfileStringW(L"gotvr",L"ofxr_off_hold_ms",L"",value,32,gapIni)){
          const int ms=GetPrivateProfileIntW(L"gotvr",L"ofxr_off_hold_ms",1500,gapIni);
          configuredHoldMs=ms<0?0:ms;
      }else configuredHoldMs=-1; }
    wchar_t path[MAX_PATH]; swprintf(path, MAX_PATH, L"%ls\\OFXR\\XR_APILAYER_OFXRBridge.json", dir);
    requested = cfg.frameGen != 0;
    // Suppress the global implicit bridge even when private startup fails.
    SetEnvironmentVariableW(L"XRFG_DISABLE_OFXR_BRIDGE", L"1");
    if (!requested) return true;
    if (!file(path)) { withoutLayer("private manifest missing. Install OFXR in the launcher"); return true; }
    const DWORD rid = ofxr_discovery::integrity();
    const bool pathReady = ofxr_discovery::privatePath(dir);
    logf("OFXR discovery: integrity=%lu restricted=%d privatePath=%d",rid,int(ofxr_discovery::restricted(rid)),int(pathReady));
    if (ofxr_discovery::restricted(rid)) {
        withoutLayer("OpenXR ignores private layers above medium integrity. Restart Steam, the launcher and the game without Run as administrator");
        return true;
    }
    if (!pathReady) { withoutLayer("could not set the private layer search path"); return true; }
    swprintf(path, MAX_PATH, L"%ls\\OFXR\\profiles", dir); CreateDirectoryW(path, nullptr);
    if (!ofxr_overlay::prepare(path)) logf("OFXR: could not initialize the private headset overlay preference");
    SetEnvironmentVariableW(L"OFXR_BRIDGE_PROFILE_DIR", path);
    {   // 0.22.256 (owner, 16 Nov: "Turn it on but ONLY for 3x optical fg because the other settings seemed to work fine"): OFXR v773 at 3x on its Virtual
        // Desktop path makes no generated frame once its frame generation was switched off once (a menu, a load: its presenter's stop request stays latched and
        // every 3x pair is refused "synthesis busy" - his logs of 13:36 and 13:49, openxr_layer.cpp 12297 - 12311). OFXR's other transport ("SteamVR path",
        // [tray] pacing = force_steamvr in its profile folder's ofxr-bridge.ini, read at session creation) has no such refusal - the same build ran 3x on it on
        // the simulator through the same off / on switches. So: optical frame generation AND 3x -> force_steamvr for this session; anything else -> the value is
        // put back to auto, but only where this host had set it (its own marker). ofxr_3x_steamvr_path 0 in gotvr.ini = never touch it
        wchar_t gi[MAX_PATH], oi[MAX_PATH], cur[32] = {}; swprintf(gi, MAX_PATH, L"%ls\\gotvr.ini", dir); swprintf(oi, MAX_PATH, L"%ls\\ofxr-bridge.ini", path);
        const bool on = GetPrivateProfileIntW(L"gotvr", L"ofxr_3x_steamvr_path", 1, gi) != 0, want = on && cfg.frameGen == 1 && cfg.ofxrTriple;
        const bool mine = GetPrivateProfileIntW(L"gotvr_host", L"pacing_set", 0, oi) != 0; GetPrivateProfileStringW(L"tray", L"pacing", L"auto", cur, 32, oi);
        if (want && _wcsicmp(cur, L"force_steamvr")) { const BOOL ok = WritePrivateProfileStringW(L"tray", L"pacing", L"force_steamvr", oi) && WritePrivateProfileStringW(L"gotvr_host", L"pacing_set", L"1", oi);
            logf("OFXR 3x: its SteamVR transport is asked for this session ([tray] pacing %ls -> force_steamvr in OFXR's profile folder: %s) - OFXR's Virtual Desktop path makes no 3x frames after its first switch-off (ofxr_3x_steamvr_path 1)", cur, ok ? "written" : "COULD NOT write"); }
        else if (want) logf("OFXR 3x: its SteamVR transport is asked for this session ([tray] pacing is force_steamvr already; ofxr_3x_steamvr_path 1)");
        else if (mine && !_wcsicmp(cur, L"force_steamvr")) { WritePrivateProfileStringW(L"tray", L"pacing", L"auto", oi); WritePrivateProfileStringW(L"gotvr_host", L"pacing_set", L"0", oi);
            logf("OFXR: [tray] pacing put back to auto (this session is not optical 3x; the host had set force_steamvr)"); } }
    return true;
}
static void bind() {
    if (!requested) return;
    HMODULE module = GetModuleHandleW(L"XR_APILAYER_XRFrameBridge_diagnostic.dll");
    if (!module) { withoutLayer("layer not loaded"); return; }
    const auto version = (uint32_t (*)())GetProcAddress(module, "OFXR_GetProviderApiVersionV2");
    getControl = (decltype(getControl))GetProcAddress(module, "OFXR_GetControlSnapshotV2");
    setControl = (decltype(setControl))GetProcAddress(module, "OFXR_RequestControlV2");
    publish = (decltype(publish))GetProcAddress(module, "OFXR_PublishDlssGuidesV2");
    retire = (decltype(retire))GetProcAddress(module, "OFXR_RetireDlssGuideStreamV2");
    statistics = (decltype(statistics))GetProcAddress(module, "OFXR_GetDlssGuideStatisticsV2");
    auto configure = (decltype(&OFXR_ConfigureDlssGuidesV2))GetProcAddress(module, "OFXR_ConfigureDlssGuidesV2");
    if (!version || version() != 2 || !getControl || !setControl || !publish || !retire || !configure) {
        withoutLayer("incompatible provider API"); return;
    }
    configure(cfg.guided() ? 1 : 0);
    logf("OFXR: provider API v2 bound; waiting for native stereo frames (mode %d)", cfg.frameGen);
}
static void control(bool native, bool afw, bool flat, bool fresh, bool quadOnly = false) {
    const bool allow = render_policy::nativeFg(requested, native, afw, flat, fresh);
    if (!getControl || !setControl) { active = false; configuredMultiplier=0; return; }
    OFXR_ControlSnapshotV2 state{}; if (!getControl(&state)) { active = false; configuredMultiplier=0; return; }
    // On the first launch the layer creates the executable profile only when
    // it binds the app. Read that profile once when its first session exists.
    if(checkCreatedProfile && state.sessions) {
        checkCreatedProfile=false;
        const auto created=ofxr_profile::read(appProfile,appProfile);
        if(created.app) {
            multiplierProfile=created;
            cfg.ofxrTriple=created.triple;
            logf("OFXR session profile: generator %d backend %d, configured factor %d, classification %s",
                 created.generator,created.backend,created.startup.runtime,created.startup.known?"known":"unknown");
        }
    }
    // 22 Nov: a short break (a cutscene's edge, a one-frame flat picture, a late game frame) does not switch the generator off and on (fgKeepOn)
    const uint64_t holdNow = GetTickCount64(), holdWas = offHoldSince;
    static bool holdExpired = false;
    if (allow) everAllowed = true;   // a generator left on by an earlier session is not "held" at start-up: off at once, as before
    if (!allow) offHoldMs=render_policy::nativeHoldMs(configuredHoldMs,quadOnly && flat && fresh && !afw);
    const bool keepOn = render_policy::fgKeepOn(offHoldSince, allow, requested && !afw && everAllowed, state.desired.enabled != 0, holdNow, offHoldMs);
    if (allow) { if (holdWas && !holdExpired) { ++offHoldKept; if (offHoldKept <= 12 || offHoldKept % 50 == 0) logf("OFXR: the generator was kept through a %llu ms break - not switched off and on (%llu kept, %llu breaks outlasted the %u ms; ofxr_off_hold_ms)", (unsigned long long)(holdNow - holdWas), (unsigned long long)offHoldKept, (unsigned long long)offHoldExpired, offHoldMs); }
        holdExpired = false; }
    else if (holdWas && !keepOn && !holdExpired) { holdExpired = true; ++offHoldExpired; }
    auto want = state.desired; want.enabled = keepOn ? 1 : 0;
    want.frame_generation = render_policy::bridgeGenerator(cfg.frameGen);
    want.motion_vectors = cfg.guided() ? 1 : 0;
    if (cfg.frameGen == 3) want.backend = 0; // Full FidelityFX FI, not the image-only OF compositor.
    if (cfg.frameGen == 2 && cfg.ofxrBackend >= 0) want.backend = cfg.ofxrBackend;
    if (cfg.frameGen == 1) { const int b = cfg.ofxrTriple ? cfg.ofxrOptical3xBackend : cfg.ofxrOpticalBackend; if (b >= 0) want.backend = b; } // preserve the configured legacy Djules selection
    if (want.enabled != state.desired.enabled || want.frame_generation != state.desired.frame_generation || want.motion_vectors != state.desired.motion_vectors || want.backend != state.desired.backend) {
        static int told = 0;
        if (told < 8) { ++told; logf("OFXR request: enabled %d->%d, generator %d->%d, guides %d->%d, backend %d->%d (preset %d scale %d; OFXR revision %llu, sessions %u, providers %u)",
            state.desired.enabled, want.enabled, state.desired.frame_generation, want.frame_generation, state.desired.motion_vectors, want.motion_vectors,
            state.desired.backend, want.backend, want.preset, want.scale, (unsigned long long)state.revision, state.sessions, state.providers); }
        if (!setControl(&want)) { active = false; configuredMultiplier=0; logf("OFXR: mode request refused"); return; }
    }
    // V2 changes generator/backend while preserving the embedded runtime
    // multiplier. Resolve backend=-1 through the actual desired request above.
    const int factor=ofxr_multiplier::requested(multiplierProfile.startup,want.frame_generation,want.backend);
    if(factor!=configuredMultiplier)logf("OFXR configured factor: %d -> %d (0 unknown), provider generator %d backend %d; not proof of delivered multiplier",configuredMultiplier,factor,want.frame_generation,want.backend);
    configuredMultiplier=factor;
    if (active != allow) { previousFrame[0] = previousFrame[1] = 0; historyRestart.clearInputs();
        logf("OFXR: frame generation %s (native %d AFW %d flat %d fresh %d)%s", allow ? "allowed" : "disabled", native, afw, flat, fresh, !allow && keepOn ? " - the generator itself is kept for a short break (ofxr_off_hold_ms)" : ""); }
    active = allow;
    static uint64_t lastStats = 0; const uint64_t now = GetTickCount64();
    if (active && statistics && now - lastStats > 10000) {
        lastStats = now; OFXR_DlssGuideStatisticsV2 s{};
        if (statistics(&s)) { static uint64_t usedBefore = 0, publishedBefore = 0;
            // 'used' counts accepted guide pairs, including SDK reset copies.
            // It does not prove distinct interpolated pixels or display rate.
            const uint64_t du = s.used >= usedBefore ? s.used - usedBefore : s.used, dp = s.published >= publishedBefore ? s.published - publishedBefore : s.published;
            usedBefore = s.used; publishedBefore = s.published;
            logf("OFXR guide status: published %llu matched %llu used %llu stale %llu failures %llu status %u; ready %u errors %u last %d | last 10 s: published %llu, used %llu%s; backend %d generator %d",
            (unsigned long long)s.published, (unsigned long long)s.matched, (unsigned long long)s.used,
            (unsigned long long)s.resolve_stale_pairs, (unsigned long long)s.snapshot_failures, s.status, state.ready, state.errors, state.last_error,
            (unsigned long long)dp, (unsigned long long)du, dp > 20 && !du ? " - NO GENERATED FRAMES" : "", state.desired.backend, state.desired.frame_generation);
            // Input acceptance is not a generated-frame presentation receipt.
            logf("OFXR input detail: invalid publications %llu, missing streams %llu, queue mismatches %llu, temporal rejects %llu, invalid rejects %llu, history-gap resets %llu (per-eye); pending %u bypass %u",
                (unsigned long long)s.invalid_publications,(unsigned long long)s.resolve_missing_streams,
                (unsigned long long)s.resolve_queue_mismatches,(unsigned long long)s.temporal_rejections,
                (unsigned long long)s.invalid_rejections,(unsigned long long)gapResets,state.pending,state.bypass);
        }
    }
}
// 22 Nov: the host is closing - the generator is asked off now, whatever break it was being kept through (the provider keeps its last request)
static void off() {
    offHoldSince = 0; everAllowed = false; if (!getControl || !setControl) return;
    OFXR_ControlSnapshotV2 state{}; if (!getControl(&state) || !state.desired.enabled) return;
    auto want = state.desired; want.enabled = 0; const bool ok = setControl(&want) != 0; active = false; logf("OFXR: generator asked off at shutdown (%s)", ok ? "accepted" : "refused");
}
static void reset() {
    if (retire) { retire(0x475456520001ull); retire(0x475456520002ull); }
    previousFrame[0] = previousFrame[1] = 0;
    historyRestart.clearInputs();
}
static void guides(int eye, ID3D12Resource *output, ID3D12Resource *motion, ID3D12Resource *depth,
                   ID3D12CommandQueue *queue, ID3D12GraphicsCommandList *list, uint32_t width, uint32_t height,
                   uint32_t frame, uint32_t depthFrame, uint32_t motionFrame, uint32_t mw, uint32_t mh,
                   uint32_t dw, uint32_t dh, float nearM, float deltaMs, float jitterX, float jitterY, uint64_t cutSerial) {
    if (!active || !cfg.guided() || !publish || eye < 0 || eye > 1 || !motion || !depth || !output ||
        !render_policy::guidesMatch(frame, depthFrame, motionFrame, mw, mh, deltaMs) || !dw || !dh ||
        !std::isfinite(nearM) || nearM <= 0 || previousFrame[eye] == frame ||
        !std::isfinite(jitterX) || !std::isfinite(jitterY) || std::fabs(jitterX)>2 || std::fabs(jitterY)>2) return;
    OFXR_DlssGuidePublicationV2 p{};
    p.stream = 0x475456520001ull + eye; p.output = output; p.motion_vectors = motion; p.depth = depth;
    p.producer_queue = queue; p.producer_command_list = list;
    p.output_width = width; p.output_height = height; p.motion_width = mw; p.motion_height = mh;
    p.depth_width = dw; p.depth_height = dh;
    // GoT AA_Velocity: this-minus-previous UV, y down. NGX: previous-minus-current pixels.
    p.scale_x = -(float)mw; p.scale_y = -(float)mh; p.jittered = 0;
    // Motion vectors are unjittered; the copied raster depth is not. Both
    // native DLSS-G and full FidelityFX FI consume this depth-grid offset.
    p.jitter_x = jitterX; p.jitter_y = jitterY;
    p.resource_state = D3D12_RESOURCE_STATE_COMMON; p.depth_resource_state = D3D12_RESOURCE_STATE_COMMON;
    // OFXR native DLSSG validates far > near even for an infinite projection.
    // depth_infinite retains the game projection; zero far fails native validation.
    p.camera_near = nearM; p.camera_far = fmaxf(1000.0f, nearM * 2.0f); p.depth_inverted = 1; p.depth_infinite = 1;
    p.frame_time_delta_ms = deltaMs; p.reset = render_policy::guideHistoryReset(previousFrame[eye], frame, previousCut[eye] == cutSerial);
    if (p.reset && previousFrame[eye] && frame-previousFrame[eye] != 2) {
        ++gapResets;
        if (gapResets <= 8 || gapResets % 100 == 0) logf("OFXR history gap: eye %d previous %u current %u; resets %llu",eye,previousFrame[eye],frame,(unsigned long long)gapResets);
    }
    if (publish(&p)) {
        if (previousFrame[eye] && previousCut[eye]!=cutSerial) {
            ++cutResets;
            if(cutResets<=8 || cutResets%100==0)
                logf("OFXR native camera cut: eye %d frame %u serial %llu -> %llu; accepted cut resets %llu",
                    eye,frame,(unsigned long long)previousCut[eye],(unsigned long long)cutSerial,(unsigned long long)cutResets);
        }
        previousFrame[eye] = frame; previousCut[eye] = cutSerial; accepted++;
        historyRestart.published((unsigned)eye, frame, p.reset != 0);
    } else rejected++;
    if ((accepted + rejected) <= 4 || (accepted + rejected) % 600 == 0)
        logf("OFXR guides: accepted %llu rejected %llu; eye %d frame %u (does not prove generated output)", (unsigned long long)accepted, (unsigned long long)rejected, eye, frame);
}
}
