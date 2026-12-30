// cbt::gtr::r6. The game thread owns registry checks and skeleton discovery.
// The animation job may only edit the model-space render buffer just produced
// by the game. In particular, never move +278 world joints or trigger events.
namespace brace {
using namespace guard_brace;
using blade_clash::GuardKey;
static const Memory reader{safeCopy,nullptr};
static SRWLOCK lock=SRWLOCK_INIT;
static std::atomic<bool> watching{false};
struct Watch {
    GuardKey key{};
    Rig rig{};
    Motion motion{};
    Intent intent{};
    int index=-1;
    u64 launch=0,at=0,seen=0,fade=0;
    int sign[2]{};
    float moved=0,peak=0;
    unsigned samples=0;
    bool playback=false;
    u64 passiveStart=0;
};
static Watch slots[8]{};
static Palette history[8][2]{};
static std::atomic<u8*> interested[8]{};

// phase() reports an observed attack for up to 3 seconds. A missed state
// transition must not mask an idle actor. playBlock still checks the live
// component before creation and can never launch over a real attack.
static int attack(u8 *en){
    const int observed=phase(en);
    if(!observed)return 0;
    const auto cb=reader.pointer(Address(en)+0x9c8);
    if(!cb||reader.pointer(cb+0x28)!=Address(en))return observed;
    const int live=reader.get<int>(cb+0x500,-2);
    if(live==-1)return 0;
    return live==1||live==2?live:observed;
}

// A reported native start can have no visible arm motion. Observe only
// its own live defence instance, or a genuinely idle actor if playback
// bindings are unavailable. Never rely on a cached attack phase here.
static bool passiveAllowed(int index,const GuardKey &key,u64 start){
    const auto &r=responses[index];
    if(!r.key.same(key))return false;
    const auto en=Address(key.actor),cb=reader.pointer(en+0x9c8);
    if(!cb || reader.pointer(cb+0x28)!=en || reader.get<int>(cb+0x500,-2)!=-1)return false;
    const int defense=reader.get<int>(cb+0x10B0,-2);
    if(!start)return defense==-1 && !r.observed;
    const auto &n=r.native;
    return defense>=0 && defense<=2 && start==r.consumed && start==r.observed &&
           n.component==(const void*)cb && n.attacker && n.attacker==fp::heroPtr() &&
           n.resource && n.hash && n.instance!=0xffffffffu &&
           reader.pointer(cb+0x10B8)==Address(n.attacker) &&
           reader.pointer(cb+0x10D0)==Address(n.resource) &&
           reader.get<std::uint32_t>(cb+0x1644,0xffffffffu)==n.instance;
}
static void schedule(int index,const GuardKey &key,Intent intent,u64 now){
    u8 *en=reg[index];
    if(!en||en!=key.actor||regGen[index]!=key.generation||fp::rigEpoch.load()!=key.scene||
       !alive(en)||fp::classId(en)!=14||en==fp::heroPtr()||fp::modelOf(en)!=en||
       g_playFlat||g_cfg.xr!=4||fp::rigKind.load()!=655||vrin::manualThird()||
       activityBody()||g_cineCur.load()||g_gameCamView.load()||cbt::eg::brokenFor(index,now)||
       !blade_clash::recent(now,key.at,120))return;
    Watch w{};
    if(intent==Intent::Passive){
        w.passiveStart=responses[index].consumed;
        if(!passiveAllowed(index,key,w.passiveStart))return;
    }
    w.key=key;w.index=index;w.intent=intent;w.at=now;
    const auto model=Address(en);
    const auto def=part_view::effectiveDefinition(reader,model);
    if(!(def && w.rig.bind(reader,model,def)) &&
        !w.rig.bind(reader,model,reader.pointer(model+0x28))){
        logf("GUARD POSE: unverified arm chain, stroke %llu | %s",(unsigned long long)key.stroke,enemyLabel(en));
        return;
    }
    // Observe the current unmodified pose before the first frame of playback.
    const auto b=reader.get<u8>(model+0x2da,2);
    if(b<2 && reader.number(model+0x510+b*0x18)==w.rig.count){
        const auto p=reader.pointer(model+0x508+b*0x18);
        if(p && readable((const void*)p,size_t(w.rig.count)*64))
            w.motion.read(w.rig,(const float*)p,w.moved);
    }
    w.launch=afwt::us();
    AcquireSRWLockExclusive(&lock);
    int pick=-1;
    for(int j=0;j<8;++j){
        if(slots[j].key.actor==en){pick=j;break;}
        if(pick<0 && !slots[j].key.actor)pick=j;
    }
    if(pick>=0){
        for(auto &p:history[pick])p.buffer=nullptr;
        slots[pick]=w;interested[pick].store(en,std::memory_order_release);
        watching.store(true,std::memory_order_release);
    }
    ReleaseSRWLockExclusive(&lock);
}
static void service(u64 now){
    if(!watching.load(std::memory_order_acquire))return;
    bool any=false;
    for(int j=0;j<8;++j){
        auto *en=interested[j].load(std::memory_order_acquire);
        if(!en)continue;
        // Only the game thread may start or retire a watch.
        auto &w=slots[j];
        const int i=w.index;
        const bool current=reg[i]==en && regGen[i]==w.key.generation &&
            w.key.scene==fp::rigEpoch.load() && fp::heroPtr()!=en && alive(en) &&
            !g_playFlat && !vrin::manualThird() && !activityBody() && !g_cineCur.load() &&
            !g_gameCamView.load() && !cbt::eg::brokenFor(i,now) &&
            (w.intent!=Intent::Passive || passiveAllowed(i,w.key,w.passiveStart));
        const int state=current?attack(en):2;
        const bool stop=!current || state==2 || (state && w.intent!=Intent::Windup) ||
                        !blade_clash::recent(now,w.at,probeMs+riseMs+fallMs+20);
        bool live=false;
        if(!stop && w.intent==Intent::Monitor){
            for(auto &a:ownedBlocks)
                if(a.owner.same(w.key) && a.handle && a.running.load()==a.handle){live=true;break;}
        }
        AcquireSRWLockExclusive(&lock);
        if(live && now-w.at>=probeMs)w.playback=true;
        if(stop){
            const auto done=w;
            w={};interested[j].store(nullptr,std::memory_order_release);
            ReleaseSRWLockExclusive(&lock);
            logf("GUARD POSE: stroke %llu %s, replay handle at probe %d, %u render samples, arm motion %.1f cm, brace %.1f cm, end state %d",
                (unsigned long long)done.key.stroke,done.intent==Intent::Windup?"wind-up":
                done.intent==Intent::Monitor?"recorded":done.intent==Intent::Passive?"passive":"no clip",int(done.playback),done.samples,
                done.moved,done.peak,state);
        }else{
            any=true;ReleaseSRWLockExclusive(&lock);
        }
    }
    watching.store(any,std::memory_order_release);
}
static void render(u8 *nd,u8 *job){
    if(!watching.load(std::memory_order_acquire))return;
    for(int j=0;j<8;++j){
        if(interested[j].load(std::memory_order_relaxed)!=nd)continue;
        if(!TryAcquireSRWLockExclusive(&lock))return;
        auto &w=slots[j];
        const u64 now=afwt::us();
        auto *pose=*(float**)(job+0xa8);
        const auto model=Address(nd);
        if(nd==w.key.actor && w.key.scene==fp::rigEpoch.load() && now>=w.launch &&
           Address(pose)!=w.rig.world && Address(pose)!=w.rig.world+64 &&
           now-w.launch<=(probeMs+riseMs+fallMs)*1000 && pose &&
           fp::rigKind.load()==655 && !activityBody() && !g_cineCur.load() && !g_gameCamView.load() &&
           reader.pointer(model+0x28)==w.rig.definition && reader.pointer(model+0x278)==w.rig.world &&
           reader.number(model+0x280)==w.rig.count+1){
            const int b=reader.get<u8>(model+0x2da,2);
            if(b<2 && reader.pointer(model+0x508+b*0x18)==Address(pose) &&
               reader.number(model+0x510+b*0x18)==w.rig.count){
                const auto age=(now-w.launch)/1000;
                ++w.samples;
                auto &copy=history[j][b];
                copy.begin(w.rig,pose);
                if(w.motion.read(w.rig,pose,w.moved)){
                    const bool monitor=w.intent==Intent::Monitor || w.intent==Intent::Passive;
                    if(!w.seen && (!monitor || age>=probeMs))w.seen=now;
                    // A late native start blends out a fallback already in
                    // progress. A working native clip never gets an overlay.
                    if(monitor && !w.fade && w.moved>=4.f)w.fade=now;
                    if(w.seen && (!w.fade || w.peak>0.f)){
                        const float fade=w.fade?fmaxf(0,1.f-float(now-w.fade)/32000.f):1.f;
                        const float amount=curve((now-w.seen)/1000)*fade;
                        if(amount>0){
                            for(int i=0;i<2;++i)
                                w.peak=fmaxf(w.peak,w.rig.arms[i].swivel(pose,!i,amount,w.sign[i]));
                            copy.end(w.rig,pose);
                        }
                    }
                }
            }
        }
        ReleaseSRWLockExclusive(&lock);return;
    }
}
}
