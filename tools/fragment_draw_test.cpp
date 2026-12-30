// In-process simulation of the synchronous binder/draw pair. Dummy POD
// objects only. No game, archive, GPU, headset, MinHook or simulator.
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../mod/src/headwear_motion.h"
#include "../mod/src/fragment_runtime.h"
#include "../mod/src/fragment_motion.h"
namespace {
using Byte=unsigned char;
static std::vector<Byte> image(0x2100000);
static Byte* g_base=image.data();
constexpr unsigned RVA_FRAMECTR=0x100,RVA_CAMA=0x110;
static std::atomic<unsigned> g_renderEpoch{7};
static std::atomic<int> g_zPhase{-1};
static bool g_playFlat=false;
static std::atomic<bool> g_flatRender{false};
static struct {int xr=4;}g_cfg;
static bool safeCopy(void* to,const void* from,size_t n){
    if(uintptr_t(from)<65536||!to)return false;
    memcpy(to,from,n);return true;
}
static void logf(const char*,...){}
static uint32_t frame=16;
static uint32_t frameCtr(){return frame;}
static unsigned checks=0;
#define CHECK(X) do {++checks;if(!(X)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#X);std::exit(1);}}while(false)
static void word(void* p,unsigned n,unsigned value){memcpy((Byte*)p+n,&value,4);}
static void half(void* p,unsigned n,int value){int16_t v=int16_t(value);memcpy((Byte*)p+n,&v,2);}
static void ptr(void* p,unsigned n,const void* value){memcpy((Byte*)p+n,&value,8);}
static uint32_t get(const void* p,unsigned n){uint32_t v;memcpy(&v,(const Byte*)p+n,4);return v;}
static Byte* link(const void* p,unsigned n){Byte* v;memcpy(&v,(const Byte*)p+n,8);return v;}
alignas(16) static Byte player[32]{};
}
namespace fp {
    static Byte* heroPtr(){return player;}
    static std::atomic<uint64_t> rigEpoch{341};
}
namespace taa {
    static Byte*(*oFalloc)(Byte*,uint64_t)=nullptr;
}
#include "../mod/src/fragment_draw.inc"

