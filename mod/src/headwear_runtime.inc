// Included after fp. Native entry points are restricted to the SHA-checked game.
// AAD450 consumes the binding synchronously; 59F720, which retains it for skin
// workers, is deliberately NOT intercepted or given any private binding.
#include "headwear_clip.inc"
namespace headwear {
static SRWLOCK lock=SRWLOCK_INIT;
static headwear_pose::Saved latest;
static uint32_t latestRenderEpoch=0;
static headwear_runtime::Pose poses[2];
// The headset view, native head shadow, and hat shadow have independent
// histories. A later shadow gather can publish a different head transform
// and origin within a render, including when the native bindings match.
enum PalettePass { SceneHat, ShadowHead, ShadowHat, PalettePassCount };
static headwear_runtime::Palette palettes[PalettePassCount][8];
static headwear_runtime::BindMount mount;
static float offsetCm=0;
static headwear_runtime::HeadView view;
static void publishView(uintptr_t owner,uint64_t rig,uint32_t frame,uint32_t renderEpoch,
                        int phase,const float *head,const float *origin,const float *eyeOffset,int physicalEye=-2){
    if(!on.load(std::memory_order_relaxed))return;
    headwear_runtime::HeadView next{};
    if(owner&&headwear_pose::finitePose(head)&&origin&&eyeOffset){
        next.owner=owner;next.rig=rig;next.frame=headwear_runtime::sampleFrame(frame,phase);next.renderFrame=frame;
        next.renderEpoch=renderEpoch;next.eye=physicalEye==-2?(phase>=0?phase:-1):physicalEye;
        memcpy(next.head,head,64);memcpy(next.origin,origin,12);memcpy(next.eyeOffset,eyeOffset,12);next.ready=true;
        for(unsigned i=0;i<3;++i){next.head[12+i]-=origin[i];next.ready&=std::isfinite(origin[i])&&std::isfinite(eyeOffset[i]);}
    }
    AcquireSRWLockExclusive(&lock);
    // Animation is shared across native eyes, camera-relative coordinates are
    // not. The main camera may also republish its origin between passes. Keep
    // the placement from that exact camera publication; a consumed shadow draw
    // cannot freeze the subsequent colour view's origin. No new tracking read.
    view=next;
    ReleaseSRWLockExclusive(&lock);
}
using Bind=uintptr_t(*)(void*,void*,void*,void*,void*,void*,unsigned char,const float*);
using Descriptor=int(*)(void*);
static Bind originalBind=nullptr;
static Descriptor originalDescriptor=nullptr;
using DescriptorObserver=void(*)(void*,int,uintptr_t);
static std::atomic<DescriptorObserver> descriptorObserver{nullptr};
static thread_local headwear_runtime::Scope scope;
static thread_local bool binding=false;
struct GpuPair {
    uintptr_t owner=0,native[2]{};uint64_t epoch=0;uint32_t renderFrame=0,renderEpoch=0;
    bool ready=false,history=false,motionReady=false,created[2]{};int descriptor[2]{-1,-1};
    uintptr_t source[2]{};float world[2][16]{},origin[2][3]{},head[16]{},eyeOffset[3]{};
    alignas(16) u8 handle[2][0x20]{};
};
static GpuPair gpu[PalettePassCount][2];
static std::atomic<u64> drawn{0},unavailable{0};
static std::atomic<u64> motionFixed{0},motionMissed{0};
static std::atomic<u64> ownEyeHistory{0},firstViewFallback{0};
enum Reject {ViewUnavailable,NativeUnavailable,PoseUnavailable,BindUnavailable,SlotUnavailable,
             BuildUnavailable,HistoryUnavailable,HistoryStale,UploadUnavailable,DescriptorUnused,RejectCount};
static std::atomic<u64> acceptedEye[3]{},rejectedEye[3][RejectCount]{};
static const char *const rejectName[]={"view","native","pose","bind","slot","build","history","stale-history","upload","descriptor"};
static void report(){
    // Called by the existing ten-second summary. No captures, per-frame I/O,
    // GPU readbacks, extra tracking reads or native queries.
    const auto own=ownEyeHistory.exchange(0),first=firstViewFallback.exchange(0);
    if(own||first)logf("HATS HISTORY/10s: rendered own-eye %llu first-view fallback %llu",(unsigned long long)own,(unsigned long long)first);
    for(unsigned e=0;e<3;++e){
        const u64 accepted=acceptedEye[e].exchange(0);u64 r[RejectCount],total=accepted;
        for(unsigned k=0;k<RejectCount;++k){r[k]=rejectedEye[e][k].exchange(0);total+=r[k];}
        if(total)logf("HATS EYE/10s %d: accepted %llu; rejected view %llu native %llu pose %llu bind %llu slot %llu build %llu history %llu stale %llu upload %llu descriptor %llu",
            int(e)-1,(unsigned long long)accepted,(unsigned long long)r[0],(unsigned long long)r[1],(unsigned long long)r[2],
            (unsigned long long)r[3],(unsigned long long)r[4],(unsigned long long)r[5],(unsigned long long)r[6],
            (unsigned long long)r[7],(unsigned long long)r[8],(unsigned long long)r[9]);
    }
}

static void before(uintptr_t owner,float *pose,unsigned count,unsigned neck,unsigned head,const uint16_t *indices,
                   unsigned n,bool copied,uint64_t epoch,uint32_t frame,uint32_t renderEpoch){
    if(!on.load(std::memory_order_relaxed)||count>headwear_pose::capacity||neck>=count)return;
    AcquireSRWLockExclusive(&lock);
    if(latestRenderEpoch!=renderEpoch){latest.reset();latestRenderEpoch=renderEpoch;}
    auto *p=&poses[0];
    if(p->buffer!=(uintptr_t)pose&&poses[1].buffer==(uintptr_t)pose)p=&poses[1];
    else if(p->buffer!=(uintptr_t)pose&&p->ready)p=&poses[1];
    p->ready=false;p->owner=owner;p->buffer=(uintptr_t)pose;p->epoch=epoch;
    // Freshness belongs to simulation samples; completion still belongs to
    // this exact animation callback. Do not normalize using a later eye phase.
    p->frame=headwear_runtime::sampleFrame(frame,g_zPhase.load());p->renderFrame=frame;
    p->renderEpoch=renderEpoch;p->count=count;
    uint16_t selected[headwear_pose::capacity];unsigned used=0;
    for(unsigned i=0;i<n&&i<headwear_pose::capacity;++i)
        if(indices[i]<count&&indices[i]!=neck)selected[used++]=indices[i];
    if(latest.capture(owner,epoch,pose,count,neck,selected,used,copied,head))p->head=latest;
    else p->head.reset();
    ReleaseSRWLockExclusive(&lock);
}
static void after(uintptr_t owner,const float *pose,uint64_t epoch,uint32_t frame){
    if(!on.load(std::memory_order_relaxed))return;
    AcquireSRWLockExclusive(&lock);
    for(auto &p:poses)if(p.owner==owner&&p.buffer==(uintptr_t)pose&&p.epoch==epoch&&p.renderFrame==frame&&p.head.have){
        memcpy(p.final,pose,p.count*64);p.ready=true;break;
    }
    ReleaseSRWLockExclusive(&lock);
}
static void retire(GpuPair &p){
    for(unsigned i=0;i<2;++i)if(p.created[i])
        ((void(*)(void*))(g_base+GV_RVA(0x7e1f30)))(p.handle[i]);
    p={};
}
static bool create(GpuPair &p,unsigned eye,const headwear_runtime::Palette &v){
    // Follow native 9D947C..9D950E: copy into the frame allocator, create a
    // transient structured buffer, obtain its descriptor, retire via the engine.
    // flags=12 selects 7E2D00's transient 0x100 handle flag; 7E1FF0 uses
    // 505350's frame descriptor allocation, not a persistent cached slot.
    // Neither allocation may follow the CPU palette's shared stereo lifetime.
    void *data=((void*(*)(unsigned,unsigned))(g_base+GV_RVA(0x4da5f0)))(v.count*48,16);
    if(!data)return false;memcpy(data,v.rows,v.count*48);
    ((void*(*)(void*,unsigned))(g_base+GV_RVA(0x7e1e80)))(p.handle[eye],8);p.created[eye]=true;
    ((void(*)(void*,const void*,unsigned,unsigned,unsigned))(g_base+GV_RVA(0x7e2750)))(p.handle[eye],data,48,v.count,12);
    if(!*(void**)p.handle[eye])return false;
    p.descriptor[eye]=originalDescriptor(p.handle[eye]);return p.descriptor[eye]>=0;
}
static int descriptor(void *handle){
    const uintptr_t caller=(uintptr_t)__builtin_return_address(0)-(uintptr_t)g_base;
    // Avoid touching per-thread substitution state for unrelated descriptors.
    auto observe=descriptorObserver.load(std::memory_order_acquire);
    if(!observe && !headwear_runtime::Scope::paletteCaller(caller)) return originalDescriptor(handle);
    const int replacement=scope.select((uintptr_t)handle,caller);
    const int value=replacement>=0?replacement:originalDescriptor(handle);
    if(observe)observe(handle,value,caller);
    return value;
}
static uintptr_t bind(void *ctx,void *renderer,void *bindingPtr,void *extra,void *partPtr,
                      void *meshPtr,unsigned char moving,const float *origin){
    headwear_motion::Guard motionGuard;
    const auto priorBound=headwear_clip::bound;headwear_clip::bound={};
    const auto priorScope=scope;scope={};
    // A nested binder must not inherit the outer hat's descriptor replacements.
#ifdef GOTVR_GAME_MODULE
    if(!binding){
        if(part_view::bound.block)part_view::bound.block=nullptr;
        const auto i=part_view::interested(bindingPtr,partPtr,meshPtr,extra,moving!=0);
        if(i!=part_view::invalid){
            binding=true;
            headwear_motion::capture.armed=true;
            const auto result=originalBind(ctx,renderer,bindingPtr,extra,partPtr,meshPtr,moving,origin);
            part_view::finish(i,ctx,renderer,bindingPtr,extra,partPtr,meshPtr);
            scope=priorScope;binding=false;
            return result;
        }
    }
#endif
    if(binding||!on.load(std::memory_order_relaxed)||g_playFlat||g_cfg.xr!=4){
        const auto result=originalBind(ctx,renderer,bindingPtr,extra,partPtr,meshPtr,moving,origin);
        if(binding)headwear_clip::bound=priorBound;
        scope=priorScope;return result;
    }
    const auto b=(const u8*)bindingPtr,part=(const u8*)partPtr,mesh=(const u8*)meshPtr;
    const auto hero=fp::heroPtr();fp::HidePub hidden{};
    if(!hero||!fp::hideSnapshot(hidden)||hidden.node!=hero||
       !headwear_clip::hasFirstPersonSample(frameCtr(),g_zPhase.load(),fp::hideFrame.load())||!b||!part||!mesh||
       !readable(b,0x80)||!readable(part,8)||!readable(mesh+0x50,8)||
       *(const u8*const*)part!=mesh||
       *(const u8*const*)(b+0x68)!=hero||
       (*(const u8*const*)(b+0x20)!=hero+0x500&&*(const u8*const*)(b+0x20)!=hero+0x518)){
        const auto result=originalBind(ctx,renderer,bindingPtr,extra,partPtr,meshPtr,moving,origin);
        scope=priorScope;return result;
    }
    const bool hat=headwear_ids::contains(*(const u64*)(mesh+0x50));
    const bool shadowHead=!hat&&headwear_ids::shadowContains(*(const u64*)(mesh+0x50))&&headwear_clip::shadowDepth((const u8*)ctx);
    if(!hat&&!shadowHead){
        const auto result=originalBind(ctx,renderer,bindingPtr,extra,partPtr,meshPtr,moving,origin);
        scope=priorScope;return result;
    }
    // Static/pre-skinned draws do not consume AAD536. Do not pretend a palette
    // substitution covers them, and do not change their vertex-stream contract.
    if(!moving||(extra&&(!readable(extra,1)||(*(const u8*)extra&2)))){
        const auto result=originalBind(ctx,renderer,bindingPtr,extra,partPtr,meshPtr,moving,origin);
        scope=priorScope;return result;
    }
    binding=true;AcquireSRWLockExclusive(&lock);
    const int phase=g_zPhase.load();
    const u32 renderFrame=frameCtr(),frame=headwear_runtime::sampleFrame(renderFrame,phase),renderEpoch=g_renderEpoch.load();
    const u64 epoch=fp::rigEpoch.load();
    const u8 *native[2]={*(const u8*const*)(b+8),*(const u8*const*)(b+16)};
    const auto render=(const u8*)renderer;
    const bool rendererKnown=render&&readable(render+0x21,1);
    const bool previousKnown=native[1]&&readable(native[1],sizeof(uintptr_t));
    const bool history=headwear_runtime::historyRequired(moving!=0,rendererKnown,
        rendererKnown?render[0x21]:0,previousKnown,previousKnown?*(const uintptr_t*)native[1]:0);
    const bool passKnown=render&&readable(render+0x1c0,4);
    const bool previousRequired=headwear_runtime::previousPaletteRequired(history,passKnown,
        passKnown?*(const unsigned*)(render+0x1c0):0,b[0x38]);
    const auto link=*(const u8*const*)(b+0x20);
    const auto pose=*(const float*const*)(link+8);
    const unsigned count=*(const unsigned*)(link+16);
    headwear_runtime::Palette *current=nullptr,*previous=nullptr;
    const PalettePass palettePass=shadowHead?ShadowHead:
        headwear_clip::shadowDepth((const u8*)ctx)?ShadowHat:SceneHat;
    auto &bank=palettes[palettePass];
    GpuPair *pair=&gpu[palettePass][link==hero+0x518?1:0];
    const float placementOffset=shadowHead?0:offsetCm;
    if(hat&&history)for(auto &p:bank)
        if(headwear_runtime::hatPrevious(p,(uintptr_t)hero,epoch,renderEpoch,frame,view.eye,count,
                                        placementOffset,g_cfg.unitsPerM)&&(!previous||uint32_t(frame-p.frame)<uint32_t(frame-previous->frame)))previous=&p;
    // Rigid hat history belongs to rendered views, not native animation
    // identities. A newly visible hat has no preceding geometry; current is
    // the explicit first-sample fallback. Shadow head restoration stays native.
    const bool required=shadowHead&&previousRequired;
    Reject rejection=ViewUnavailable;
    bool valid=count>0&&count<=headwear_pose::capacity&&view.matches((uintptr_t)hero,epoch,renderEpoch,frame)&&view.renderFrame==renderFrame;
    if(valid)rejection=NativeUnavailable;
    valid=valid&&native[0]&&readable(native[0],0x50);
    if(history)valid=valid&&native[1]&&readable(native[1],0x50);
    const auto selectScope=[&]{
        scope={(uintptr_t)*(void*const*)(native[0]+8),
            history?(uintptr_t)*(void*const*)(native[1]+8):0,pair->descriptor[0],
            history&&pair->history?pair->descriptor[1]:-1,hat&&history};
    };
    // The second eye shares an animation sample, but runs native FrameBegin /
    // frame-tail allocation again. Re-upload BOTH palettes for that render;
    // caching their transient GPU data by sampleFrame reuses left-eye storage.
    if(valid&&pair->ready&&pair->owner==(uintptr_t)hero&&pair->epoch==epoch&&pair->renderFrame==renderFrame&&
       !memcmp(pair->head,view.head,64)&&!memcmp(pair->origin[0],view.origin,12)&&!memcmp(pair->eyeOffset,view.eyeOffset,12)&&
       pair->renderEpoch==renderEpoch&&(!required||pair->history)&&(!hat||!history||pair->motionReady)&&pair->native[0]==(uintptr_t)native[0]&&
       pair->source[0]==*(uintptr_t*)native[0]&&!memcmp(pair->world[0],native[0]+0x10,64)&&
       (!required||(pair->native[1]==(uintptr_t)native[1]&&pair->source[1]==*(uintptr_t*)native[1]&&
                   !memcmp(pair->world[1],native[1]+0x10,64)))){
        selectScope();
    }else if(valid){
        retire(*pair);
        rejection=PoseUnavailable;
        for(auto &p:bank)if(p.matches((uintptr_t)hero,epoch,renderEpoch,(uintptr_t)native[0],
            *(uintptr_t*)native[0],count,placementOffset,g_cfg.unitsPerM,shadowHead)&&p.frame==frame&&p.eye==view.eye&&
            !memcmp(p.world,native[0]+0x10,64)&&!memcmp(p.head,view.head,64)&&
            !memcmp(p.origin,view.origin,12)&&!memcmp(p.eyeOffset,view.eyeOffset,12)){current=&p;break;}
        if(!current){
            headwear_runtime::Pose *prepared=nullptr;
            for(auto &p:poses)if(p.ready&&p.owner==(uintptr_t)hero&&p.epoch==epoch&&p.renderEpoch==renderEpoch&&
                p.buffer==(uintptr_t)pose&&p.count==count&&headwear_runtime::fresh(frame,p.frame)){prepared=&p;break;}
            const auto instance=*(const u8*const*)(hero+0x2f8);
            const auto templ=instance&&readable(instance+0x660,8)?*(const u8*const*)(instance+0x660):nullptr;
            const auto inv=templ&&readable(templ+0xa8,8)?*(const float*const*)(templ+0xa8):nullptr;
            if(prepared)rejection=BindUnavailable;
            if(prepared&&inv&&readable(inv,count*48)){
                rejection=SlotUnavailable;
                // Protect a real native previous identity for a later motion
                // pass. A null unused history pointer must not reserve empty slots.
                for(auto &p:bank)if(&p!=previous&&(hat||!native[1]||p.native!=(uintptr_t)native[1])){
                    if(p.native==(uintptr_t)native[0]&&p.eye==view.eye){current=&p;break;}
                    if(p.native==(uintptr_t)native[0]&&p.frame==frame)continue;
                    if(!current||!p.ready||p.frame<current->frame)current=&p;
                }
                if(current){
                    rejection=BuildUnavailable;
                    current->ready=false;current->consumed=false;const float zero[3]{};float eyeOffset[3],authoredLeft=0;
                    memcpy(eyeOffset,view.eyeOffset,sizeof eyeOffset);
                    // Body eyeLeft is a camera/body preference. Applying it
                    // to a head-mounted hat centres it over one eye (the
                    // default is -3 cm), not over the headset. Never edit that
                    // preference or the camera to compensate for this.
                    eyeOffset[1]=0;
                    const bool mountOk=mount.left(prepared->head,inv,(const float*)(native[0]+0x10),g_cfg.unitsPerM,authoredLeft);
                    eyeOffset[1]+=authoredLeft;
                    if(mountOk&&prepared->head.build((uintptr_t)hero,epoch,prepared->final,count,inv,
                        (const float*)(native[0]+0x10),zero,placementOffset*.01f,g_cfg.unitsPerM,current->rows,view.head,eyeOffset,shadowHead)){
                        current->owner=(uintptr_t)hero;current->epoch=epoch;current->frame=frame;current->renderEpoch=renderEpoch;
                        current->native=(uintptr_t)native[0];current->source=*(uintptr_t*)native[0];current->count=count;
                        current->eye=view.eye;current->offset=placementOffset;current->shadowHead=shadowHead;current->units=g_cfg.unitsPerM;memcpy(current->world,native[0]+0x10,64);
                        memcpy(current->head,view.head,64);memcpy(current->origin,view.origin,12);memcpy(current->eyeOffset,view.eyeOffset,12);current->ready=true;
                    }else current=nullptr;
                }
            }
        }
        if(required)for(auto &p:bank)if(p.matches((uintptr_t)hero,epoch,renderEpoch,(uintptr_t)native[1],
            *(uintptr_t*)native[1],count,placementOffset,g_cfg.unitsPerM,shadowHead)&&p.eye==view.eye&&!memcmp(p.world,native[1]+0x10,64)){previous=&p;break;}
        const bool usePrevious=hat?(history&&previous):required;
        if(current)rejection=required&&!previous?HistoryUnavailable:
            usePrevious&&!headwear_runtime::compatible(*current,*previous)?HistoryStale:UploadUnavailable;
        if(current&&(!required||previous)&&(!usePrevious||headwear_runtime::compatible(*current,*previous))&&
           create(*pair,0,*current)&&(!usePrevious||create(*pair,1,*previous))){
            pair->owner=(uintptr_t)hero;pair->epoch=epoch;pair->renderFrame=renderFrame;pair->renderEpoch=renderEpoch;
            pair->history=usePrevious;pair->motionReady=history;pair->ready=true;
            for(unsigned i=0;i<(usePrevious?2u:1u);++i){const auto *p=i?previous:current;pair->native[i]=p->native;pair->source[i]=p->source;memcpy(pair->world[i],p->world,64);}
            memcpy(pair->origin[0],current->origin,12);if(usePrevious)memcpy(pair->origin[1],previous->origin,12);
            memcpy(pair->head,view.head,64);memcpy(pair->eyeOffset,view.eyeOffset,12);
            selectScope();
        }else retire(*pair);
    }
    if(scope.currentDescriptor>=0)rejection=DescriptorUnused;
    headwear_motion::capture.armed=hat&&scope.currentDescriptor>=0&&history;
    const auto result=originalBind(ctx,renderer,bindingPtr,extra,partPtr,meshPtr,moving,origin);
    if(hat&&scope.currentRead){
        // Building CPU rows or allocating a buffer is not a rendered sample.
        // A failed/unused upload must not become next frame's hat history.
        if(!current)for(auto &p:bank)if(p.ready&&p.frame==frame&&p.eye==view.eye&&p.owner==(uintptr_t)hero&&
            p.epoch==epoch&&p.renderEpoch==renderEpoch&&p.native==(uintptr_t)native[0]&&p.source==*(uintptr_t*)native[0]&&
            !memcmp(p.head,view.head,64)&&!memcmp(p.origin,view.origin,12)){current=&p;break;}
        if(current)current->consumed=true;
    }
    if(headwear_motion::capture.armed&&scope.currentRead&&scope.previousRead){
        if(scope.previousRead==2)ownEyeHistory++;else firstViewFallback++;
        const auto mode=(const int*)(g_base+GV_RVA(0x14990d0));
        const bool nativeIdentity=!readable(mode,sizeof *mode)||*mode==1;
        if(headwear_motion::capture.finish(scope.currentRead,scope.previousRead,pair->origin[1],pair->origin[0],nativeIdentity))motionFixed++;
        else if(!nativeIdentity)motionMissed++;
    }
    const int physicalEye=view.ready&&view.owner==(uintptr_t)hero&&view.rig==epoch&&
        view.renderEpoch==renderEpoch&&view.renderFrame==renderFrame?view.eye:-1;
    const unsigned eye=physicalEye==0||physicalEye==1?unsigned(physicalEye+1):0;
    if(scope.currentRead){drawn++;acceptedEye[eye]++;}else{
        unavailable++;rejectedEye[eye][rejection]++;
        // Retain a few exact refusal examples; summary counts remain useful
        // after warm-up without filling logs during a missing-hat failure.
        static unsigned examples[3][RejectCount]{}; // protected by lock
        if(examples[eye][rejection]<2){++examples[eye][rejection];logf("HATS REFUSED: eye %d render %u sample %u reason %s view %u/%u eye %d ready %d history %d required %d poses %u/%u ready %d/%d shadow %d",
            physicalEye,renderFrame,frame,rejectName[rejection],view.renderFrame,view.frame,view.eye,int(view.ready),int(history),int(previousRequired),
            poses[0].frame,poses[1].frame,int(poses[0].ready),int(poses[1].ready),int(shadowHead));}
    }
    if(hat&&scope.currentRead)headwear_clip::bound={(uintptr_t)ctx,(uintptr_t)renderer,(uintptr_t)bindingPtr,
        (uintptr_t)partPtr,(uintptr_t)meshPtr,(uintptr_t)hero,(uintptr_t)native[0],*(uintptr_t*)native[0],epoch,renderFrame,renderEpoch};
    scope=priorScope;ReleaseSRWLockExclusive(&lock);binding=false;return result;
}
static void install(){
    wchar_t ini[MAX_PATH];swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",g_dir);
    const bool requested=GetPrivateProfileIntW(L"gotvr",L"fp_hat_visible",0,ini)!=0;
    wchar_t value[64];GetPrivateProfileStringW(L"gotvr",L"fp_hat_offset_y_cm",L"0",value,64,ini);
    const float y=(float)wcstod(value,nullptr);offsetCm=std::isfinite(y)?fmaxf(-50.f,fminf(50.f,y)):0;
    bool diagnostic=false;
#if defined(GOTVR_ISOLATED_VR_TEST) || defined(GOTVR_SCRIPTED_OBSERVER)
    diagnostic=true;
#endif
    bool parts=false;
#ifdef GOTVR_GAME_MODULE
    parts=!g_playFlat&&g_cfg.xr==4&&GetPrivateProfileIntW(L"gotvr",L"vr_dismemberment",1,ini)!=0;
#endif
    if(!requested&&!parts&&!diagnostic)return;
    const u8 ds[]={0x40,0x53,0x48,0x83,0xec,0x50,0x4c,0x8b,0x01,0x48,0x8b,0xd9};
    if(memcmp(g_base+GV_RVA(0x7e1ff0),ds,sizeof ds))return;
    auto status=MH_CreateHook(g_base+GV_RVA(0x7e1ff0),(void*)descriptor,(void**)&originalDescriptor);
    if(status!=MH_OK)return;
    if((!requested&&!parts)||g_playFlat||g_cfg.xr!=4)return;
    const u8 bs[]={0x48,0x8b,0xc4,0x55,0x41,0x55,0x48,0x8d,0xa8,0x68,0xff,0xff,0xff};
    if(memcmp(g_base+GV_RVA(0xaad450),bs,sizeof bs)){logf("HATS: binder signature mismatch; left hidden");return;}
    status=MH_CreateHook(g_base+GV_RVA(0xaad450),(void*)bind,(void**)&originalBind);
    on=requested&&status==MH_OK;if(requested)logf("HATS: separate first-person headwear %s; offset %.1f cm; native settings preserved",MH_StatusToString(status),offsetCm);
    if(status==MH_OK)headwear_clip::install();
#ifdef GOTVR_GAME_MODULE
    if(parts&&status==MH_OK&&headwear_clip::installed)part_view::install(originalDescriptor);
#endif
}
}
