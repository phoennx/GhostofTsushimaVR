// Process-local Cheeky integration; never loads a second proxy.
// ABI: CheekyFoveatedDLSS shared/runtime_host_api.hpp and standalone/host.cpp.
#pragma once
#include "render_config.h"
#include "cheeky_afw_api.h"
#include "cheeky_runtime_adapter.h"
#include "cheeky_center.h"
#include "afw_crop_grid.h"
namespace render_addons {
static render_config::Settings cfg;
static HMODULE cheeky;
static cheeky_runtime::Adapter runtimeAdapter;
static bool (*command)(const char *);
static bool (*snapshot)(char *, uint32_t);
static bool sent = false, acknowledged = false;
static uint64_t attemptAt = 0;
static std::atomic<bool> ready{false};
static CheekyBeginHostAfwV1 beginHostAfw=nullptr;
static CheekyEndHostAfwV1 endHostAfw=nullptr;
struct AfwView { CheekyHostAfwV1 data; int phase=-1; uint64_t noted=0; bool valid=false; };
static AfwView afwView;
static AfwView nativeView[2];   // 0.22.234 native stereo: each eye's own projection (companion afw2), kept per eye - both eyes are evaluated in one tick
static std::atomic<uint64_t> nNativeBegun{0}, nNativeRefused{0}, nNativeNoView{0};
static SRWLOCK afwViewLock=SRWLOCK_INIT;
static std::atomic<uint64_t> afwPerViewAt{0};
static void noteAfwView(uint32_t frame,uint32_t epoch,int eye,int phase,const float (&fovs)[2][4],const float *projection,bool native=false) {
    AfwView view; view.data.frame=frame; view.data.epoch=epoch; view.data.eye=eye; view.phase=phase; view.noted=GetTickCount64();
    view.valid=eye>=0 && eye<2 && epoch!=0;
    for(int e=0;e<2;e++) {
        float *m=view.data.projection[e]; memcpy(m,projection,64);
        const float l=tanf(fovs[e][0]),r=tanf(fovs[e][1]),u=tanf(fovs[e][2]),d=tanf(fovs[e][3]);
        if(!(l<0 && r>0 && d<0 && u>0))view.valid=false;
        m[0]=2/(r-l); m[5]=2/(u-d); m[8]=-m[11]*(r+l)/(r-l); m[9]=-m[11]*(u+d)/(u-d);
        for(int i=0;i<16;i++)if(!std::isfinite(m[i]))view.valid=false;
    }
    if(native)view.data.flags=CHEEKY_HOST_AFW_NATIVE_STEREO;
    // Native and AER select the history slot by phase, even when the two
    // physical eyes are swapped. The companion indexes projection[] by eye.
    AcquireSRWLockExclusive(&afwViewLock); if(!native)afwView=view; else if(phase>=0 && phase<2)nativeView[phase]=view; ReleaseSRWLockExclusive(&afwViewLock);
}
struct AfwEvaluationScope {
    uint64_t token=0;
    cheeky_center::Follow follow;
    // nativeEye 0 / 1: a native stereo evaluation of that eye (the projection noted for the eye within 250 ms; no frame / phase match - the projection
    // is the eye's own and both eyes are evaluated in one tick). -1: AFW, as before.
    AfwEvaluationScope(void *cmd,void *handle,void *params,int phase,uint32_t frame,uint32_t epoch,uint32_t width,uint32_t height,bool enabled,int nativeEye=-1,cheeky_center::View model={},unsigned gridInput=0) {
        const bool native=nativeEye==0 || nativeEye==1;
        if((!enabled && !native) || !ready.load(std::memory_order_acquire) || !beginHostAfw || !endHostAfw)return;
        AfwView view; AcquireSRWLockShared(&afwViewLock); view=native && !enabled ? nativeView[nativeEye] : afwView; ReleaseSRWLockShared(&afwViewLock);
        const uint64_t now=GetTickCount64();
        if(native && !enabled) { if(!view.valid || view.phase!=nativeEye || view.data.eye>=2 || now<view.noted || now-view.noted>250) { nNativeNoView.fetch_add(1,std::memory_order_relaxed); return; } }
        else
        if(!view.valid || view.phase!=phase || view.data.frame!=frame || view.data.epoch!=epoch || now<view.noted || now-view.noted>250)return;
        view.data.command=cmd; view.data.handle=handle; view.data.parameters=params; view.data.width=width; view.data.height=height;
        bool packed=false;
        // Only the exact matched AFW packet may request native-source
        // packing. Never substitute the 250 ms native-eye cache for AFW.
        const auto at=afwPerViewAt.load(std::memory_order_relaxed);
        const bool plainAfw=enabled && !native && at && now>=at && now-at<=15000;
        const int center=cheeky_center::current.load(std::memory_order_relaxed);
        const bool request=cfg.foveated && cfg.autoCenterMotion && model.pack(center) &&
                           (plainAfw || (native && !enabled));
        if (plainAfw && cfg.foveated && gridInput) {
            afw_crop_grid::Fit fit;
            const float pct=afw_crop_grid::proportion.load(std::memory_order_relaxed);
            if (afw_crop_grid::align(view.data,gridInput,pct,fit)) {
                static std::atomic<bool> noted{false};
                if (!noted.exchange(true))logf("ADDONS: AFW matched fixed center crop %u -> %u at %.3f. Stereo grid %.4f -> %.4f px, left %+d right %+d",
                    gridInput,width,pct,fit.before,fit.after,fit.x[0],fit.x[1]);
            }
        }
        token=cheeky_motion::begin(beginHostAfw,view.data,request,packed,plainAfw);
        if(token && cfg.foveated)follow.apply(center,model,params);
        if(request && token){
            static std::atomic<bool> noted{false};
            if(!noted.exchange(true))logf("ADDONS: Cheeky center-motion request: %s",packed?"accepted; see private SR creates for actual packing":"legacy companion, projection only");
        }
        if(native && !enabled)(token ? nNativeBegun : nNativeRefused).fetch_add(1,std::memory_order_relaxed);
    }
    ~AfwEvaluationScope() { if(token){follow.restore();endHostAfw(token);} }
};
static void start(const wchar_t *dir) {
    cheeky_center::current=cheeky_center::unknown;
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", dir); cfg.read(ini);
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (wchar_t *p = wcsrchr(exe, L'\\')) *p = 0;
    wchar_t host[MAX_PATH]; swprintf(host, MAX_PATH, L"%ls\\CheekyFoveatedDLSS\\CheekyFoveatedDLSSHost.dll", exe);
    cheeky = GetModuleHandleW(L"CheekyFoveatedDLSSHost.dll");
    struct BootSpan {
        ULONGLONG start; const char* path;
        ~BootSpan(){logf("ADDONS: startup %llu ms (%s)",(unsigned long long)(GetTickCount64()-start),path);}
    } span{GetTickCount64(),cheeky?"external Cheeky host":g_cfg.xr==4 && !g_playFlat?"direct VR adapter":"flat host"};
    if(g_cfg.xr==4 && !g_playFlat && !cheeky) {
        // Starting the runtime immediately intercepts NGX and Streamline,
        // using its own saved Enabled value. The first Present is too late
        // to switch it off if the device fails while building frame one.
        if(!cfg.foveated){
            logf("ADDONS: foveated_dlss=0, skipping Cheeky runtime startup");
            return;
        }
        wchar_t directory[MAX_PATH],path[MAX_PATH];
        swprintf(directory,MAX_PATH,L"%ls\\CheekyFoveatedDLSS",exe);
        swprintf(path,MAX_PATH,L"%ls\\CheekyFoveatedDLSSRuntime.dll",directory);
        if(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES){logf("ADDONS: Cheeky not installed; foveated_dlss=%d unavailable",cfg.foveated);return;}
        HMODULE runtime=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(runtime && runtimeAdapter.start(runtime,directory)) {
            command=[](const char* text){return runtimeAdapter.send(text);};
            snapshot=[](char* out,uint32_t bytes){return runtimeAdapter.state(out,bytes);};
            logf("ADDONS: Cheeky runtime adapter attached; waiting for the real game D3D12 device/queue (no standalone graphics probes or F8 overlay)");
        } else logf("ADDONS: Cheeky runtime API unavailable or already owned; no second host started, settings not applied");
    } else {
        // Preserve an externally loaded host's ownership and ordinary flat play.
        if(!cheeky && GetFileAttributesW(host)!=INVALID_FILE_ATTRIBUTES)
            cheeky=LoadLibraryExW(host,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!cheeky){logf("ADDONS: Cheeky not installed; foveated_dlss=%d unavailable",cfg.foveated);return;}
        auto start=(bool (*)(uint32_t))GetProcAddress(cheeky,"CheekyHost_Start");
        command=(bool (*)(const char*))GetProcAddress(cheeky,"CheekyHost_Command");
        snapshot=(bool (*)(char*,uint32_t))GetProcAddress(cheeky,"CheekyHost_Snapshot");
        if(!start || !command || !snapshot || !start(1)){command=nullptr;logf("ADDONS: Cheeky host API unavailable; settings not applied");}
    }
    if(HMODULE runtime=GetModuleHandleW(L"CheekyFoveatedDLSSRuntime.dll")) {
        beginHostAfw=(CheekyBeginHostAfwV1)GetProcAddress(runtime,"CheekyRuntime_BeginHostAfwV1");
        endHostAfw=(CheekyEndHostAfwV1)GetProcAddress(runtime,"CheekyRuntime_EndHostAfwV1");
    }
    logf("ADDONS: exact-evaluation AFW projection extension %s",beginHostAfw && endHostAfw ? "available" : "not installed");
    // The first private feature can precede the periodic status poll.
    if(command && snapshot && cfg.foveated) {
        char state[32768]{};
        const bool ok=snapshot(state,sizeof state);
        cheeky_center::current=cheeky_center::setting(ok?state:nullptr);
        afw_crop_grid::proportion=afw_crop_grid::parse(ok?state:nullptr);
    }
    ready.store(command != nullptr, std::memory_order_release);
}
static void graphicsFrame(void* device,void* queue) {
    if(ready.load(std::memory_order_acquire))runtimeAdapter.frame(device,queue);
}
// Only the status file is deferred. The companion snapshot and exact-view
// motion decision remain on the calling thread at their original cadence.
// One waiting snapshot, replaced by newer counters if the worker is delayed.
static std::atomic<char*> pendingStatus{nullptr};
static SRWLOCK statusWriter=SRWLOCK_INIT;
static void writeStatus(const char* direct=nullptr) {
    if(!direct && !pendingStatus.load(std::memory_order_acquire))return;
    AcquireSRWLockExclusive(&statusWriter);
    char* queued=pendingStatus.exchange(nullptr,std::memory_order_acq_rel);
    // A direct status after an AFW exit supersedes a still-queued one.
    if(const char* state=direct?direct:queued) {
        wchar_t path[MAX_PATH]; swprintf(path, MAX_PATH, L"%ls\\cheeky-status.json", g_dir);
        if(FILE *f=_wfopen(path,L"wb")){fwrite(state,1,strlen(state),f);fclose(f);}
    }
    ReleaseSRWLockExclusive(&statusWriter);
    free(queued);
}
static void publishStatus(const char* state,bool defer) {
    if(defer) {
        const auto size=strlen(state)+1;
        if(char* copy=static_cast<char*>(malloc(size))) {
            memcpy(copy,state,size);
            free(pendingStatus.exchange(copy,std::memory_order_acq_rel));
            return;
        }
    }
    writeStatus(state);
}
static std::atomic<bool> statusBusy{false};
static void CALLBACK statusCallback(PTP_CALLBACK_INSTANCE instance,void* module) {
    FreeLibraryWhenCallbackReturns(instance,static_cast<HMODULE>(module));
    writeStatus();
    statusBusy.store(false,std::memory_order_release);
}
// Already on the mod worker. Avoid making its normal input poll wait for
// storage. An unavailable thread pool falls back to this worker, never Present.
static void pollStatus() {
    if(!pendingStatus.load(std::memory_order_acquire) || statusBusy.exchange(true,std::memory_order_acq_rel))return;
    HMODULE module=nullptr;
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&statusCallback),&module) &&
       TrySubmitThreadpoolCallback(statusCallback,module,nullptr))return;
    if(module)FreeLibrary(module);
    writeStatus();
    statusBusy.store(false,std::memory_order_release);
}