namespace {
using namespace part_view;
static constexpr int n=637;
alignas(16) static Byte actor[0x5000],def[0x800],def2[0x800],owner[40],data[56],skel[0x100],names[64],model[0x800],linkage[0x800],inversePtr[0x100];
alignas(16) static Byte binding[0x100],parts[128],mesh[0xc0],record[0x40],native[0x80],rows[1024],handle[0x20],extra[0x120],renderer[0x200],ctx[0x24a0],cam[0x600],bank[0x80000],bank2[0x80000];
alignas(16) static Byte buffers[64][0x50];
alignas(16) static Byte groups[0xd0],groupSet[32],groupsDef[32],sim[0xe0];
static uint8_t weights[4]{};
static int16_t jnt[4]{4,-1,-1,-1};
static unsigned uploads=0,calls=0,commits=0,descriptors=0,retires=0,slot=0x22b0;
static bool failUpload=false,failConstants=false,badDescriptor=false,whole=false;
static uint32_t seenIds[2]{};
static Row ib[n];
static WorldPose pose[n+1];
static int16_t parent[n];
static uint64_t namesTable[n];
static uint64_t key=name("synthetic_skin");
static Address device(){return Address(g_base+GV_RVA(0x1cdf6f0));}
static Byte* arena(){return (Byte*)device()+0x190;}
static Byte* bankBase(){return link((Byte*)allocator(),0x20+8*get((Byte*)allocator(),0x40));}
static void* init(void* h,unsigned flags){
    CHECK(flags==8);word(h,0x14,~0u);word(h,0x18,~0u);return h;
}
static void upload(void* h,const void* p,unsigned stride,unsigned count,unsigned flags){
    CHECK(flags==12&&p&&count&&(stride==48||stride==2));
    auto* b=buffers[uploads++%64];
    word(b,0x38,count);word(b,0x3c,stride);
    word(h,0x1c,0x100);ptr(h,0,failUpload?nullptr:b);
    if(stride==2){
        CHECK(count==3);auto* v=static_cast<const uint16_t*>(p);
        CHECK(v[0]==0||v[0]==3);CHECK(v[2]==v[0]+2);
    } else {
        CHECK(count==n||count==n+1);
        CHECK(part_view::finite(static_cast<const Row*>(p)[0]));
    }
}
static void retire(void* p){++retires;memset(p,0xcc,32);}
static int descriptor(void* h){
    ++descriptors;CHECK(link(h,0));const int x=int(get(arena(),0xa0));word(arena(),0xa0,x+1);
    return badDescriptor?0:x;
}
static void commit(void* ren,void* c){
    CHECK(ren==renderer&&c==ctx);
    ++commits;
    const unsigned i=get(ctx,slot);
    CHECK(i<sizeof bank-0x94);
    CHECK((commits&1)?i!=0x100:i==0x100);
}
static Byte* alloc(Byte* base,uint64_t bytes){
    CHECK(base==(Byte*)device()&&bytes==0x94);
    if(failConstants)return nullptr;
    auto* a=(Byte*)allocator();const unsigned cursor=0x30+4*get(a,0x40);
    unsigned pos=get(a,cursor);word(a,cursor,pos+0xa0);return bankBase()+pos;
}
static void original(void* ren,void* c,void* object){
    CHECK(ren==renderer&&c==ctx);++calls;
    const unsigned k=get(ctx,slot);auto* block=bankBase()+k;
    CHECK(link(object,0x10)==binding&&link(object,0x20)==extra);
    auto* ma=link(link(object,0x18),0);
    CHECK(get(ma,0x50)==uint32_t(key)&&link(ma,0x68)==handle);
    if(!whole){
        CHECK(object!=record&&ma!=mesh&&get(ma,0x98)==3);
        CHECK(get(link(ma,0x78),0x3c)==2&&get(link(ma,0x78),0x38)==3);
    }else CHECK(object==record&&ma==mesh);
    if(k==0x100){CHECK(!whole&&get(block,0x14)==101);return;}
    CHECK(get(block,0x14)>=65536&&get(block,4)==731);
    seenIds[0]=get(block,0x14);seenIds[1]=get(block,0x54);
    if(block[0]&2){
        CHECK(seenIds[1]>=65536);
        CHECK(get(block,0x64)==0x3f800000&&get(block,0x70)==0);
    }
}
static void setPose(int i,Hash key,V3 at,int p=0){
    namesTable[i]=key;parent[i]=int16_t(p);
    auto* a=pose[i+1].m;
    a[0]=a[5]=a[10]=a[15]=1;a[12]=at.x;a[13]=at.y;a[14]=at.z;
    ib[i].m[0]=ib[i].m[5]=ib[i].m[10]=1;
}
static void setup(){
    using namespace part_view;
    engine={init,upload,retire,descriptor,commit};
    taa::oFalloc=alloc;
    word(g_base,RVA_FRAMECTR,8);ptr(g_base,RVA_CAMA,cam);word(g_base,gpuLayout.clock,2000);
    g_base[gpuLayout.preference]=1;
    word((Byte*)device(),0x178,4);
    word(arena(),12,0x30000);word(arena(),0xa0,65536);word(arena(),0xa4,65536);word(arena(),0xa8,65536);
    auto* a=(Byte*)allocator();
    ptr(a,0x20,bank);ptr(a,0x28,bank2);
    word(a,0x30,0x200);word(a,0x34,0x200);word(a,0x40,0);word(a,0x44,sizeof bank);word(a,0x48,16);
    bank[0x100]=3;word(bank,0x104,731);word(bank,0x114,101);word(bank,0x154,102);
    word(bank,0x170,0xdeadbeef);memcpy(bank2,bank,sizeof bank);
    word(renderer,0x158,1);word(ctx,0x22b0,0x100);word(ctx,0x2390,0x100);
    ptr(actor,0x28,def2);word(actor,0x3dfc,3);
    ptr(model,0x2e8,binding);ptr(model,0x278,pose);word(model,0x280,n+1);ptr(model,0x2f8,linkage);
    ptr(linkage,0x660,inversePtr);ptr(inversePtr,0xa8,ib);
    ptr(model,0x508,rows);word(model,0x510,n);
    ptr(binding,8,native);ptr(binding,0x20,model+0x500);ptr(binding,0x48,def+0xa0);
    ptr(binding,0x68,model);ptr(binding,0x70,parts);half(binding,0x90,n);half(binding,0x92,n+1);
    word(binding,0x18,8);ptr(native,0,rows);ptr(native,8,handle);word(native,0x50,8);
    ptr(record,0x10,binding);ptr(record,0x18,parts);ptr(record,0x20,extra);
    ptr(def,0x30,owner);ptr(owner,0,data);ptr(owner,8,def);
    Hash label=name("bandit"),root=name("c_root");memcpy(def+0x18,&root,8);memcpy(data+0x18,&label,8);
    word(def,0xa8,1);ptr(def,0x190,skel);ptr(skel,0x18,names);half(skel,0xea,n);
    ptr(skel,0x48,parent);word(names,0x18,n);ptr(names,0x20,namesTable);
    ptr(parts,0,mesh);half(parts,0x16,-1);memcpy(mesh+0x50,&key,8);word(mesh,0x98,6);ptr(mesh,0x68,handle);
    ptr(linkage,0x6a0,groupSet);ptr(groupSet+8,0,groups);ptr(groupSet,0,groupsDef);
    word(groupsDef,8,1);ptr(binding,0x78,groups);ptr(groups,0x10,sim);word(groups,0x9c,n);word(sim,0,1);
    ptr(sim,0xb8,jnt);ptr(sim,0xc0,weights);
    for(int i=0;i<n;++i)setPose(i,1000+i,{0,0,80});
    setPose(0,root,{0,0,0},-1);setPose(1,name("c_neck"),{0,0,148});
    setPose(2,name("c_head"),{0,0,164},1);
    for(int k:{0,1}){
        const int s=k?12:3;const float t=k?1.f:-1.f;
        setPose(s,name(k?"r_arm":"l_arm"),{17*t,0,140});
        setPose(s+1,name(k?"r_forearm":"l_forearm"),{45*t,0,140},s);
        setPose(s+2,name(k?"r_hand":"l_hand"),{70*t,0,140},s+1);
        setPose(s+3,name(k?"r_handmiddle1":"l_handmiddle1"),{78*t,0,140},s+2);
        setPose(s+4,name(k?"r_upleg":"l_upleg"),{11*t,0,91});
        setPose(s+5,name(k?"r_leg":"l_leg"),{11*t,0,49},s+4);
        setPose(s+6,name(k?"r_foot":"l_foot"),{11*t,0,10},s+5);
        setPose(s+7,name(k?"r_ball":"l_ball"),{11*t,14,7},s+6);
    }
    installed=true;
}
struct Reader {
    int where=0;bool all=false;
    bool read(Hash id,part_assets::Mesh& mesh){
        mesh={};mesh.key=id;
        mesh.indices={0,1,2,3,4,5};mesh.vertices.resize(6);
        for(int j=0;j<6;++j)mesh.vertices[j]={{int16_t(j<3&&!all?0:where),-1,-1,-1},{255,0,0,0}};
        return true;
    }
};
static Ref task(Part part,bool entire=false,bool cloth=false){
    Rig r{};CHECK(r.load(readOnly,Address(def),Address(model)));
    const int index=r.find(jointName(part));CHECK(index>0);
    V3 at;CHECK(r.point(readOnly,index,at));
    Match hit{part,0,9,at,{1,0,0}};
    auto p=std::make_shared<Job>();
    Victim v{Address(actor),Address(def2),Address(player),fp::rigEpoch.load(),44};
    CHECK(p->collect(readOnly,Address(model),1,v,hit));
    CHECK(p->effective==Address(def)&&p->marker.victim.definition==Address(def2));
    Reader reader{cloth?-2:index,entire};
    CHECK(p->data.build(std::move(p->batch),reader,[](){return true;}));
    CHECK(p->freeze());CHECK(p->data.sections.size()==1);
    CHECK(p->snap.size()==unsigned(cloth?n+1:n));
    p->state=Job::Prepared;return p;
}
static void activate(const Ref& p){
    CHECK(p->refresh(readOnly));
    jobs[0]=p;pendingViews=liveCount=1;CHECK(publish(0,p,int(get(g_base,gpuLayout.clock))));
}
static bool tryDraw(){
    return draw(renderer,ctx,record,original);
}
static void bindOnce(){
    headwear_motion::Guard guard;
    auto& capture=headwear_motion::capture;
    capture.armed=true;
    capture.observe(bankBase()+0x100,0x94,true,GV_RVA(0xaad640));
    const auto idx=interested(binding,parts,mesh,extra,true);
    CHECK(idx==0);
    finish(idx,ctx,renderer,binding,extra,parts,mesh);
    CHECK(bound.block==bankBase()+0x100);
}
static void frameCase(const Ref& p){
    unsigned char initial[0x94];memcpy(initial,bankBase()+0x100,sizeof initial);
    const auto a=calls,b=commits;
    bindOnce();
    CHECK(tryDraw());
    CHECK(calls==a+(whole?1u:2u)&&commits==b+2);
    CHECK(!memcmp(initial,bankBase()+0x100,sizeof initial));
    CHECK(get(ctx,slot)==0x100&&link(record,0x18)==parts&&link(parts,0)==mesh&&get(mesh,0x98)==6);
    CHECK(!p->cancelled.load()&&p->draws.load()>0);
    CHECK(uploads==retires);
}
static void coverage(){
    Rig r{};CHECK(r.load(readOnly,Address(def),Address(model)));
    auto spans=r.snapshot(readOnly,true);CHECK(spans.count==15);
    auto native=r.snapshot(readOnly);CHECK(native.count==5);
    unsigned got=0;for(unsigned j=0;j<spans.count;++j)got|=mask(spans.spans[j].part);
    CHECK(got==(1u<<regions)-1);
    for(unsigned i=1;i<=regions;++i){
        auto p=task(Part(i));activate(p);
        CHECK(p->data.tree.bones.child[p->data.tree.bones.joint]);
        const auto& f=p->snap.frozen.flight;
        const auto rest=f.sample(1.75f,{}),later=f.sample(5.f,{});
        CHECK(len(sub(rest.t,later.t))<.0001f);
        for(unsigned hz:{30,36,45,60,72,80,90,100,120,144,165,240}){
            for(unsigned tick=0;tick<hz*2;++tick){
                const float t=float(tick)/hz;
                auto l=f.sample(t,{-3,0,0}),right=f.sample(t,{3,0,0});
                CHECK(valid(l.t)&&valid(right.t));
                CHECK(fabsf(l.t.x-right.t.x-6.f)<.001f&&l.t.y==right.t.y&&l.t.z==right.t.z);
                CHECK(!memcmp(&l.orientation,&right.orientation,sizeof(l.orientation)));
            }
        }
        frameCase(p);reset();
        CHECK(p->cancelled.load()&&!tryDraw()&&!pendingViews.load()&&!filter[0]);
    }
}
static void render(){
    auto p=task(Part::LeftArm);
    word(model,0x280,n);CHECK(!p->refresh(readOnly));word(model,0x280,n+1);
    const auto oldZ=p->marker.at.z;
    const auto oldRows=p->gpu.rows.data();
    for(int j=3;j<=6;++j)pose[j+1].m[14]-=17.f;
    activate(p);
    CHECK(p->marker.at.z==oldZ-17.f && p->snap.frozen.flight.anchor.z==oldZ-17.f);
    CHECK(oldRows==p->gpu.rows.data());
    for(int j=3;j<=6;++j)pose[j+1].m[14]+=17.f;
    CHECK(!p->refresh(readOnly));
    CHECK(p->gpu.firstVisible<0 && p->firstDrawMs.load()==invalid);
    CHECK(interested(model,parts,mesh,extra,true)==invalid);
    CHECK(interested(binding,parts,mesh,extra,false)==invalid);
    for(Byte flag:{2,16}){extra[0]=flag;CHECK(interested(binding,parts,mesh,extra,true)==invalid);}
    extra[0]=0;
    g_zPhase=0;++frame;word(g_base,gpuLayout.clock,2030);frameCase(p);
    const float t0=p->gpu.eye[1].elapsed;
    CHECK(t0==0.f && p->gpu.firstVisible==2030 && p->firstDrawMs.load()!=invalid);
    g_zPhase=1;++frame;word(g_base,gpuLayout.clock,2046);frameCase(p);
    CHECK(t0==p->gpu.eye[2].elapsed);
    // A different camera origin in the same eye may require a fresh upload.
    const float dx=1.f;memcpy(cam+0x550,&dx,4);word(g_base,gpuLayout.clock,2050);
    frameCase(p);CHECK(t0==p->gpu.eye[2].elapsed);
    word(cam,0x550,0);
    for(int phase:{0,1,-1}){
        g_zPhase=phase;
        for(int flags:{1,2,3}) {
            slot=flags&1?0x22b0:0x2390;
            word(renderer,0x158,flags);
            ++frame;word(g_base,gpuLayout.clock,2000+frame*6);
            camera(Address(cam),0);
            frameCase(p);unsigned before=uploads;frameCase(p);CHECK(before==uploads);
            if(flags==1)CHECK((seenIds[0]==seenIds[1])==(phase<0));
        }
    }
    CHECK(seenIds[0]!=seenIds[1]);
    word((Byte*)device(),0x178,5);CHECK(!tryDraw());
    word((Byte*)allocator(),0x40,1);frameCase(p);
    const auto base=calls;
    ++frame;bindOnce();++g_renderEpoch;CHECK(!tryDraw());--g_renderEpoch;
    ++fp::rigEpoch;CHECK(!tryDraw());--fp::rigEpoch;
    word(actor,0x3dfc,2);CHECK(!tryDraw());word(actor,0x3dfc,3);
    word(actor,0x1974,0x3f800000);CHECK(!tryDraw());word(actor,0x1974,0);
    ptr(binding,0x68,player);CHECK(!tryDraw());ptr(binding,0x68,model);
    ptr(binding,0x70,parts+32);CHECK(!tryDraw());ptr(binding,0x70,parts);
    g_base[gpuLayout.preference]=0;CHECK(!tryDraw());g_base[gpuLayout.preference]=1;
    ++frame;CHECK(!tryDraw());bindOnce();
    word(native,0x50,6);CHECK(!tryDraw());word(native,0x50,8);
    word(ctx,slot,0x120);CHECK(!tryDraw());word(ctx,slot,0x100);
    word((Byte*)allocator(),0x44,0x1200);CHECK(!tryDraw());word((Byte*)allocator(),0x44,sizeof bank);
    unsigned next=get(arena(),0xa0);
    word(arena(),0xa0,0x20000);CHECK(!tryDraw());word(arena(),0xa0,next);
    camera(Address(cam),0);
    const auto last=p->gpu.eye[1].frame;
    failUpload=true;CHECK(!tryDraw());failUpload=false;
    badDescriptor=true;CHECK(!tryDraw());badDescriptor=false;
    failConstants=true;CHECK(!tryDraw());failConstants=false;
    CHECK(p->gpu.eye[1].frame==last);
    CHECK(calls==base&&get(ctx,slot)==0x100);
    frameCase(p);
    reset();CHECK(!tryDraw());
    whole=true;auto q=task(Part::RightThigh,true);activate(q);frameCase(q);reset();whole=false;
    half(parts,0x16,0);jnt[0]=4;word(bankBase(),0x110,n);
    auto cloth=task(Part::Left,false,true);activate(cloth);frameCase(cloth);
    word(bankBase(),0x110,n-1);CHECK(!tryDraw());word(bankBase(),0x110,n);
    half(binding,0x92,n);CHECK(!tryDraw());half(binding,0x92,n+1);
    ptr(groups,0x10,native);CHECK(!tryDraw());ptr(groups,0x10,sim);
    frameCase(cloth);reset();
}
}
static void verifyLaunch(){
    using namespace part_view;
    const auto hand=death_fx::launch(Part::LeftHand,{0,1,0},12.f);
    const auto leg=death_fx::launch(Part::RightThigh,{0,1,0},12.f);
    CHECK(hand.velocity.y>leg.velocity.y && leg.velocity.y>115.f);
    CHECK(hand.spin.x<0.f && hand.velocity.z>55.f);
    CHECK(!death_fx::launch(Part::None,{0,1,0},12.f).turn);
    CHECK(!death_fx::launch(Part::Left,{0,NAN,0},12.f).turn);
    CHECK(!death_fx::launch(Part::Left,{0,1,0},NAN).turn);
    Flight f;
    const V3 start{5,2,167},tip{20,13,101},bend{4,8,137};
    const V3 cut{1,0,0};
    CHECK(f.init(start,tip,bend,cut,12.f,0.f,Part::RightArm));
    const auto takeoff=f.sample(0.f,{});
    CHECK(len(sub(takeoff.t,start))<.0001f);
    const auto air=f.sample(.125f,{});
    const auto center=add(air.t,air.relative(f.center));
    const auto expected=add(add(start,f.center),mul(death_fx::launch(Part::RightArm,cut,12).velocity,.125f));
    CHECK(fabsf(center.x-expected.x)<.02f && fabsf(center.y-expected.y)<.02f);
    CHECK(fabsf(center.z-expected.z+.5f*981.f*.125f*.125f)<.03f);
    CHECK(len(sub(air.t,sub(center,f.center)))>1.f);
    for(unsigned n=1;n<=regions;++n)for(float speed:{4.5f,12.f,25.f,55.f})
    for(auto dir:{V3{0,0,-1},V3{1,0,0},V3{-.7f,0,.7f},V3{0,0,1},V3{.2f,.6f,-.8f}}){
        const auto m=death_fx::launch(Part(n),dir,speed);
        CHECK(m.velocity.z<=196.f && m.velocity.z>=-100.f);
        CHECK(len(m.velocity)<=267.f && m.turn<=8.75f);
        CHECK(f.init(start,tip,bend,dir,speed,0.f,Part(n)));
        float priorClear=500;
        for(unsigned frame=0;frame<346;++frame){
            const auto pose=f.sample(float(frame)/193.f,{});
            CHECK(valid(pose.t));
            const auto edge=pose.relative(sub(tip,start));
            CHECK(fabsf(len(edge)-len(sub(tip,start)))<.001f);
            const float low=pose.t.z+fminf(0.f,fminf(edge.z,pose.relative(sub(bend,start)).z));
            const float clear=low-f.floor-f.radius;
            CHECK(clear>-.001f);
            if(frame>300)CHECK(fabsf(priorClear-clear)<.45f);
            priorClear=clear;
        }
        const auto rest=f.sample(1.75f,{}),late=f.sample(2.25f,{});
        CHECK(len(sub(rest.t,late.t))<.001f);
        CHECK(priorClear<.35f);
        CHECK(len(sub(rest.t,start))<400.f);
    }
}
int main(){
    verifyLaunch();
    setup();coverage();render();
    CHECK(timing::pieces.load()>0 && timing::splits.load()<=timing::pieces.load());
    logCosts();
    CHECK(timing::pieces.load()==0 && timing::splits.load()==0);
    CHECK(!timing::drawing.take().count);
    std::printf("Part draw: %u checks passed, %u transient uploads, %u draws\n",checks,uploads,calls);
}
