#include "fragment_queue.inc"
namespace part_view {
using Draw=void(*)(void*,void*,void*);
struct Engine {
    void* (*init)(void*,unsigned)=nullptr;
    void (*upload)(void*,const void*,unsigned,unsigned,unsigned)=nullptr;
    void (*retire)(void*)=nullptr;
    int (*descriptor)(void*)=nullptr;
    void (*commit)(void*,void*)=nullptr;
};
static Engine engine;
static uint32_t physical(){return *reinterpret_cast<volatile uint32_t*>(g_base+RVA_FRAMECTR);}
static Address allocator(){return Address(g_base+GV_RVA(0x1cdf7d8));}
static uint32_t gpuGeneration(){return readOnly.get<uint32_t>(Address(g_base+GV_RVA(0x1cdf6f0))+0x178,invalid);}
struct DescriptorBank {
    uint32_t first=0,end=0;
    bool room(unsigned requested) {
        const Address a=Address(g_base+GV_RVA(0x1cdf6f0))+0x190;
        const uint32_t capacity=readOnly.get<unsigned>(a+12);
        const uint32_t next=readOnly.get<unsigned>(a+0xa0,invalid);
        first=readOnly.get<unsigned>(a+0xa4);
        const uint32_t span=readOnly.get<unsigned>(a+0xa8);
        if(!first||first>=capacity||span>capacity-first||span<=256||requested>span-256)return false;
        end=first+span;
        return next>=first && next<=end-requested-256;
    }
    bool contains(int id)const{return id>=0 && unsigned(id)>=first && unsigned(id)<end;}
};
static Address cameraPtr(){return readOnly.pointer(Address(g_base)+RVA_CAMA);}
static SRWLOCK cameraLock=SRWLOCK_INIT;
struct View {Address camera=0;uint32_t frame=invalid,epoch=invalid;int eye=-1;};
static View lastView;
static void camera(Address cam,int eye){
    if(!pendingViews.load(std::memory_order_relaxed))return;
    const View next{cam,frameCtr(),g_renderEpoch.load(),eye};
    AcquireSRWLockExclusive(&cameraLock);
    lastView=next;
    ReleaseSRWLockExclusive(&cameraLock);
}
static bool sample(Stamp& s){
    const auto cam=cameraPtr();
    if(!cam||!readOnly.read(cam+0x550,&s.origin,sizeof s.origin)||!valid(s.origin))return false;
    const int phase=g_zPhase.load();
    s.phase=phase;
    s.frame=frameCtr();s.epoch=g_renderEpoch.load();s.physical=physical();s.generation=gpuGeneration();
    AcquireSRWLockShared(&cameraLock);
    const auto view=lastView;
    ReleaseSRWLockShared(&cameraLock);
    s.eye=phase>=0&&phase<=1?phase:
        view.camera==cam&&view.epoch==s.epoch&&view.frame==s.frame&&
        view.eye>=0&&view.eye<=1?view.eye:-1;
    return true;
}
struct Bound {
    void *ctx,*renderer,*binding,*part,*mesh,*extra;
    Address native,source;
    uint32_t frame,physical,epoch,generation;
    unsigned char* block;
    unsigned index;
};
static thread_local Bound bound{};
static thread_local bool drawing=false;
static unsigned interested(void* binding,void* part,void* mesh,void* extra,bool moving){
    if(!pendingViews.load(std::memory_order_relaxed)||drawing||!moving||!binding||!part||!mesh||
       g_playFlat||g_cfg.xr!=4||g_flatRender.load())return invalid;
    for(unsigned i=0;i<maxActors;++i)if(filter[i].load(std::memory_order_acquire)==Address(binding)){
        if(extra&&(readOnly.get<uint8_t>(Address(extra),255)&0x12))return invalid;
        return i;
    }
    return invalid;
}
static void finish(unsigned i,void* ctx,void* renderer,void* binding,void* extra,void* part,void* mesh){
    const auto& cap=headwear_motion::capture;
    if(!cap.block||cap.duplicate||!cap.armed||!ctx||!renderer)return;
    const Address native=readOnly.pointer(Address(binding)+8);
    const Address src=readOnly.pointer(native);
    if(!native||!src)return;
    bound={ctx,renderer,binding,part,mesh,extra,native,src,frameCtr(),physical(),
           g_renderEpoch.load(),gpuGeneration(),static_cast<unsigned char*>(cap.block),i};
}
// No persistent GPU handles. A frame-owned upload has transient bit 8 set
// and no owned descriptor slots. Its buffer lives through queue consumption.
// Raw views are cached solely for that same render/physical frame.
struct Upload {
    alignas(16) unsigned char bytes[32]{};
    bool made=false;
    Upload()=default;
    Upload(const Upload&)=delete;
    ~Upload(){if(made)engine.retire(bytes);}
    bool create(const void* ptr,unsigned stride,unsigned count){
        if(made||!ptr||!count||(stride!=48&&stride!=2)||
           (stride==2&&(count>maxIndices||count%3))||(stride==48&&count>maxRows))return false;
        engine.init(bytes,8);made=true;
        engine.upload(bytes,ptr,stride,count,12);
        const Address buffer=readOnly.pointer(Address(bytes));
        return buffer&&(readOnly.get<uint32_t>(Address(bytes)+0x1c)&0x100)&&
            readOnly.number(buffer+0x38)==int(count)&&readOnly.number(buffer+0x3c)==int(stride)&&
            readOnly.number(Address(bytes)+0x14)<0&&readOnly.number(Address(bytes)+0x18)<0;
    }
    int palette(const Snapshot& snap,float t,V3 origin,std::vector<Row>& rows){
        if(!snap.pose(t,origin,rows.data(),unsigned(rows.size()))||
           !create(rows.data(),48,snap.size()))return -1;
        const int id=engine.descriptor(bytes);
        return readOnly.number(Address(bytes)+0x14)<0?id:-1;
    }
};
struct Record {
    alignas(16) unsigned char record[0x28],part[0x20],mesh[0xa0];
    void patch(const void* src,unsigned n){
        void* a=mesh;void* b=part;
        memcpy(record+0x18,&b,8);memcpy(part,&a,8);
        memcpy(mesh+0x78,src,32);memcpy(mesh+0x98,&n,4);
    }
    bool take(const Bound& b,const void* in){
        return readOnly.read(Address(in),record,sizeof record)&&readOnly.read(Address(b.part),part,sizeof part)&&
               readOnly.read(Address(b.mesh),mesh,sizeof mesh);
    }
};
struct Scoped {
    SRWLOCK* l;
    explicit Scoped(SRWLOCK* p):l(p){AcquireSRWLockExclusive(l);}
    ~Scoped(){ReleaseSRWLockExclusive(l);}
};
static bool palette(Job& p,const Stamp& stamp,bool history,int& current,int& previous){
    auto& gpu=p.gpu;
    const int now=readOnly.number(Address(g_base)+gpuLayout.clock);
    if(now<p.startTime)return false;
    if(!gpu.stamp.same(stamp)||gpu.current<0){
        // Freeze time across native stereo phases, never the uploaded buffers.
        // Alternating eyes and multiple passes keep independent motion history.
        const auto& last=gpu.eye[1+stamp.eye];
        const auto& left=gpu.eye[1];
        const bool repeat=last.valid && stamp.frame==last.frame && stamp.physical==last.physical &&
                          stamp.phase==last.phase;
        const bool pair=stamp.phase==1 && left.valid && left.phase==0 &&
                        stamp.physical==left.physical && stamp.frame-left.frame<=1;
        // Failed allocation, stale view, or a skipped render must not start
        // the flight while the original model is still being drawn.
        const float flight=gpu.firstVisible<0 ? 0.f :
            fminf(1.75f,fmaxf(0.f,(now-gpu.firstVisible)/1440.f));
        const float elapsed=repeat?last.elapsed:pair?left.elapsed:flight;
        const bool fresh=last.valid && stamp.frame-last.frame<=4 && elapsed>=last.elapsed &&
                         elapsed-last.elapsed<=.15f && stamp.eye>=0 &&
                         (stamp.phase>=0)==(last.phase>=0);
        const float prior=repeat?last.prior:fresh?last.elapsed:elapsed;
        DescriptorBank range;
        if(stamp.generation!=gpuGeneration()||!range.room(2))return false;
        Upload first,second;
        int a=first.palette(p.snap,elapsed,stamp.origin,gpu.rows);
        if(!range.contains(a))return false;
        // Generate same-eye motion even if a depth-only pass came first.
        int b=prior==elapsed?a:second.palette(p.snap,prior,stamp.origin,gpu.rows);
        if(!range.contains(b))b=a;
        if(stamp.generation!=gpuGeneration())return false;
        gpu.current=a;gpu.previous=b;gpu.stamp=stamp;
        gpu.sample={stamp.frame,stamp.physical,elapsed,prior,stamp.phase,true};
    }
    current=gpu.current;previous=history?gpu.previous:current;
    return current>=0&&previous>=0;
}
static bool prepare(Job& p,const Stamp& s,const Surface& section,
                    const Bound& b,void* original,Record (&rec)[2],int& current,int& previous) {
    Scoped guard(&p.gpu.lock);
    if(!palette(p,s,(b.block[0]&2)!=0,current,previous))return false;
    if(section.whole)return true;
    auto& ib=p.gpu.splits[size_t(&section-p.data.sections.data())];
    const auto& pair=section.triangles;
    if(!ib.valid||ib.frame!=s.frame||ib.physical!=s.physical||ib.generation!=s.generation) {
        Upload body,piece;
        if(!body.create(pair.body.data(),2,unsigned(pair.body.size()))||
           !piece.create(pair.piece.data(),2,unsigned(pair.piece.size())))return false;
        memcpy(ib.handles[0],body.bytes,32);memcpy(ib.handles[1],piece.bytes,32);
        ib.valid=true;ib.frame=s.frame;ib.physical=s.physical;ib.generation=s.generation;
    }
    if(!rec[0].take(b,original))return false;
    rec[1]=rec[0];
    rec[0].patch(ib.handles[0],unsigned(pair.body.size()));
    rec[1].patch(ib.handles[1],unsigned(pair.piece.size()));
    return true;
}
struct Constants {
    uint32_t* slot=nullptr;
    unsigned char* copy=nullptr;
    uint32_t saved=0,other=0;
    uint32_t bank=invalid,capacity=0;
    static constexpr unsigned reserve=0x20000;
    Address base=0;
    bool inspect(const Bound& b){
        const auto& m=readOnly;
        const unsigned flags=m.get<unsigned>(Address(b.renderer)+0x158);
        if(!(flags&3)||!taa::oFalloc)return false;
        slot=reinterpret_cast<uint32_t*>(Address(b.ctx)+((flags&1)?0x22b0:0x2390));
        const auto a=allocator();
        bank=m.get<unsigned>(a+0x40,invalid);
        if(bank>=2)return false;
        base=m.pointer(a+0x20+8*bank);
        if(!base||!m.read(Address(slot),&saved,4)||base+saved!=Address(b.block))return false;
        const auto align=m.get<unsigned>(a+0x48);
        const auto used=m.get<unsigned>(a+0x30+4*bank);
        capacity=m.get<unsigned>(a+0x44);
        if(capacity<reserve+0xa0||capacity>0x10000000||align!=16||
           used<0x94||saved>used-0x94||used>capacity-reserve)return false;
        return (b.block[0]&1)!=0;
    }
    bool make(const Bound& b,unsigned start,int current,int previous) {
        const auto a=allocator();
        if(readOnly.get<unsigned>(a+0x40,invalid)!=bank||
           readOnly.pointer(a+0x20+8*bank)!=base||*slot!=saved)return false;
        const unsigned used=readOnly.get<unsigned>(a+0x30+4*bank);
        // Bank size is smaller than the mapped storage. Leave headroom
        // for native root commits and parallel producers.
        if(used>capacity-reserve||used<saved+0x94||
           b.generation!=gpuGeneration()||readOnly.get<unsigned>(a+0x44)!=capacity)return false;
        copy=taa::oFalloc(g_base+GV_RVA(0x1cdf6f0),0x94);
        if(!copy||Address(copy)<base+used||Address(copy)-base>capacity-0xa0||
           b.generation!=gpuGeneration()||
           readOnly.get<unsigned>(a+0x40,invalid)!=bank||*slot!=saved)return false;
        other=uint32_t(Address(copy)-base);
        memcpy(copy,b.block,0x94);memcpy(copy+0x10,&start,4);memcpy(copy+0x14,&current,4);
        if(copy[0]&2){
            memcpy(copy+0x54,&previous,4);
            // Both poses were generated relative to this frame's camera.
            const float identity[12]={1,0,0,0,0,1,0,0,0,0,1,0};
            memcpy(copy+0x64,identity,sizeof identity);
        }
        return true;
    }
    void piece(Draw draw,const Bound& b,void* record)const{
        *slot=other;engine.commit(b.renderer,b.ctx);
        draw(b.renderer,b.ctx,record);
        *slot=saved;engine.commit(b.renderer,b.ctx);
    }
};
static bool draw(void *renderer,void *ctx,void *record,Draw original) {
    if(!bound.block||drawing||!pendingViews.load(std::memory_order_relaxed))return false;
    const Bound b=bound;
    if(b.renderer!=renderer||b.ctx!=ctx||!record||b.index>=maxActors||
       filter[b.index].load(std::memory_order_acquire)!=Address(b.binding)||
       b.generation!=gpuGeneration()||b.frame!=frameCtr()||b.physical!=physical()||b.epoch!=g_renderEpoch.load())return false;
    const auto& m=readOnly;
    const Address r=Address(record),binding=Address(b.binding),part=Address(b.part),mesh=Address(b.mesh);
    if(m.pointer(r+0x10)!=binding||m.pointer(r+0x18)!=part||
       m.get<Address>(r+0x20)!=Address(b.extra)||m.pointer(part)!=mesh||
       (b.extra&&(m.get<uint8_t>(Address(b.extra),255)&0x12)))return false;
    auto p=lookup(b.index);
    if(!p||p->cancelled.load()||p->state.load()!=Job::Published||
       p->marker.binding!=binding||!p->live(m))return false;
    // The hook is entered thousands of times per mesh. Sample only a
    // fraction of matching binds. Do not put a clock on unrelated objects.
    struct Sample {
        bool enabled;
        activity_sample::Clock::time_point start;
        explicit Sample(bool on):enabled(on),start(on?activity_sample::Clock::now():activity_sample::Clock::time_point{}){}
        ~Sample(){
            if(!enabled)return;
            const auto dt=std::chrono::duration_cast<std::chrono::nanoseconds>(activity_sample::Clock::now()-start).count();
            if(dt>=0)timing::drawing.record(uint64_t(dt));
        }
    } timer((p->binds.fetch_add(1,std::memory_order_relaxed)&63)==0);
    const int selector=m.get<int16_t>(part+0x16,-1);
    auto* section=p->data.find(m.get<Hash>(mesh+0x50),m.get<unsigned>(mesh+0x98),selector);
    if(!section)return false;
    auto reject=[&](unsigned reason){p->lastReason.store(reason);++p->miss;return false;};
    auto model=p->marker.model,link=m.pointer(binding+0x20);
    if((link!=model+0x500&&link!=model+0x518)||m.pointer(binding+8)!=b.native||
       m.pointer(b.native)!=b.source||!m.pointer(b.native+8)||
       m.get<uint16_t>(binding+0x90)!=p->data.tree.bones.n||
       m.get<uint32_t>(binding+0x18,invalid)!=b.physical||
       m.get<uint32_t>(b.native+0x50,invalid)!=b.physical)return reject(1);
    Constants constants;
    if(!constants.inspect(b))return reject(2);
    unsigned start=0;
    if(section->cloth){
        const auto groups=m.pointer(binding+0x78);
        if(!groups||selector<0||unsigned(selector)>=p->data.tree.layers.size())return reject(3);
        const Address group=groups+0xd0*selector;
        const auto baseRow=m.get<unsigned>(group+0x9c);
        start=p->snap.start[selector];
        if(!start||m.pointer(group+0x10)!=p->data.tree.layers[selector].source||
           baseRow<p->data.tree.bones.n||baseRow>65535||
           baseRow+section->rows>m.get<uint16_t>(binding+0x92)||
           baseRow!=m.get<unsigned>(Address(b.block)+0x10)||
           start+section->rows>p->snap.size())return reject(4);
    }
    Stamp stamp;
    if(!sample(stamp)||stamp.generation!=b.generation||stamp.frame!=b.frame||stamp.physical!=b.physical||stamp.epoch!=b.epoch)return reject(5);
    struct InDraw {InDraw(){drawing=true;} ~InDraw(){drawing=false;}} busy;
    Record rec[2];
    int current=-1,previous=-1;
    if(!prepare(*p,stamp,*section,b,record,rec,current,previous))return reject(6);
    if(p->cancelled.load()||!p->live(m)||physical()!=stamp.physical||frameCtr()!=stamp.frame||
       !constants.make(b,start,current,previous))return reject(7);
    // No modification to native geometry, native skin rows or original constants.
    // Do not start a replacement if either draw cannot be completely prepared.
    if(!section->whole)original(renderer,ctx,rec[0].record);
    constants.piece(original,b,section->whole?record:rec[1].record);
    // Never advance history on a failed constant or index allocation.
    {
        auto& gpu=p->gpu;
        Scoped guard(&gpu.lock);
        if(gpu.firstVisible<0){
            const auto now=readOnly.number(Address(g_base)+gpuLayout.clock);
            gpu.firstVisible=now>=p->startTime?now:p->startTime;
            p->firstDrawMs.store(unsigned(GetTickCount64()-p->shown));
        }
        if(gpu.stamp.same(stamp))gpu.eye[1+stamp.eye]=gpu.sample;
    }
    timing::pieces.fetch_add(1,std::memory_order_relaxed);
    if(!section->whole)timing::splits.fetch_add(1,std::memory_order_relaxed);
    p->draws.fetch_add(1,std::memory_order_relaxed);
    return true;
}
static void install(int (*descriptor)(void*)){
    static const unsigned char commit[]={0x40,0x53,0x56,0x48,0x81,0xec,0x98,0,0,0,0x8b,0x81,0x58,1,0,0,0x48,0x8b,0xda,0x48,0x8b,0xf1,0xa8,1,0x74,0x1a};
    if(!descriptor||memcmp(g_base+GV_RVA(0x566700),commit,sizeof commit))return;
    wchar_t path[1024]{};
    const unsigned n=GetModuleFileNameW(nullptr,path,1024);
    if(!n||n>=1024)return;
    auto slash=wcsrchr(path,L'\\');
    if(!slash)return;
    *slash=0;
    const auto chars=swprintf(archivePath,1024,L"%ls\\cache_pc\\psarc\\gapack_meshes.psarc",path);
    if(chars<=0||chars>=1024||GetFileAttributesW(archivePath)==INVALID_FILE_ATTRIBUTES)return;
    engine={reinterpret_cast<decltype(engine.init)>(g_base+GV_RVA(0x7e1e80)),
            reinterpret_cast<decltype(engine.upload)>(g_base+GV_RVA(0x7e2750)),
            reinterpret_cast<decltype(engine.retire)>(g_base+GV_RVA(0x7e1f30)),descriptor,
            reinterpret_cast<decltype(engine.commit)>(g_base+GV_RVA(0x566700))};
    installed.store(true);
    logf("PART FX: private mesh path available for %u non-player human rigs",unsigned(sizeof(families)/sizeof(families[0])));
}
} // namespace part_view
