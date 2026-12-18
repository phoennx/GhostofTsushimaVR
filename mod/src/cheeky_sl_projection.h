// Included inside dlss. Streamline's outer command may be a proxy. Cheeky's
// exact-evaluation ABI needs the native command, handle and parameter object.
#pragma once
namespace sl_fovea {
static FnNgxEval original;
static std::atomic<bool> installed{false};

// Stable x64 Streamline v1 prefixes (sl_core_types.h). Optional tail fields
// and the original inputs are never written.
struct Header { const void *next; u8 type[16]; size_t version; };
struct Resource { Header header; u8 kind; void *native; };
struct Tag { Header header; const Resource *resource; u32 kind, lifetime, top, left, width, height; };
static_assert(offsetof(Resource,native)==40 && offsetof(Tag,kind)==40 && sizeof(Tag)==64,"Streamline resource tag ABI");
static constexpr u8 tagType[16]={0xad,0x5a,0x6a,0x4c,0x45,0xb4,0x6c,0x49,0x87,0xff,0x1a,0xf3,0x84,0x5b,0xe6,0x53};
static constexpr u8 resourceType[16]={0xcf,0x70,0x9d,0x3a,0x18,0x24,0x72,0x4b,0x83,0x91,0x13,0xf8,0x72,0x1c,0x72,0x61};
static bool bridgeAvailable() {
    return render_addons::ready.load(std::memory_order_acquire) && render_addons::cfg.foveated &&
           (g_cheekyNative || g_afw.load()) && render_addons::beginHostAfw && render_addons::endHostAfw;
}
// Streamline can drive DLSS without Cheeky. This shares the same native
// evaluation boundary, never a second hook or an engine-owned buffer swap.
static std::atomic<u64> motionCalls[2]{}, motionSwaps[2]{};
static std::atomic<int> frameDeltaOn{1};
struct HeroBiasTok { bool set=false; ID3D12Resource *was=nullptr; };
using FnHeroBiasBefore = HeroBiasTok (*)(void *, void *, int, bool, bool);
using FnHeroBiasAfter = void (*)(void *, const HeroBiasTok &, bool);
static FnHeroBiasBefore heroBiasBefore = nullptr;
static FnHeroBiasAfter heroBiasAfter = nullptr;
static bool aerEnabled() {
    return g_cfg.xr==4 && !g_playFlat && !g_zSF && !g_afw.load() && mode.load()==1 &&
           mvfix::enabled.load() && mvfix::aerFix.load();
}
static bool aerActive() {
    return aerEnabled() && g_zPhase.load()<0 && !g_flatRender.load() && streamlineHistory();
}
static bool afwGuidesEnabled() {
    return g_cfg.xr==4 && !g_playFlat && !g_zSF && g_afw.load() && mode.load()!=0 &&
           (trans::enabled.load() || (mode.load()==1 && mvApplyOk() &&
                                     mvfix::enabled.load() && mvfix::moveBit.load()));
}
static bool afwGuidesActive() {
    return afwGuidesEnabled() && g_zPhase.load()<0 && !g_flatRender.load() && streamlineHistory();
}
static bool nativeStereo() {
    return g_cheekyNative && g_cfg.xr==4 && !g_playFlat && !g_flatRender.load() && !g_afw.load() && mode.load()!=0;
}
// Streamline owns the NGX handles. Match its evaluation to the same AFW
// packet used by the direct NGX path. Phase selects history, whereas the
// physical eye in the saved projection can differ when eye swap is enabled.
static bool afwPacket(int phase) {
    return g_afw.load() && g_cfg.xr==4 && !g_playFlat && !g_flatRender.load() && mode.load()!=0 &&
        GetCurrentThreadId()==t_tick.load() && g_cur.valid && g_cur.afwRender && !g_cur.flat &&
        (phase==0 || phase==1) && g_cur.phase==phase && g_cur.epoch==g_renderEpoch.load() &&
        g_cur.frame==frameCtr();
}
static void *taggedOutput(const void **inputs,u32 count,u32 width,u32 height) {
    if(!inputs || !count || count>=32)return nullptr;
    u32 viewports=0;
    void *output=nullptr;
    for(u32 i=0;i<count;++i) {
        const auto *header=static_cast<const Header *>(inputs[i]);
        if(!header || !readable(header,sizeof(Header)))continue;
        if(!memcmp(header->type,kVpGuid,16)){++viewports;continue;}
        if(memcmp(header->type,tagType,16) || header->version<1)continue;
        const auto *tag=static_cast<const Tag *>(inputs[i]);
        if(!readable(tag,sizeof(Tag)))return nullptr;
        if(tag->kind!=4)continue; // kBufferTypeScalingOutputColor
        const Resource *res=tag->resource;
        if(output || !res || !readable(res,sizeof(Resource)) || memcmp(res->header.type,resourceType,16) ||
           !res->header.version || res->kind!=0 || !res->native)return nullptr;
        // An unset extent denotes the full resource. Split-screen subrects
        // have a different coordinate system from GoTVR's full-eye projection.
        if(tag->top || tag->left || ((tag->width || tag->height) && (tag->width!=width || tag->height!=height)))return nullptr;
        output=res->native;
    }
    return viewports==1 ? output : nullptr;
}
struct Evaluation;
static thread_local Evaluation *current=nullptr;
struct Evaluation {
    Evaluation *previous;
    int eye;
    u32 epoch, width=0, height=0;
    bool warped=false, projection=false, motion=false;
    u32 sourceFrame=0,sourceEpoch=0;
    void *output=nullptr;
    Evaluation(int nextEye,u32 generation,const void *frame,void *cmd,const void **inputs,u32 count)
        : previous(current), eye(nextEye), epoch(generation) {
        current=this; // A nested evaluation, including an unrelated feature, masks its parent.
        if(previous || eye<0 || eye>1 || !frame || !cmd || !installed.load(std::memory_order_acquire) ||
           !optsSecond.load() || slEpoch.load()!=epoch)return;
        projection=bridgeAvailable() && (nativeStereo() || afwPacket(eye));
        const bool guides=epoch && afwPacket(eye) && afwGuidesActive();
        motion=guides || (epoch && aerActive());
        if(!projection && !motion)return;
        warped=guides || (projection && !nativeStereo());
        if(warped || motion) {
            sourceFrame=warped ? g_cur.frame : frameCtr();
            sourceEpoch=warped ? g_cur.epoch : g_renderEpoch.load();
        }
        const u64 key=slOptionsKey.load();
        if(!key)return;
        width=u32(key>>16)&0xffffu; height=u32(key)&0xffffu;
        output=taggedOutput(inputs,count,width,height);
    }
    ~Evaluation(){current=previous;}
    Evaluation(const Evaluation &)=delete;
    Evaluation &operator=(const Evaluation &)=delete;
};
static bool matchesOutput(void *params,void *tagged) {
    if(!params || !readable(params,sizeof(void *)))return false;
    void **vt=*static_cast<void ***>(params);
    if(!vt || !readable(vt,10*sizeof(void *)) || !vt[8])return false;
    // NVIDIA's D3D12 Streamline plugin sets Output with the void* overload.
    using Get=unsigned (*)(void *,const char *,void **);
    void *output=nullptr;
    return reinterpret_cast<Get>(vt[8])(params,"Output",&output)==1u && output==tagged;
}
struct FrameDelta {
    void *params=nullptr;
    float was=0.f;
    bool fixed=false;
    FrameDelta(bool active,void *p,int eye) {
        if(!active || !frameDeltaOn.load(std::memory_order_relaxed) || !p || (eye!=0 && eye!=1) ||
           g_zPhase.load()>=0 || g_flatRender.load() || !readable(p,sizeof(void*)))return;
        void **vt=*static_cast<void***>(p);
        if(!vt || !readable(vt,15*sizeof(void*)) || !vt[6] || !vt[14])return;
        using GetF=int(*)(void*,const char*,float*);
        using SetF=void(*)(void*,const char*,float);
        float ft=0.f;
        if(((GetF)vt[14])(p,"FrameTimeDeltaInMsec",&ft)!=1)return;
        LARGE_INTEGER qn{},qf{};
        if(!QueryPerformanceFrequency(&qf) || qf.QuadPart<=0 || !QueryPerformanceCounter(&qn))return;
        const double nowMs=(double)qn.QuadPart*1000.0/(double)qf.QuadPart;
        static double lastEvMs[2]={0.0,0.0};
        const double dms=lastEvMs[eye]>0.0 ? nowMs-lastEvMs[eye] : 0.0;
        lastEvMs[eye]=nowMs;
        if(dms>=2.0 && dms<=200.0) {
            params=p; was=ft; fixed=true;
            ((SetF)vt[6])(p,"FrameTimeDeltaInMsec",(float)dms);
        }
    }
    ~FrameDelta() {
        if(!fixed || !params)return;
        void **vt=*static_cast<void***>(params);
        using SetF=void(*)(void*,const char*,float);
        if(vt && vt[6])((SetF)vt[6])(params,"FrameTimeDeltaInMsec",was);
    }
    FrameDelta(const FrameDelta &)=delete;
    FrameDelta &operator=(const FrameDelta &)=delete;
};
struct Motion {
    void *params;
    ID3D12Resource *saved=nullptr;
    ID3D12Resource *biasSaved=nullptr;
    bool biasBound=false;
    HeroBiasTok heroTok{};
    explicit Motion(void *p) : params(p) {}
    Motion(Evaluation &s,void *cmd,void *p) : params(p) {
        if (!s.motion || !aerActive() || s.sourceFrame!=frameCtr() ||
            s.sourceEpoch!=g_renderEpoch.load() || g_camEye.load()!=s.eye) return;
        motionCalls[s.eye].fetch_add(1,std::memory_order_relaxed);
        saved=mvfix::before(cmd,params,s.eye,false,true,nullptr,0,0,s.epoch);
        if(saved) motionSwaps[s.eye].fetch_add(1,std::memory_order_relaxed);
    }
    ~Motion(){
        if(heroTok.set && heroBiasAfter)heroBiasAfter(params,heroTok,true);
        if(biasBound)mvfix::afterBias(params,biasSaved,true);
        if(saved)mvfix::after(params,saved,true);
    }
    Motion(const Motion &)=delete;
    Motion &operator=(const Motion &)=delete;
};
// Both low-bit fields belong to this exact velocity/depth capture, not
// any other DLSS call with a matching size. A private motion binding, if
// accepted, lives only across this exact original evaluation and is restored.
static void afwGuides(const Evaluation& s,void* cmd,void* params,Motion& motion) {
    if(!s.motion || !afwGuidesActive() || g_camEye.load()!=s.eye || !dep::scratch ||
       dep::captureRenderFrame.load(std::memory_order_relaxed)!=s.sourceFrame)return;
    auto **vt=*(void***)params;
    if(!vt || !readable(vt,13*sizeof(void*)) || !vt[8] || !vt[12] ||
       !mvfix::fullEvaluation(params,vt,dep::zRes.load(),dep::sw,dep::sh,true,true)) {
        static int refused=0;
        if(refused++<3)logf("AFW guides: different depth or input region at SL native evaluation, skipping");
        return;
    }
    using GetU=int(*)(void*,const char*,unsigned*);
    unsigned reset=0;
    const bool resetEval=((GetU)vt[12])(params,"Reset",&reset)==1 && reset;
    static int matched=0;
    if(matched++<2)logf("AFW guides: matched SL eye %d depth %ux%u, transparency %d movement %d",
        s.eye,dep::sw,dep::sh,trans::enabled.load(),(int)(mvApplyOk() && mvfix::enabled.load() && mvfix::moveBit.load()));
    if(trans::enabled.load()) {
        trans::onEvalParams(params);
        trans::fold((ID3D12GraphicsCommandList*)cmd,dep::scratch,dep::sw,dep::sh);
    }
    // A reset invalidates temporal vectors, not measured transparency.
    // fold() admits only a current-frame, same-cut, same-eye HDR pair.
    // No marker on this sequence also breaks the two-step history chain.
    if(resetEval)return;
    if(mode.load()==1 && mvApplyOk() && mvfix::enabled.load() && mvfix::moveBit.load())
        mvfix::markStreamline(cmd,params,s.eye,dep::scratch,dep::sw,dep::sh,dep::seq.load(),s.epoch,
                             &motion.saved,trans::coverSeq.load()==dep::seq.load(),
                             &motion.biasSaved,&motion.biasBound);
    if(heroBiasBefore)
        motion.heroTok=heroBiasBefore(cmd,params,s.eye,motion.saved!=nullptr,true);
}
static u32 evaluate(void *cmd,void *handle,void *params,void *callback) {
    Evaluation *scope=current;
    if(scope && scope->output && cmd && handle && optsSecond.load() && slEpoch.load()==scope->epoch &&
       matchesOutput(params,scope->output)) {
        scope->output=nullptr; // Exactly one native evaluation for this tagged output.
        if (scope->warped) {
            if(!afwPacket(scope->eye) || g_cur.frame!=scope->sourceFrame || g_cur.epoch!=scope->sourceEpoch)
                return original(cmd,handle,params,callback);
            Motion restore(params);
            const u32 sequence=dep::seq.load();
            afwGuides(*scope,cmd,params,restore);
            FrameDelta delta(scope->motion && afwGuidesActive(),params,scope->eye);
            auto run=[&]() {
                if(!scope->projection)return original(cmd,handle,params,callback);
                render_addons::AfwEvaluationScope afw(cmd,handle,params,scope->eye,scope->sourceFrame,scope->sourceEpoch,
                                                      scope->width,scope->height,true,-1,
                                                      render_addons::cfg.foveated && render_addons::cfg.autoCenterMotion && slCenterK.load());
                return original(cmd,handle,params,callback);
            };
            const u32 result=run();
            if(scope->motion)mvfix::afwEvaluated(sequence,scope->epoch,scope->eye,
                result==1 && dep::seq.load()==sequence && dep::captureRenderFrame.load()==scope->sourceFrame &&
                mvfix::moveSeq.load()==sequence && afwPacket(scope->eye));
            if(scope->motion && result!=1 && dep::captureRenderFrame.load()==scope->sourceFrame) {
                trans::invalidateCover();mvfix::moveSeq=UINT64_MAX;
            }
            return result;
        }
        Motion vectors(*scope,cmd,params);
        if(!scope->projection || !nativeStereo())return original(cmd,handle,params,callback);
        render_addons::AfwEvaluationScope native(cmd,handle,params,scope->eye,0,0,scope->width,scope->height,false,scope->eye,
            render_addons::cfg.foveated && render_addons::cfg.autoCenterMotion && slCenterK.load());
        return original(cmd,handle,params,callback);
    }
    return original(cmd,handle,params,callback);
}
static void install() {
    if(g_cfg.xr!=4 || g_playFlat || (!bridgeAvailable() && !aerEnabled() && !afwGuidesEnabled()))return;
    HMODULE common=nullptr, owner=nullptr;
    if(!GetModuleHandleExW(0,L"sl.common.dll",&common))return;
    void *target=reinterpret_cast<void *>(GetProcAddress(common,"NVSDK_NGX_D3D12_EvaluateFeature"));
    if(!target || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      reinterpret_cast<LPCWSTR>(target),&owner) || owner!=common) {
        FreeLibrary(common); return;
    }
    const MH_STATUS created=MH_CreateHook(target,reinterpret_cast<void *>(evaluate),reinterpret_cast<void **>(&original));
    const MH_STATUS enabled=created==MH_OK ? MH_EnableHook(target) : created;
    if(enabled==MH_OK)installed.store(true,std::memory_order_release); // retain the module while its hook exists
    else {
        if(created==MH_OK)MH_RemoveHook(target);
        FreeLibrary(common);
    }
    logf("ADDONS: Streamline native eye projection at sl.common NGX evaluate %s/%s",MH_StatusToString(created),MH_StatusToString(enabled));
}
} // namespace sl_fovea
