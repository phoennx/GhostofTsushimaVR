// Included once after the pose, memory and frame helpers. The simulation
// thread takes an immutable copy on a confirmed death. Only this thread is
// allowed to read registry slots or emit game effects. The worker never
// dereferences an engine pointer. Rendering uses private transient uploads.
#include "activity_sample.h"
namespace part_view {
namespace timing {
static activity_sample::Total hits, simulation, preparation, drawing;
static std::atomic<unsigned> pieces{0},splits{0};
}
static constexpr unsigned invalid=~0u;
static const Memory readOnly{safeCopy,nullptr};
static const Layout& gpuLayout=game_layout::updated?november:june;
static std::atomic<bool> installed{false};
static std::atomic<unsigned> pendingViews{0};
static void logCosts(){
    // Draw samples include the engine draws replacing the original surface.
    // These CPU totals can overlap, and must not be added to GPU fence time.
    const auto hit=timing::hits.take(),sim=timing::simulation.take(),
               mesh=timing::preparation.take(),draw=timing::drawing.take();
    const auto parts=timing::pieces.exchange(0,std::memory_order_relaxed);
    const auto extra=timing::splits.exchange(0,std::memory_order_relaxed);
    const auto active=pendingViews.load(std::memory_order_relaxed);
    if(active || hit.count || draw.count || mesh.count || parts || extra || sim.count)
        logf("PART COST/5s: CPU totals ms | hit checks %u %.3f | game updates %u %.3f | background meshes %u %.3f | sampled draws 1/64 %u %.3f (includes native submission) | replacements %u extra draws %u tracked jobs %u",
             hit.count,hit.ms(),sim.count,sim.ms(),mesh.count,mesh.ms(),draw.count,draw.ms(),parts,extra,active);
}
static SRWLOCK poolLock=SRWLOCK_INIT;
static std::atomic<Address> filter[maxActors]{};
static wchar_t archivePath[1024]{};

struct Stamp {
    uint32_t physical=invalid,frame=invalid,epoch=invalid;
    uint32_t generation=invalid;
    int eye=-1,phase=-1;
    V3 origin{};
    bool same(const Stamp& o)const{
        return generation==o.generation && physical==o.physical && frame==o.frame && epoch==o.epoch && eye==o.eye && phase==o.phase &&
               !memcmp(&origin,&o.origin,sizeof(origin));
    }
};
struct Buffers {
    Stamp stamp;
    int current=-1,previous=-1;
    int firstVisible=-1;
    struct Eye {
        uint32_t frame=invalid,physical=invalid;
        float elapsed=0,prior=0;
        int phase=-1;
        bool valid=false;
    } eye[3],sample;
    struct Indices {
        uint32_t frame=invalid,physical=invalid,generation=invalid;
        bool valid=false;
        alignas(16) unsigned char handles[2][32]{};
    };
    std::vector<Indices> splits;
    std::vector<Row> rows;
    SRWLOCK lock=SRWLOCK_INIT;
};
// The game can select an outfit-specific model definition. Keep that
// separate from the character definition used for lifetime validation.
static Address effectiveDefinition(const Memory& m,Address model){
    const Address b=m.pointer(model+0x2e8);
    if(!b || !m.pointer(b+0x70) || m.pointer(b+0x68)!=model)return 0;
    const Address table=m.pointer(b+0x48);
    return table>=0x10100?table-0xa0:0;
}
struct WorldPose {float m[16];};
struct Job {
    Marker marker;
    const Family* family=nullptr;
    Address effective=0;
    Match match{};
    bool standoff=false;
    Batch batch;
    std::vector<WorldPose> pose;
    std::vector<Row> inverse;
    Product data;
    Snapshot snap;
    Buffers gpu;
    enum State:unsigned {Queued,Reading,Prepared,Failed,Published};
    std::atomic<unsigned> state{Queued};
    std::atomic<bool> cancelled{false};
    std::atomic<unsigned> binds{0},draws{0},miss{0},lastReason{0};
    ULONGLONG created=0,shown=0;
    int startTime=0;
    std::atomic<unsigned> firstDrawMs{invalid};
    const char* failure="worker";
    uint64_t stroke=0;
    bool reported=false,accented=false;
    Address seamEmitter=0;
    bool authorSpray=false;
    ULONGLONG poseRetryUntil=0;

