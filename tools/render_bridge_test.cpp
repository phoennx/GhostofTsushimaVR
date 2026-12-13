#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <limits>
#include <filesystem>
static void logf(const char *, ...) {}
#include "../mod/src/render_bridge.h"
static int failures, requests, publications;
static bool acceptGuide=true;
static OFXR_ControlSnapshotV2 state;
static OFXR_DlssGuidePublicationV2 publication;
static void check(bool ok, const char *name) { if (!ok) { ++failures; printf("FAIL: %s\n", name); } }
static int controlGet(OFXR_ControlSnapshotV2 *p) noexcept { *p = state; return 1; }
static int controlSet(const OFXR_ControlSettingsV2 *p) noexcept { state.desired = *p; ++requests; return 1; }
static int guide(const OFXR_DlssGuidePublicationV2 *p) noexcept { publication = *p; ++publications; return acceptGuide ? 1 : 0; }
static void existingOverlayMigration() {
    namespace fs=std::filesystem;
    const fs::path dir=fs::absolute("ofxr-overlay-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    const fs::path profiles=dir/"profiles",appDir=profiles/"Profiles";
    fs::create_directories(appDir);
    const fs::path global=profiles/"ofxr-bridge.ini",app=appDir/"GoTVRHost.exe.ini",embedded=dir/"ofxr_bridge.ini";
    const auto set=[](const fs::path &p,const wchar_t *section,const wchar_t *key,const wchar_t *value){
        check(WritePrivateProfileStringW(section,key,value,p.c_str())!=FALSE,"prepare temporary private bridge profile");
    };
    const auto is=[](const fs::path &p,const wchar_t *section,const wchar_t *key,const wchar_t *value){
        wchar_t actual[80]{};
        GetPrivateProfileStringW(section,key,L"",actual,80,p.c_str());
        return !_wcsicmp(actual,value);
    };
    set(global,L"ofxr",L"overlay_enabled",L"0");set(global,L"ofxr",L"overlay_position",L"0");
    set(embedded,L"overlay",L"position",L"elliott_bottom");
    check(ofxr_overlay::prepare(profiles.c_str())&&!fs::exists(app),"first launch inherits full private profile without creating an incomplete app INI");
    check(is(embedded,L"overlay",L"position",L"off"),"embedded overlay is hidden before the first OpenXR frame");
    set(app,L"ofxr",L"overlay_enabled",L"1");set(app,L"ofxr",L"overlay_position",L"6");
    set(app,L"route.dlssg",L"frame_multiplier",L"3");set(embedded,L"overlay",L"position",L"elliott_bottom");
    check(ofxr_overlay::prepare(profiles.c_str())&&is(app,L"ofxr",L"overlay_enabled",L"0")&&
          is(app,L"ofxr",L"overlay_position",L"0")&&is(embedded,L"overlay",L"position",L"off"),
          "a legacy per-exe bottom panel cannot override the hidden private factory default");
    check(is(app,L"route.dlssg",L"frame_multiplier",L"3"),"display migration preserves unrelated generation preferences");
    set(app,L"ofxr",L"overlay_enabled",L"1");set(app,L"ofxr",L"overlay_position",L"6");
    check(ofxr_overlay::prepare(profiles.c_str())&&is(app,L"ofxr",L"overlay_position",L"6"),
          "a player's later choice to show the panel remains in effect");
    const auto migration=profiles/"gotvr-overlay-state.ini";fs::remove(migration);set(app,L"ofxr",L"overlay_position",L"3");
    check(ofxr_overlay::prepare(profiles.c_str())&&is(app,L"ofxr",L"overlay_position",L"3"),
          "an existing non-default panel location remains unchanged");
    set(app,L"ofxr",L"overlay_enabled",L"0");set(app,L"ofxr",L"overlay_position",L"6");
    check(ofxr_overlay::prepare(profiles.c_str())&&is(app,L"ofxr",L"overlay_enabled",L"0")&&
          is(app,L"ofxr",L"overlay_position",L"6"),"an already hidden app keeps its favorite position for the next toggle");
    fs::remove(migration);fs::remove(app);fs::remove(global);fs::remove(embedded);fs::remove(appDir);fs::remove(profiles);fs::remove(dir);
}

int main() {
    existingOverlayMigration();
    using namespace render_bridge;
    getControl = controlGet; setControl = controlSet; publish = guide; requested = true; cfg.frameGen = 2;
    control(false, false, true, false); check(!state.desired.enabled, "startup FG disabled");
    control(true, false, false, true); check(active && state.desired.enabled && state.desired.frame_generation == 2 && state.desired.motion_vectors == 1, "native DLSSG enabled");
    int n = requests; control(true, false, false, true); check(requests == n, "unchanged control has no new request");
    // OFXR forces backend 0 with DLSS frame generation in its own settings code; a provider request must ask for the same
    check(state.desired.backend == 0, "DLSS generation is requested with backend 0");
    state.desired.backend = 2; n = requests; control(true, false, false, true); check(requests == n + 1 && state.desired.backend == 0, "a profile backend of 2 is corrected to 0");
    cfg.ofxrBackend = -1; state.desired.backend = 2; n = requests; control(true, false, false, true); check(requests == n && state.desired.backend == 2, "ofxr_dlssg_backend=-1 leaves the profile backend");
    cfg.ofxrBackend = 0; control(true, false, false, true); check(state.desired.backend == 0, "back to backend 0");
    auto send = [](int eye, unsigned frame, unsigned depth, unsigned motion, float ms = 16, uint64_t cut = 0) {
        guides(eye, (ID3D12Resource*)1, (ID3D12Resource*)2, (ID3D12Resource*)3,
               (ID3D12CommandQueue*)4, (ID3D12GraphicsCommandList*)5, 2816, 2816,
               frame, depth, motion, 1877, 1877, 1877, 1877, .1f, ms, eye ? -.375f : .25f, eye ? .125f : -.4375f, cut);
    };
    send(0, 100, 98, 100); send(0, 100, 100, 98); send(0, 100, 100, 100, 0);
    check(publications == 0, "reject mismatched or untimed guides");
    send(0, 100, 100, 100); check(publications == 1 && publication.reset && publication.depth_inverted && publication.depth_infinite && publication.scale_x == -1877, "first left guides reset and units");
    check(std::isfinite(publication.camera_far) && publication.camera_far > publication.camera_near, "OFXR native validation requires finite far greater than near even with infinite depth");
    check(publication.jitter_x==.25f && publication.jitter_y==-.4375f && !publication.jittered,
          "left raster-depth offset is carried without marking motion vectors jittered");
    send(0, 100, 100, 100); check(publications == 1, "repeat image not republished");
    send(1, 100, 100, 100); check(publications == 2 && publication.reset && publication.stream == 0x475456520002ull, "independent right history");
    check(publication.jitter_x==-.375f && publication.jitter_y==.125f,
          "right depth retains its own projection offset");
    send(0, 102, 102, 102); check(!publication.reset, "continuous pair keeps history");
    send(0, 108, 108, 108); check(publication.reset, "skipped pairs reset history");
    control(true, true, false, true); n = publications; send(0, 110, 110, 110);
    check(!active && !state.desired.enabled && publications == n, "AFW disables generator and guide publication");
    control(false, false, false, true); check(!active, "AER disabled");
    control(true, false, true, true); check(!active, "flat menu disabled");
    control(true, false, false, false); check(!active, "stale pair disabled");
    cfg.frameGen = 1; control(true, false, false, true);
    check(active && state.desired.frame_generation == 0 && state.desired.motion_vectors == 0, "optical comparison mode");
    n = publications; send(0, 112, 112, 112); check(publications == n, "optical mode does not publish DLSS guides");
    cfg.frameGen = 3; state.desired.backend = 3; control(true,false,false,true);
    check(active && state.desired.frame_generation == 1 && state.desired.motion_vectors == 1 && state.desired.backend == 0,
          "full FidelityFX interpolation requests its SDK generator and engine guides");
    previousFrame[0]=previousFrame[1]=0;
    n=publications;send(0,114,114,114);send(1,114,114,114);
    check(publications==n+2 && publication.reset,"full FidelityFX receives independently primed eye guides");
    n=publications;send(0,116,114,116);check(publications==n,"full FidelityFX rejects stale depth");
    control(false,false,false,true);send(0,116,116,116);
    check(!active && publications==n,"full FidelityFX cannot accept an alternating eye as a native pair");
    control(true,true,false,true);check(!active,"full FidelityFX leaves AFW disabled");
    control(true,false,true,true);check(!active,"full FidelityFX leaves flat menu disabled");
    cfg.frameGen=1;control(true,false,false,true);
    // optical frame generation: the backend follows the multiplier OFXR's profile holds - FidelityFX (0) at 2x, the NVIDIA route that can do 3x (3) at 3x
    check(state.desired.backend == 0, "optical 2x is requested with backend 0");
    cfg.ofxrTriple = true; n = requests; control(true, false, false, true); check(requests == n + 1 && state.desired.backend == 3, "optical 3x is requested with backend 3");
    n = requests; control(true, false, false, true); check(requests == n, "no second request while nothing changes");
    cfg.ofxrOptical3xBackend = -1; state.desired.backend = 1; n = requests; control(true, false, false, true); check(requests == n && state.desired.backend == 1, "ofxr_optical_3x_backend=-1 leaves the profile backend");
    cfg.ofxrOptical3xBackend = 3; cfg.ofxrTriple = false; control(true, false, false, true); check(state.desired.backend == 0, "back at 2x: backend 0 again");
    cfg.frameGen = 2; cfg.ofxrTriple = true; state.desired.backend = 3; control(true, false, false, true); check(state.desired.backend == 0, "DLSS generation keeps backend 0 whatever the multiplier"); cfg.frameGen = 1; cfg.ofxrTriple = false; control(true, false, false, true);
    const float a[4] = {-.8f,.6f,.7f,-.65f}, b[4] = {-.6f,.9f,.6f,-.7f};
    const float f = render_policy::coverageFov(.9f, a, b, 1, 5);
    check(f > 1.97f && f < 1.98f, "shadow coverage includes outer right eye plus margin");
    check(render_policy::coverageFov(2.5f, a, b, 1, 5) == 2.5f, "never shrink original coverage");
    check(render_policy::coverageFov(.9f, a, b, 0, 5) == .9f, "invalid aspect leaves camera unchanged");
    float bad[4] = {NAN,.6f,.7f,-.7f};
    check(render_policy::coverageFov(.9f, bad, b, 1, 5) == .9f, "invalid headset FOV leaves camera unchanged");
    check(render_policy::flatFallback(false, false, false, false, false), "startup without camera publishes flat image");
    check(render_policy::flatFallback(true, false, false, false, false), "empty matching startup packet also publishes flat image");
    check(render_policy::flatFallback(false, true, false, true, true), "loading context publishes flat image");
    check(!render_policy::flatFallback(false, true, false, true, false), "gameplay mismatch cannot fabricate stereo");
    float h = .5f, v = .5f; render_policy::coverageTangents(h, v, a, b, 5);
    check(h > 1.51f && v > 1.0f, "culling tangents cover outer headset angles");
    const float wide[2]={h,v}, changed[2]={1.2f,1.f};
    for(float aspect:{1.f, .9f, 1.25f, 16.f/9.f}) {
        const float authored[2]={aspect*.75f,.75f};
        const float desired=render_policy::coverageFov(.9f,a,b,aspect,5);
        const auto pass=[&](const float* live,const float* saved,bool frozen) {
            return render_policy::coverageFov(.9f,a,b,
                render_policy::coverageAspect(live,wide,saved,frozen),5);
        };
        check(std::fabs(pass(authored,nullptr,false)-desired)<1.e-6f,"new lens covers both eyes");
        check(std::fabs(pass(wide,authored,false)-desired)<1.e-6f,"re-entered camera keeps native lens aspect");
        check(std::fabs(pass(changed,authored,true)-desired)<1.e-6f,"frozen eye keeps first eye's coverage");
        check(pass(changed,authored,false)==render_policy::coverageFov(.9f,a,b,1.2f,5),"engine aspect change wins on next simulation");
        check(pass(wide,nullptr,true)==render_policy::coverageFov(.9f,a,b,h/v,5),"other camera cannot inherit the cache");
    }
    check(render_policy::nativePace(true,true,true,false,false), "native FG takes pacing ownership");
    check(!render_policy::nativePace(false,true,true,false,false), "no bridge leaves game pacing unchanged");
    check(!render_policy::nativePace(true,false,true,false,false), "dead host cannot hold game pacing");
    check(!render_policy::nativePace(true,true,false,false,false), "non-native mode not paced by FG");
    check(!render_policy::nativePace(true,true,true,true,false), "AFW keeps its own pacer");
    check(!render_policy::nativePace(true,true,true,false,true), "menu cannot wait on native FG");
    check(render_policy::nativeConsumedTicket(42,44,true)==44,"camera's newer host packet is consumed by this tick");
    check(render_policy::nativeConsumedTicket(44,42,true)==44,"reused tracking cannot move consumed packet backwards");
    check(render_policy::nativeConsumedTicket(42,43,true)==42,"incomplete packet cannot advance pacing");
    check(render_policy::nativeConsumedTicket(42,44,false)==42,"non-native modes keep their pacer");
    check(render_policy::nativeConsumedTicket(0xfffffffeu,0,true)==0,"host sequence wrap still advances");
    const auto pairId=[](uint32_t epoch,uint32_t frame){return uint64_t(epoch)<<32|frame;};
    check(!render_policy::nativeBacklogFull(pairId(2,100),0),"unprimed bridge cannot block producer");
    check(!render_policy::nativeBacklogFull(pairId(2,100),pairId(1,96)),"old epoch acknowledgment cannot block new scene");
    check(!render_policy::nativeBacklogFull(pairId(2,100),pairId(2,100)),"consumed pair leaves queue empty");
    check(!render_policy::nativeBacklogFull(pairId(2,102),pairId(2,100)),"one queued pair permits another render");
    check(render_policy::nativeBacklogFull(pairId(2,104),pairId(2,100)),"two queued pairs prevent overwriting next history");
    check(!render_policy::nativeBacklogFull(pairId(2,98),pairId(2,100)),"newer acknowledgment cannot create false backlog");
    check(render_policy::nativeBacklogFull(pairId(2,2),pairId(2,0xfffffffe)),"queue bound survives frame wrap");
    check(!render_policy::nativeBacklogFull(pairId(2,0),pairId(2,0xfffffffe)),"single pending wrapped pair stays eligible");
    check(!render_policy::retireGuides(true,true,true,false,false), "no acquired eye preserves valid history");
    check(!render_policy::retireGuides(true,true,false,false,false), "no replacement color preserves last history even if candidate has missing guides");
    check(render_policy::retireGuides(true,true,true,true,false), "partial left replacement retires history");
    check(render_policy::retireGuides(true,true,true,false,true), "partial right replacement retires history");
    check(render_policy::retireGuides(true,true,false,true,true), "new unguided color retires history");
    check(render_policy::retireGuides(true,false,true,false,false), "stalled producer still retires history");
    check(render_policy::retireGuides(false,true,true,false,false), "leaving native gameplay retires history");
    check(!render_policy::retireGuides(true,true,true,true,true), "complete guided stereo preserves history");
    check(render_policy::repeatNativeFg(2,true,true,true,true,true,true,true,true), "unchanged guided pair reuses released images");
    for (int missing=0;missing<8;++missing) {
        if(missing==2)continue; // guide age expires separately from color identity
        bool guards[8]={true,true,true,true,true,true,true,true};guards[missing]=false;
        check(!render_policy::repeatNativeFg(2,guards[0],guards[1],guards[2],guards[3],guards[4],guards[5],guards[6],guards[7]),
              "new, unprimed or partial pair must not reuse released images");
    }
    check(render_policy::repeatNativeFg(1,true,false,true,true,true,true,true,false),
          "optical repeats preserve capture identity without inventing guides");
    check(!render_policy::repeatNativeFg(3,true,false,true,true,true,true,true,false),
          "full FI still requires matching guides on repeats");
    for (int mode : {0,4})
        check(!render_policy::repeatNativeFg(mode,true,true,true,true,true,true,true,true),
              "disabled or unsupported generator cannot retain native FG images");
    for(int mode:{1,2,3})check(render_policy::repeatNativeFg(mode,true,false,false,true,true,true,true,false),
          "expired guides cannot turn unchanged live color into a new endpoint");
    for (int missing : {0,3,4,5,6}) {
        bool guards[8]={true,false,true,true,true,true,true,false};guards[missing]=false;
        check(!render_policy::repeatNativeFg(1,guards[0],guards[1],guards[2],guards[3],guards[4],guards[5],guards[6],guards[7]),
              "optical repeat cannot bypass context, release or eye identity");
    }
    // Three produced pairs, six display requests. A temporary producer stall
    // must retain the endpoint, rather than creating three fake optical inputs.
    unsigned displayed=0, captures=0, repeats=0;
    for (unsigned frame : {100u,100u,102u,102u,102u,104u}) {
        const bool same=displayed==frame;
        if(render_policy::repeatNativeFg(1,true,false,true,displayed!=0,displayed!=0,same,same,false))++repeats;
        else {++captures;displayed=frame;}
    }
    check(captures==3 && repeats==3 && displayed==104,
          "optical stalled sequence captures each real endpoint exactly once");
    cfg.frameGen=3;control(true,false,false,true);previousFrame[0]=previousFrame[1]=0;
    send(0,200,200,200,16,40);send(1,200,200,200,16,40);
    send(0,202,202,202,16,40);check(!publication.reset,"steady shot preserves left history");
    send(1,202,202,202,16,40);check(!publication.reset,"steady shot preserves right history");
    send(0,204,204,204,16,41);check(publication.reset,"continuous frame IDs still reset on native shot cut");
    send(1,204,204,204,16,41);check(publication.reset,"same native shot cut resets the other eye independently");
    send(0,206,206,206,16,41);check(!publication.reset,"cut resets only the first accepted frame");
    send(1,206,206,206,16,41);check(!publication.reset,"right cut reset is not prolonged");
    acceptGuide=false;send(0,208,208,208,16,42);
    check(publication.reset && previousFrame[0]==206 && previousCut[0]==41,"rejected publication cannot consume the cut");
    acceptGuide=true;send(0,208,208,208,16,42);check(publication.reset,"retry retains required cut reset");
    send(1,208,208,208,16,42);
    auto historyPlan=historyRestart.plan(true,208,208);historyRestart.submitted(historyPlan,true);
    send(0,212,212,212,16,42);check(publication.reset,"one omitted native render still requires reset");
    check(!historyRestart.plan(true,212,212).valid,"only one published eye cannot announce a stereo restart");
    acceptGuide=false;send(1,212,212,212,16,42);check(!historyRestart.plan(true,212,212).valid,"refused right guide cannot complete a reset");
    acceptGuide=true;send(1,212,212,212,16,42);historyPlan=historyRestart.plan(true,212,212);
    check(historyPlan.valid&&historyPlan.space!=historyRestart.space,"actual successful stereo publications choose early reset");
    historyRestart.submitted(historyPlan,true);check(historyRestart.plan(true,212,212).space==historyPlan.space,"same published image retains reset space");
    float depthOffset[2]{};
    check(render_policy::depthJitter(200,200,.5f/1877,.875f/1877,1877,1877,depthOffset) &&
          std::fabs(depthOffset[0]-.25f)<1e-6f && std::fabs(depthOffset[1]+.4375f)<1e-6f,
          "projection offset converts to top-left depth pixels at actual render size");
    check(!render_policy::depthJitter(199,200,0,0,1877,1877,depthOffset),"stale raster projection refused");
    check(!render_policy::depthJitter(200,200,NAN,0,1877,1877,depthOffset),"invalid raster offset refused");
    check(!render_policy::depthJitter(200,200,1,0,1877,1877,depthOffset),"asymmetric frustum shift is not a jitter sample");
    check(!render_policy::depthJitter(200,200,0,0,0,1877,depthOffset),"missing depth extent refused");
    check(render_policy::depthJitter(200,200,0,0,1877,1877,depthOffset),"valid zero jitter accepted");
    // Classify the effective V2 request, including backend=-1 and hidden
    // runtime multiplier retained from OFXR startup, without guessing 2x.
    multiplierProfile.startup=ofxr_multiplier::startup(0,0,{0,3});
    cfg.frameGen=1;cfg.ofxrTriple=false;cfg.ofxrOpticalBackend=0;
    control(true,false,false,true);check(configuredMultiplier==3,"modern optical frame_multiplier=3 retained");
    cfg.frameGen=3;control(true,false,false,true);
    check(configuredMultiplier==2,"V2 fullFI uses triple rather than optical runtime factor3");
    cfg.frameGen=2;control(true,false,false,true);
    check(configuredMultiplier==2,"V2 DLSS-G does not reinterpret runtime factor3 as triple");
    multiplierProfile.startup=ofxr_multiplier::startup(0,0,{0,4});
    control(true,false,false,true);check(configuredMultiplier==4,"V2 DLSS-G carries explicit runtime factor4");
    cfg.frameGen=1;cfg.ofxrOpticalBackend=-1;state.desired.backend=3;
    control(true,false,false,true);check(configuredMultiplier==2,"backend=-1 resolves through actual desired Djules backend");
    multiplierProfile.startup={};control(true,false,false,true);
    check(active&&configuredMultiplier==0,"unknown factor leaves optical active without inventing2x");
    control(true,false,true,true);check(!active,"unknown classification does not bypass menu disable");
    printf("render bridge: %d failures\n", failures); return failures ? 1 : 0;
}
