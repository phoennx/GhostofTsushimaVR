// Same production motion detector, witness, guard openings, state machine
// and publication path. Stub only engine and tracker inputs.
namespace spare {
constexpr int NR=1;
static int *reg[]={&enemy};
static u32 regGen[]={9};
static std::atomic<int> t_tick{1},g_flatRender{0},g_gameCamView{0},g_cineCur{0},
    g_mythNoHits{0},g_mythStandoff{0},g_ghOn{0};
static int GetCurrentThreadId(){return 1;}
static int g_deflectFeedback=1,g_shieldBox=1,g_parOpenMs=4000,g_parOpenHits=2,pcPostDefMs=300;
static float hitHandMin=1.2f,hitHandShare=.35f,swingLungeMinSpeed=4;
static u64 clashAt=0,defAt=0;
static std::atomic<u64> g_defLast{0},g_mode16At{0};
static gdg::ParOpen g_parOpen{},g_parOpenOld{};
static atk::Intent intent{};
static atk::Cfg acfg{};
static combat_contact::BladePass physicalPass{};
static bool dodging=false,defending=false,resolved=false,claimed=false,step=false;
static bool alive(int*){return true;}
static bool dodgeProtected(u64){return dodging;}
static bool adultDefenseBlocks(int*,u64){return defending;}
static bool resolvedParryOpen(int*,u64){return resolved;}
static bool bladeClaimed(int,u64){return claimed;}
static bool bladeStepActive(){return step;}
static u64 ctFor(int*){return 0;}
static u64 lastNativeParry(int*,u64,u64){return 0;}
static bool shareRefuses(float hand,float closing,float ratio,float fast){return hand<closing*ratio && hand<fast;}
namespace eg {static bool perfect=false;static bool perfectOpen(int*,u64){return perfect;}}
namespace gtr {namespace r6 {
using ::publishShieldSpark;
using ::bfxLogOn;
static std::atomic<u64> guardWatchUntil{0};
static bool guardedWeaponPass(int,u64 stroke){return guardEffects.find({&enemy,186,stroke,0,9});}
}}
#include "../mod/src/shield_protected_game.inc"
static void run(){
    melee::Target t{};t.shield.slot=17;t.shield.item=123;t.shield.definition=456;
    t.id=melee::bodyOwnerId(0,9);
    melee::Hit h{};h.shieldSlot=17;h.target=t.id;h.shieldNormal={1,0,0};
    h.speed=4.f;h.at={-340000,42000,931};
    ksnd::acceptPosition=true;
    auto start=[&](unsigned hz=90,float v=4.f) {
        tick+=400;h.stroke=t.stroke=tick+10000;physicalPass.id=h.stroke;
        intent={};intent.motionAt=h.stroke;
        for(int k=0;k<atk::HN;++k){
            const auto dt=(1000*k+hz/2)/hz;
            intent.tp[k]={dt*v*.1f,0,0};intent.grip[k]={dt*v*.04f,0,0};
            intent.tms[k]=intent.lastNow=h.stroke+dt;
            ++intent.n;
            if(dt>=55)break;
        }
    };
    auto offer=[&](){protected_plate::offer(0,h,&t,1,{},intent.lastNow,tick);};
    auto drain=[](bool busy=false){protected_plate::drain(busy);};
    auto marked=[&](){return guardEffects.find({&enemy,186,h.stroke,0,9});};
    for(unsigned hz:{24,30,36,45,60,72,80,90,120,144,165,240}){
        const int w=writes,s=ksnd::sounds;
        start(hz);offer();offer();tick+=1000/hz;drain();drain();
        assert(writes==w+1 && ksnd::sounds==s+1 && !marked());
        assert(published.point[0]==-3400.f && published.normal[0]==1.f);
        output.worldSpark={};offer();drain();
        assert(writes==w+1 && ksnd::sounds==s+1);
    }
    const int w=writes,s=ksnd::sounds;
    start();offer();drain(true);offer();drain(); // another action owns this tick
    start(90,0);offer();drain();
    start(90,2.9f);h.speed=18;offer();drain();h.speed=4;
    start();h.shieldNormal={};offer();drain();h.shieldNormal={1,0,0};
    start();t.shieldPending=true;offer();drain();t.shieldPending=false;
    start();t.shield.item=0;offer();drain();t.shield.item=123;
    start();offer();++regGen[0];drain();--regGen[0];
    start();offer();reg[0]=&other;drain();reg[0]=&enemy;
    start();offer();++fp::rigEpoch;drain();--fp::rigEpoch;
    start();offer();++g_consumedLocalOrigin;drain();--g_consumedLocalOrigin;
    start();offer();tick+=86;drain();
    start();offer();guardEffects.confirm({&enemy,186,h.stroke,tick,9},tick,true);drain();
    start();offer();gtr::r6::guardWatchUntil=tick+1;drain();
    start();offer();protected_plate::clear();drain();
    start();offer();clashAt=tick;drain();
    start();offer();g_defLast=tick;drain();
    start();offer();gdg::parNote(g_parOpen,&enemy,1,tick);drain();g_parOpen={};
    start();gdg::parNote(g_parOpenOld,&enemy,2,tick);offer();drain();g_parOpenOld={};
    start();physicalPass.rearmed=true;offer();drain();physicalPass.rearmed=false;
    start();step=true;offer();drain();step=false;
    for(bool *block:{&dodging,&resolved,&eg::perfect,&claimed,&active,&defending,&g_playFlat}){
        start();offer();*block=true;drain();*block=false;
    }
    for(auto *flag:{&g_cineCur,&g_ghOn,&g_mythStandoff,&g_gameCamView,&g_flatRender}){
        start();offer();*flag=1;drain();*flag=0;
    }
    start();offer();fp::rigKind=634;drain();fp::rigKind=655;
    start();offer();t_tick=2;drain();t_tick=1;
    start();offer();output.worldSpark=published;output.worldSpark.issuedMs=tick;drain();
    output.worldSpark={};
    start();offer();
    {
        std::lock_guard<std::mutex> held(fp::contacts::worldSparkMutex);
        std::thread attempt([&]{drain();});attempt.join();
    }
    drain();
    assert(writes==w && ksnd::sounds==s);
    std::puts("PASS protected plates at 24-240 Hz, real motion, no guard reservation, defense priority, occupied or stale render mailbox");
}
static void sweptProjection(){
    // One metre from each eye to the front of the plate. Only the native
    // attachment lookup is stubbed. Use a common slab to isolate routing.
    ksnd::sweepProjection=true;
    melee::Cfg cfg{};cfg.sweepMs=1;cfg.rigidArc=true;cfg.oneTarget=0;cfg.contactCm=10;
    int contacts=0,projections=0;
    for(unsigned hz:{24,30,36,45,60,72,80,90,120,144,165,240})
    for(int slot:{17,18,56})
    for(auto source:{melee::Edge::Physical,melee::Edge::Fitted,melee::Edge::Published}){
        tick+=490;
        const int w=writes,s=ksnd::sounds;
        const u64 origin=tick+8452;
        melee::Target target{};
        target.id=melee::bodyOwnerId(0,9);target.reeval=target.reevalPass=true;
        target.a={100,0,25};target.b={100,0,170};target.r=26;
        target.shield={123,456,slot,{50,0,100},{{-1,0,0},{0,-1,0},{0,0,1}},{7,34,34}};
        target.stroke=physicalPass.id=origin;target.swingAt=tick;
        intent={};intent.motionAt=origin;
        melee::Core core{};
        for(int j=0;j<atk::HN;++j){
            const unsigned elapsed=(j*1000+hz/2)/hz;
            const float x=-35.f+2.1f*elapsed;
            melee::Edge e{{x,-65,100},{x,65,100}};
            e.source=source;
            intent.tp[j]=atk::v3(x,65,100);
            intent.grip[j]=atk::v3(x,-65,100);
            intent.tms[j]=intent.lastNow=origin+elapsed;
            ++intent.n;
            melee::Hit h{};
            if(!core.step(intent.lastNow,e.guard,e.tip,&target,1,cfg,&h,1,{},nullptr,0,&e))continue;
            assert(h.shieldSlot==slot);
            tick+=elapsed;
            core.rejectStroke(h.target,h.stroke,intent.lastNow);
            protected_plate::offer(0,h,&target,1,e.guard,intent.lastNow,tick);
            tick+=1000/hz;
            protected_plate::drain(false);
            ++contacts;
            break;
        }
        assert(writes==w+1 && ksnd::sounds==s+1 && published.normal[0]<-.99f);
        world_sparks::Burst b{};
        std::copy_n(published.point,3,b.at);std::copy_n(published.normal,3,b.away);
        b.power=published.power;b.seed=static_cast<u32>(published.id);
        float eyeU[2]{};
        for(int eye=0;eye<2;++eye){
            world_sparks::Camera c{};c.units=published.units;
            c.basis[2]=-100;c.basis[3]=-100;c.basis[7]=100;
            c.origin[0]=-57.f;c.origin[1]=b.at[1]*100;c.origin[2]=100;
            c.p[0]=eye?.032f:-.032f;
            c.fov[0]=c.fov[3]=-.8f;c.fov[1]=c.fov[2]=.8f;
            float y,scale,z;
            assert(world_sparks::ToImage(b.at,c,0,&eyeU[eye],&y,&scale,&z) && fabsf(z-1.f)<.002f);
            for(float age:{.0f,.008f,.022f,.047f,.1f}){
                world_sparks::Shown drawn{};
                assert(world_sparks::Project(b,age,c,1.f,1.f,&drawn) && drawn.strength);
                int visible=0;
                for(int p=0;p<world_sparks::kSparks;++p){
                    float pt[3],u=0,v=0,depth=0;
                    world_sparks::Place(b,p,age,pt);
                    if(world_sparks::ToImage(pt,c,0,&u,&v,&scale,&depth) &&
                       !world_spark_event::occluded(.1f,.1f,depth))++visible;
                }
                assert(visible>0);++projections;
            }
        }
        assert(eyeU[0]>eyeU[1]);
    }
    ksnd::sweepProjection=false;
    assert(contacts==108 && projections==1080);
    std::printf("PASS %d shield sweeps and %d projected bursts with plate depth occlusion\n",contacts,projections);
}
}