    bool snapshot(const Memory& mem,const Rig& rig){
        const Address palette=mem.pointer(mem.pointer(marker.model+0x2f8)+0x660);
        const Address source=mem.pointer(palette+0xa8);
        if(!source||!rig.pose||rig.count<1||rig.count>int(maxRig))return false;
        pose.resize(rig.count);inverse.resize(rig.count);
        return mem.read(rig.pose+64,pose.data(),pose.size()*64) &&
               mem.read(source,inverse.data(),inverse.size()*48) &&
               mem.pointer(marker.model+0x278)==rig.pose;
    }
    bool freeze(const Landing* patch=nullptr) {
        const auto& bones=data.tree.bones;
        if(!bones.n||bones.n>maxRig||pose.size()!=bones.n||inverse.size()!=bones.n||
           bones.joint<0||unsigned(bones.joint)>=bones.n)return false;
        auto& rows=gpu.rows;
        if(rows.size()<bones.n)rows.resize(bones.n);
        snap.frozen.count=0;
        snap.complete=false;
        for(unsigned i=0;i<bones.n;++i) {
            const auto a=fing::mul(fing::fromPose(pose[i].m),fing::fromRows34(inverse[i].m));
            for(int r=0;r<3;++r){
                memcpy(rows[i].m+4*r,a.R+3*r,12);rows[i].m[4*r+3]=a.t[r];
            }
        }
        if(!snap.frozen.take(rows.data(),inverse[bones.joint],bones,{},marker,patch)||
           !snap.layers(data)||!snap.size())return false;
        gpu.splits.resize(data.sections.size());
        gpu.rows.resize(snap.size());
        return true;
    }
    // Called once on the simulation thread after the worker has supplied all
    // section data and sized the scratch arrays. No IO or render-thread wait.
    // A falling actor may be in a very different place since the original hit.
    bool refresh(const Memory& m,const Landing* patch=nullptr) {
        if(state.load(std::memory_order_acquire)!=Prepared || cancelled.load() ||
           !live(m) || effectiveDefinition(m,marker.model)!=effective)return false;
        Rig current{};
        if(!current.load(m,effective,marker.model) || unsigned(current.count)!=data.tree.bones.n ||
           current.find(jointName(marker.part))!=data.tree.bones.joint ||
           pose.size()!=size_t(current.count) || inverse.size()!=pose.size())return false;
        auto next=marker;
        auto seam=match;
        if(!current.point(m,data.tree.bones.joint,seam.at) ||
           len(sub(seam.at,marker.at))>360.f || !next.start(m,current,marker.part,seam) ||
           !snapshot(m,current))return false;
        // Keep the ground estimate from contact rather than a tumbling boot.
        // Preserve marker identity: the render lookup isn't published yet.
        const auto prior=marker;
        marker.at=next.at;marker.tip=next.tip;marker.bend=next.bend;
        if(!freeze(patch) || !live(m)){marker=prior;return false;}
        const auto arm=sub(marker.tip,marker.at);
        const float dist=len(arm);
        match.at=dist>1.f ? add(marker.at,mul(arm,fminf(1.f,10.f/dist))) : marker.at;
        return true;
    }
    bool collect(const Memory& m,Address model,int slot,const Victim& v,const Match& selected) {
        const Address b=m.pointer(model+0x2e8);
        effective=effectiveDefinition(m,model);
        auto fail=[&](const char* why){failure=why;return false;};
        if(!effective||!b||!v.actor||!v.hero||model==v.hero||v.actor==v.hero)return fail("binding");
        Rig rig{};
        if(!rig.load(m,effective,model))return fail("bound skeleton");
        family=identify(m,effective,rig);
        if(!family)return fail("unsupported outfit");
        marker.victim=v;marker.model=model;marker.slot=slot;marker.binding=b;
        marker.parts=m.pointer(b+0x70);marker.renderEpoch=g_renderEpoch.load();
        marker.clock=m.number(Address(g_base)+gpuLayout.clock);
        created=GetTickCount64();match=selected;
        if(marker.clock<0)return fail("simulation clock");
        if(!marker.start(m,rig,selected.part,selected))return fail("region pose");
        if(!batch.collect(m,model,b,effective,rig,selected.part))return fail("surface table");
        if(!snapshot(m,rig))return fail("palette");
        if(!live(m))return fail("ownership");
        return true;
    }
    bool live(const Memory& m)const{
        return marker.live(m,Address(fp::heroPtr()),fp::rigEpoch.load(),g_renderEpoch.load()) &&
               m.pointer(marker.binding+0x48)==effective+0xa0 &&
               m.bloodOn(Address(g_base)+gpuLayout.preference);
    }
};
using Ref=std::shared_ptr<Job>;
static Ref jobs[maxActors];
static bool running=false;
static unsigned liveCount=0;
static void removeLocked(unsigned i){
    if(!jobs[i])return;
    filter[i].store(0,std::memory_order_release);
    jobs[i]->cancelled.store(true);
    jobs[i].reset();
    pendingViews.store(--liveCount,std::memory_order_release);
}
static void release(unsigned i,const Ref& expected) {
    AcquireSRWLockExclusive(&poolLock);
    if(jobs[i]==expected)removeLocked(i);
    ReleaseSRWLockExclusive(&poolLock);
}
static void reset(){
    if(!pendingViews.load(std::memory_order_acquire))return;
    AcquireSRWLockExclusive(&poolLock);
    for(unsigned i=0;i<maxActors;++i)removeLocked(i);
    ReleaseSRWLockExclusive(&poolLock);
}
static Ref lookup(unsigned i){
    AcquireSRWLockShared(&poolLock);
    Ref r=jobs[i];
    ReleaseSRWLockShared(&poolLock);
    return r;
}
static void service() {
    // poolLock hands ownership of this reader to exactly one worker.
    // Keep the directory across bursts. Never open or index on the game thread.
    static part_assets::Archive source;
    static bool archive=false;
    if(!archive)archive=source.open(archivePath) && source.prepare();
    for(;;) {
        Ref p;
        AcquireSRWLockExclusive(&poolLock);
        for(auto& j:jobs)if(j&&j->state.load()==Job::Queued){
            p=j;j->state.store(Job::Reading);break;
        }
        if(!p)running=false;
        ReleaseSRWLockExclusive(&poolLock);
        if(!p)break;
        activity_sample::Measure timer(timing::preparation);
        auto live=[&](){return !p->cancelled.load()&&GetTickCount64()-p->created<1800;};
        const bool built=archive&&live()&&p->data.build(std::move(p->batch),source,live);
        const bool frozen=built&&p->freeze();
        const bool ok=frozen&&live();
        if(!ok)p->failure=!archive?"archive":!live()?"expired":!built?"geometry":"pose";
        p->batch={};  // Keep the pre-sized pose arrays for refresh().
        p->state.store(ok?Job::Prepared:Job::Failed,std::memory_order_release);
    }
}
static DWORD WINAPI readMeshes(void* module) {
    service();
    FreeLibraryAndExitThread(static_cast<HMODULE>(module),0);
    return 0;
}
static bool launchWorker() {
    HMODULE mod=nullptr;
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                          reinterpret_cast<LPCWSTR>(&readMeshes),&mod)){
        HANDLE thread=CreateThread(nullptr,0,readMeshes,mod,0,nullptr);
        if(thread){CloseHandle(thread);return true;}
        FreeLibrary(mod);
    }
    AcquireSRWLockExclusive(&poolLock);
    running=false;
    for(auto& j:jobs)if(j&&j->state.load()==Job::Queued)j->state.store(Job::Failed);
    ReleaseSRWLockExclusive(&poolLock);
    return false;
}
// Prime the shared directory once when actual supported gameplay starts.
// Use the existing worker and lock, including when the first job arrives
// while indexing. No actor data or archive reads on the simulation thread.
static std::atomic<bool> primed{false};
static bool needsPrime(){
    return !primed.load(std::memory_order_relaxed) && installed.load();
}
static void prime(){
    if(!needsPrime() || primed.exchange(true))return;
    AcquireSRWLockExclusive(&poolLock);
    const bool start=!running;
    running=true;
    ReleaseSRWLockExclusive(&poolLock);
    if(start)launchWorker(); // A real job can retry a failed worker start.
}
static bool queue(const Memory& m,Address model,int slot,const Victim& v,const Match& match,
                  uint64_t stroke,const char*& why,bool standoff=false) {
    why="mesh capacity";
    if(!installed.load()||!mask(match.part)||pendingViews.load()>=maxActors)return false;
    auto p=std::make_shared<Job>();
    p->stroke=stroke;
    p->standoff=standoff;
    if(!p->collect(m,model,slot,v,match)){why=p->failure;return false;}
    why="already queued";
    unsigned index=maxActors;
    bool start=false;
    AcquireSRWLockExclusive(&poolLock);
    for(unsigned i=0;i<maxActors;++i){
        if(jobs[i] && (jobs[i]->marker.binding==p->marker.binding ||
                       jobs[i]->marker.victim.actor==v.actor)) {index=maxActors;break;}
        if(!jobs[i]&&index==maxActors)index=i;
    }
    if(index<maxActors){
        jobs[index]=p;pendingViews.store(++liveCount,std::memory_order_release);
        start=!running;running=true;
    }
    ReleaseSRWLockExclusive(&poolLock);
    if(index==maxActors)return false;
    if(start && !launchWorker()){why="worker unavailable";return false;}
    return true;
}
// Called from the simulation thread, after actor/slot revalidation.
static bool publish(unsigned i,const Ref& p,int now){
    AcquireSRWLockExclusive(&poolLock);
    bool ok=jobs[i]==p&&now>=p->marker.clock&&p->state.load()==Job::Prepared;
    if(ok){
        p->shown=GetTickCount64();p->startTime=now;
        p->state.store(Job::Published,std::memory_order_release);
        filter[i].store(p->marker.binding,std::memory_order_release);
    }
    ReleaseSRWLockExclusive(&poolLock);
    return ok;
}
} // namespace part_view
