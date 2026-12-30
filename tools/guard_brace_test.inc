// Same worker, immutable skeleton discovery, weak-owner checks and presentation
// code as the game. Addresses are in-process fixture buffers, never game data.
namespace braceTest {
using namespace guard_brace;
using namespace std;
static unsigned long long micros;
static u8 *actor;
static std::atomic<int> g_gameCamView{0},g_cineCur{0};
namespace afwt {static u64 us(){return micros;}}
namespace fp {
using namespace ::fp;
static int classId(u8 *en){return en==actor?14:0;}
static u8 *modelOf(u8 *e){return e;}
}
static bool safeCopy(void *out,const void *data,size_t n){std::memcpy(out,data,n);return true;}
static bool readable(const void*,size_t){return true;}
namespace part_view {
static Address effectiveDefinition(const Memory&,Address model){return model?0:0;}
}
static bool alive(u8 *en){return en==actor;}
static int observed;
static int phase(u8 *){return observed;}
static struct {GuardKey owner{};u8 *handle=nullptr;std::atomic<u8*> running{nullptr};} ownedBlocks[1];
using SRWLOCK=int;
#define SRWLOCK_INIT 0
static void AcquireSRWLockExclusive(int *lock){assert(!*lock);*lock=1;}
static void ReleaseSRWLockExclusive(int*lock){assert(*lock);*lock=0;}
static bool TryAcquireSRWLockExclusive(int *lock){AcquireSRWLockExclusive(lock);return true;}
#include "../mod/src/guard_brace_game.inc"
#undef SRWLOCK_INIT
constexpr int n=656;
struct Fixture {
    alignas(16) u8 entity[0xa00]{},definition[0x1a0]{},skeleton[0x100]{},rig[0x40]{},component[0x1650]{},job[0x100]{};
    alignas(16) float world[n+1][16]{},pose[n][16]{},base[n][16]{},previous[n][16]{};
    alignas(16) int16_t parents[n]{};
    death_fx::Hash hashes[n]{};
    template<class T>void put(u8 *base,unsigned off,T value){std::memcpy(base+off,&value,sizeof(T));}
    void init(){
        reset();reg[0]=actor=entity;
        put(entity,0x28,definition);put(entity,0x278,world);put(entity,0x280,n+1);
        put(entity,0x9c8,component);put(component,0x28,entity);put(component,0x500,-1);
        put(component,0x10B0,-1);
        put(entity,0x508,pose);put(entity,0x510,n);put(entity,0x520,previous);put(entity,0x528,n);
        put(job,0xa8,pose);put(definition,0x190,skeleton);put(skeleton,0x18,rig);
        put(skeleton,0xea,uint16_t(n));put(skeleton,0x48,parents);put(rig,0x18,n);put(rig,0x20,hashes);
        parents[0]=-1;
        for(int j=0;j<n;++j){for(int l=0;l<4;++l)base[j][5*l]=1;}
        for(int i=0;i<2;++i){
            const int a=i?568:533;const float sign=i?-1.f:1.f;
            hashes[a]=death_fx::name(i?"r_arm":"l_arm");
            hashes[a+5]=death_fx::name(i?"r_forearm":"l_forearm");
            hashes[a+11]=death_fx::name(i?"r_hand":"l_hand");
            // Topology verified on both 656-joint enemies, with model-space
            // positions supplied by the test. Joint 571 is a shoulder helper,
            // not the right elbow. 573 is the named forearm.
            constexpr int link[]={-1,0,1,2,3,0,5,6,7,5,5,5,11};
            for(int j=0;j<13;++j)parents[a+j]=int16_t(a+link[j]);
            base[a][13]=20*sign;base[a][14]=145;
            base[a+5][12]=14;base[a+5][13]=34*sign;base[a+5][14]=120;
            base[a+11][12]=35;base[a+11][13]=9*sign;base[a+11][14]=130;
        }
        parents[648]=579;
        std::memcpy(pose,base,sizeof base);micros=startMs*1000;
        observed=0;
    }
    void frame(unsigned dt,bool active=false){
        micros=(startMs+dt)*1000;
        std::memcpy(pose,base,sizeof base);
        if(active)pose[579][12]+=dt*.2f;
        brace::service(startMs+dt);brace::render(entity,job);
        for(int j=0;j<n;++j){
            if((j<533||j>=544)&&(j<568||j>=579)&&!(active && j==579))
                assert(!std::memcmp(pose[j],base[j],64));
            for(int k=0;k<16;++k)assert(world[j][k]==0&&previous[j][k]==0);
        }
        assert(!std::memcmp(pose[533]+12,base[533]+12,12));
        assert(!std::memcmp(pose[568]+12,base[568]+12,12));
    }
};
static void run(){
    reset();::brace::scheduleCount=0;
    struct Contact{u64 tickMs,stroke,wait;};
    const Contact series[]={{373732531,373737053,15},{373871062,373875576,16},
                            {373871343,373876011,32},{373871656,373876384,15}};
    for(const auto &c:series){
        state[0].attacking=true;
        request(0,c.stroke,c.tickMs,c.tickMs);tick(c.tickMs+c.wait);
        assert(::brace::lastIntent==Intent::Windup && !state[0].attempts);
    }
    assert(::brace::scheduleCount==4);
    reset();state[0].attacking=true;
    request(0,555,startMs,startMs);observe(0,startMs+15);tick(startMs+16);
    assert(::brace::scheduleCount==4); // native receipt beats wind-up
    static Fixture f;
    for(int mode=0;mode<12;++mode){
        f.init();auto &r=responses[0];const auto key=contact(0,611,startMs);
        assert(r.start(key,startMs));
        if(mode!=0){
            f.put(f.component,0x10B0,1);f.put(f.component,0x10B8,fp::heroPtr());
            f.put(f.component,0x10D0,f.definition);f.put(f.component,0x1644,25u);
            r.note(contact(0,0,0),startMs,{f.component,fp::heroPtr(),f.definition,123,25});
            assert(r.step(startMs)==guard_response::Step::Native);
        }
        brace::schedule(0,key,Intent::Passive,startMs);
        assert(brace::watching);f.frame(20,mode==2);
        assert(!std::memcmp(f.pose[573],f.base[573],64));
        if(mode==3)f.put(f.component,0x500,2); // no phase() notification
        if(mode==4)f.put(f.component,0x10B8,f.entity);
        if(mode==5)f.put(f.component,0x1644,26u);
        if(mode==6)f.put(f.component,0x10D0,f.rig);
        if(mode==7)f.put(f.component,0x10B0,-1);
        if(mode==8)r.newDefence();
        if(mode==9)f.put(f.component,0x500,1);
        if(mode==10)f.put(f.component,0x28,f.rig);
        if(mode==11)r.start(contact(0,612,startMs+25),startMs+25);
        f.frame(60,mode==2);f.frame(90,mode==2);
        const bool moved=std::memcmp(f.pose[573],f.base[573],64)!=0;
        assert(moved==(mode<2)); // only a proven idle or frozen guard
        assert(brace::watching==(mode<3));
        brace::service(startMs+300);
    }
    for(unsigned hz:{30,36,45,60,72,80,90,100,120,144,165})for(int mode=0;mode<4;++mode){
        f.init();const auto k=contact(0,50,startMs);
        observed=1;
        assert(brace::attack(actor)==0); // cache is stale, live interaction idle
        f.put(f.component,0x500,2);assert(brace::attack(actor)==2);
        observed=mode==0?1:0;f.put(f.component,0x500,observed?1:-1);
        brace::schedule(0,k,mode==0?Intent::Windup:mode==1?Intent::Missing:Intent::Monitor,startMs);
        assert(brace::watching);
        float peak=0;
        for(int frame=1;frame*1000/hz<245;++frame){
            f.frame(frame*1000/hz,mode==3);
            const float *a=f.pose[573]+12,*b=f.base[573]+12;
            const float v[]={a[0]-b[0],a[1]-b[1],a[2]-b[2]};
            peak=fmaxf(peak,fbik::len3f(v));
        }
        brace::service(startMs+265);
        assert(!brace::watching);
        if(mode==3)assert(peak==0);else assert(peak>5 && peak<8.1f);
    }
    f.init();brace::schedule(0,contact(0,10,startMs),Intent::Missing,startMs);
    f.frame(10);f.frame(56);
    float drawn[16];std::memcpy(drawn,f.pose[573],64);
    for(int repeat=0;repeat<16;++repeat)brace::render(actor,f.job);
    assert(!std::memcmp(drawn,f.pose[573],64));
    micros=(startMs+165)*1000;brace::render(actor,f.job);
    assert(!std::memcmp(f.base,f.pose,sizeof f.pose)); // stale buffer unwound once
    brace::service(startMs+250);
    f.init();brace::schedule(0,contact(0,10,startMs),Intent::Monitor,startMs);
    f.frame(60);f.frame(80);
    assert(std::memcmp(f.pose[573],f.base[573],64));
    f.frame(100,true);f.frame(135,true);
    assert(!std::memcmp(f.pose[573],f.base[573],64));
    brace::service(startMs+250);
    for(int i=0;i<7;++i){
        f.init();brace::schedule(0,contact(0,11,startMs),Intent::Missing,startMs);
        f.frame(12);
        if(i==0)++regGen[0];
        if(i==1)reg[0]=&actors[1];
        if(i==2)++fp::rigEpoch;
        if(i==3)state[0].broken=true;
        if(i==4)third=true;
        if(i==5)cinematic=true;
        if(i==6){observed=2;f.put(f.component,0x500,2);}
        f.frame(60);assert(!std::memcmp(f.base,f.pose,sizeof f.pose)&&!brace::watching);
    }
    reset();
    std::puts("PASS four cancelled guard requests, stale phase, exact actor arm brace, native suppression, locked wrists/weapon, world and history intact at 30-165 Hz");
}
}