static void tick(bool (*afwActive)()=nullptr) {
    if (!ready.load(std::memory_order_acquire)) return;
    // The initial acknowledgement normally predates the first NGX call. Keep
    // the diagnostic snapshot current so zero startup counters do not hide a
    // later interception/AFW mismatch. Never resend an acknowledged setting.
    const uint64_t now = GetTickCount64(); if (now - attemptAt < (acknowledged ? 10000u : 1000u)) return; attemptAt = now;
    if (!sent) {
        char message[200]; snprintf(message, sizeof message, "1\n190022201\nset\nEnabled=%s\nFgEnabled=false%s", cfg.foveated ? "true" : "false",
            cfg.border < 0 ? "" : cfg.border ? "\nAlignmentBorder=true" : "\nAlignmentBorder=false");
        sent = command(message);
        // A saved disabled companion becomes active synchronously on Set.
        // Refresh that case now, before its first private SR evaluation.
        if(sent && cfg.foveated && cheeky_center::current==cheeky_center::disabled) {
            char state[32768]{};
            if(snapshot(state,sizeof state)) {
                cheeky_center::current=cheeky_center::setting(state);
                afw_crop_grid::proportion=afw_crop_grid::parse(state);
            }
        }
        logf("ADDONS: Cheeky foveated DLSS %s (all render modes), its separate FG off%s: request %s", cfg.foveated ? "on" : "off",
            cfg.border < 0 ? ", red alignment border as Cheeky has it (foveated_dlss_border -1)" : cfg.border ? ", red alignment border ON (foveated_dlss_border 1)" : ", red alignment border off (foveated_dlss_border 0)",
            sent ? "accepted" : "not ready");
    } else {
        char state[32768] = {};
        const bool ok=snapshot(state, sizeof state);
        afw_crop_grid::proportion=afw_crop_grid::parse(ok?state:nullptr);
        afwPerViewAt.store(ok && cheeky_motion::perViewAfw(state) ? now : 0,std::memory_order_relaxed);
        if (ok) {
            cheeky_center::current=cheeky_center::setting(state);
            // Record the actual snapshot for diagnosis; acceptance alone is not evidence of DLSS interception.
            publishStatus(state,acknowledged && afwActive && afwActive());
            const char *applied = strstr(state, "\"applied_request\"");
            if (!acknowledged && applied && (applied = strchr(applied, ':')) && strtoull(applied + 1, nullptr, 10) == 190022201) {
                acknowledged = true;
                // What Cheeky actually runs with (its snapshot's settings), so a border / box test can be read from gotvr.log alone.
                auto val = [&](const char *key, char *out, size_t n) { out[0] = 0; char pat[64]; snprintf(pat, sizeof pat, "\"%s\":", key); const char *p = strstr(state, pat); if (!p) return;
                    p += strlen(pat); size_t i = 0; while (*p && *p != ',' && *p != '}' && i + 1 < n) out[i++] = *p++; out[i] = 0; };
                char cp[16]; val("CenterPreset", cp, sizeof cp);
                logf("ADDONS: Cheeky CenterPreset %s (0 follows the overall DLSS hint)",cp[0]?cp:"unknown");
                char en[16], ab[16], w[24], h[24], ps[24]; val("Enabled", en, sizeof en); val("AlignmentBorder", ab, sizeof ab); val("Width", w, sizeof w); val("Height", h, sizeof h); val("PeripheralDlaaScale", ps, sizeof ps);
                logf("ADDONS: Cheeky settings applied; interception details in cheeky-status.json | Cheeky runs with: Enabled %s, red alignment border %s, sharp box %s x %s of the image, edge resolution %s",
                    en[0] ? en : "?", ab[0] ? ab : "?", w[0] ? w : "?", h[0] ? h : "?", ps[0] ? ps : "?");
            }
            const uint64_t nb = nNativeBegun.exchange(0), nr = nNativeRefused.exchange(0), nv = nNativeNoView.exchange(0);
            if (nb | nr | nv) logf("ADDONS/10s: native stereo / alternate-eye fovea placement - evaluations given their eye and projection %llu, refused by the companion (a runtime older than afw2: nothing changes) %llu, no projection noted for the eye %llu",
                (unsigned long long)nb, (unsigned long long)nr, (unsigned long long)nv);
        }
    }
}
}
