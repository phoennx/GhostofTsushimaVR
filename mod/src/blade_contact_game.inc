// Inside cbt. Only one sword query can be staged per real adult tick.
// Native target selection, gesture history, clash and parry stay at input
// time. Damage already commits after that same native tick, on this thread.
struct BladeQuery {
    blade_contact::Stamp stamp{};
    melee::Target targets[melee::shapeLimit]{};
    int index[melee::shapeLimit]{};
    u32 generation[melee::shapeLimit]{};
    int count=0,kind=0;
    bool staged=false,posted=false,two=false,velocityOk=false;
    u64 time=0,charged=0,stroke=0;
    float guard[3]{},velocity[3]{};
    melee::V3 datum{},tip{},body{},speed{};
    melee::Cfg rules{};
    blade_contact::Range range{};
    blade_contact::Steel published{};
    void cancel(){stamp={};staged=posted=false;}
    void open(const avatar_rig::Owner &owner,int64_t timeNs,LONG center,float offset) {
        static u64 serial=0;
        cancel();
        stamp={owner,g_simTicks.load(),++serial,timeNs,g_renderEpoch.load(),g_consumedLocalOrigin.load(),center};
        range={offset,0.f};
    }
    void publish(fp::SwordPub& sp){
        if(!staged || !sp.katOk || sp.state!=sword::S_DRAWN || sp.looseBlade ||
           !stamp.primary(sp.owner,g_simTicks.load(),g_renderEpoch.load(),g_consumedLocalOrigin.load(),
                          sp.sourceRecenter,sp.drawSample,g_freezeNow.load()!=0,g_zPhase.load()))return;
        const melee::V3 from{sp.katT[0],sp.katT[1],sp.katT[2]},back{sp.katAx[0],sp.katAx[1],sp.katAx[2]};
        const float length=melee::len(back);
        if(!(length>.001f && std::isfinite(length)) || !blade_contact::sane(from))return;
        published.guard=melee::add(from,melee::mul(back,range.setback/length));
        published.tip=melee::sub(published.guard,melee::mul(back,.76f*g_nativeUnitsPerM/length));
        sp.contactStamp=stamp;
        fp::bladePose.begin(stamp);
        posted=true;
    }
};
static BladeQuery bladeQuery;
// Emit a short record for a recognized stroke even when it never queues a
// hit. The counters describe this sample across all shapes; the nearest
// actor is named separately, not assumed to have caused each refusal.
struct BladeChecks {
    u32 motion,history,speed,travel,inside,exit,rearm,cooling,repeat,refused,other;
    explicit BladeChecks(const melee::Core& x):
        motion(x.waitingMotion),history(x.noHistory),speed(x.tooSlow),travel(x.tooShort),
        inside(x.stillInside),exit(x.notOut),rearm(x.backTooSoon),cooling(x.cooling),
        repeat(x.sameStroke),refused(x.refusedStroke),other(x.otherTarget){}
    const char* reason(const melee::Core& x)const{
        if(x.waitingMotion!=motion)return "motion";
        if(x.noHistory!=history)return "no-history";
        if(x.tooSlow!=speed)return "speed";
        if(x.tooShort!=travel)return "travel";
        if(x.stillInside!=inside)return "inside";
        if(x.notOut!=exit)return "exit";
        if(x.backTooSoon!=rearm)return "rearm";
        if(x.sameStroke!=repeat)return "same-stroke";
        if(x.refusedStroke!=refused)return "refused-stroke";
        if(x.cooling!=cooling)return "cooldown";
        if(x.otherTarget!=other)return "other-target";
        return "not-proposed";
    }
};
struct BladeTraceLog {
    u64 stroke=0,start=0;unsigned seen=0;
    enum : unsigned { Opening=1, Near=2, Overlap=4, Proposal=8, Discard=16 };
    bool active(u64 pass,u64 time)const{
        return pass && pass==stroke && time>=start && time-start<=350;
    }
    bool take(u64 pass,u64 time,bool began,unsigned event) {
        if(!pass)return false;
        if(began && (pass!=stroke || time<start || time-start>350)){
            stroke=pass;start=time;seen=0;
        }
        if(!active(pass,time))return false;
        if(began)event|=Opening;
        if(!(event&~seen))return false;
        seen|=event;
        return true;
    }
};
static bool stageBlade(const melee::Cfg& rules,const melee::Target* tg,const int* idx,int nt,
                       u64 now,melee::V3 gd,melee::V3 tip,melee::V3 body,melee::V3 sv,
                       const float* guardW,const float* tipVel,bool tipVelOk,
                       int strikeKind,bool twoHands,u64 chargedMotion,float length) {
    auto& w=bladeQuery;
    if(!rules.rigidArc || !w.stamp.valid() || w.staged || nt<0 || nt>melee::shapeLimit)return false;
    w.time=now;w.datum=gd;w.tip=tip;w.body=body;w.speed=sv;w.rules=rules;w.charged=chargedMotion;
    w.stroke=physicalStroke.load();w.kind=strikeKind;w.two=twoHands;w.velocityOk=tipVelOk;
    memcpy(w.guard,guardW,sizeof w.guard);memcpy(w.velocity,tipVel,sizeof w.velocity);
    w.range.applyLimit(length,bladeCutCm);
    w.count=nt;
    for(int i=0;i<nt;++i){w.targets[i]=tg[i];w.index[i]=idx[i];w.generation[i]=regGen[idx[i]];}
    w.staged=true;
    return true;
}
static int judgeBlade(melee::Hit* h,int nh,u32 slow0,const melee::Target* tg,const int* idx,int nt,
                      u64 now,melee::V3 gd,melee::V3 tip,const float* guardW,const float* tipVel,bool tipVelOk,
                      int strikeKind,bool twoHands,u64 targetingLesson,bool woodenThrust,u64 chargedMotion,
                      float* hitPos,float* hitSpeed,const melee::Edge* edge,
                      const melee::Core* samplePath=nullptr,u64 sampleTime=0);
