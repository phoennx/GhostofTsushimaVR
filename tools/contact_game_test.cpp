#include <atomic>
#include <cassert>
#include <cstdio>
#include "../mod/src/contact_avatar.h"
#include "../mod/src/attack.h"
#include "../mod/src/contact_control.h"
#include "../mod/src/contact_items.h"
#include "../mod/src/avatar_rig.h"
#include "../mod/src/katana_gadget.h"
#include "../mod/src/scabbard_mount.h"
#include "../mod/src/scabbard_scene_link.h"
#include "../mod/src/scabbard_contact_game.h"
#include "../mod/src/contact_stereo.h"
#include "../mod/src/defense_recoil.h"
#include "../mod/src/scenery_strike.h"
#include "../mod/src/scenery_probe.h"
#include "../mod/src/scenery_recipient.h"
static defense_recoil::Mailbox g_defenseRecoil;
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
static bool g_playFlat=false;static float g_armBodyA=0;
static std::atomic<int> g_katanaOnHip{-1};
static struct {float unitsPerM=100;}g_cfg;
static u64 clockMs=1000;static u64 GetTickCount64(){return clockMs;}
static u64 fineNs=0;static u32 frameOffset=0;
static u64 sampleNs(){return clockMs*1000000+fineNs;}
static u32 frameCtr(){return u32(clockMs)+frameOffset;}
#include "../mod/src/sword.h"
namespace bow {enum {A_NONE,A_HAND,A_NOCKED};}
namespace contact_sound { static void publish(int,const contact_feedback::ImpactSound&,u64){} }
namespace vrin {
static std::atomic<int> bowHeld{0},bowArrowSt{bow::A_NONE},thrHeld[2]{};
struct Feedback{bool enabled=false,valid=false;unsigned count=0;u64 epoch=0;};
static Feedback feedback[2];static unsigned calls=0;
static contact_feedback::BatchGate impactGate[2];static contact_feedback::Pulse lastImpact[2];
static void contactFeedbackFrame(int side,u64 now,u64 epoch,bool enabled,bool valid,const contact_feedback::Contact *points,unsigned count,u64 poseTimeNs=0,void (*onImpact)(int,const contact_feedback::ImpactSound&,u64)=nullptr){
    contact_feedback::ImpactSound onset;
    lastImpact[side]=impactGate[side].stepAt(poseTimeNs?poseTimeNs:now*1000000ull,epoch,enabled,valid,points,count,1.f,&onset);
    if (onImpact && onset.surface) onImpact(side,onset,now);
    feedback[side]={enabled,valid,count,epoch};++calls;
}
}
namespace fp {
static float jobTurnNow=0.f;
static constexpr int count=21;
alignas(16) static u8 node[0x200]{};
static float pose[count*16]{};
static int16_t parents[655]{-1,0,1,2,3,0,5,6,7,0,9,10,0,12,13,4,15,8,17,0,0};
static fbik::Arm armsD[2];static fbik::Leg legsD[2];static fing::Hand fingD[2];
static std::atomic<int> armsReady{1},legsReady{1},parState{1},fingState{1};
static std::atomic<float> gateW{0},armW[2]{{1.f},{1.f}};
static bool armSolvedJob[2]{true,true};static bool activity=false;static std::atomic<u64> rigEpoch{1};static std::atomic<int> rigKind{655};
static bool activityBody(){return activity;}static u8 *heroPtr(){return node;}
static avatar_rig::Owner rigOwner(const u8 *p,int n){return {(uintptr_t)p,rigEpoch,n};}
static katana_gadget::Shared katanaShared;
static std::atomic<u64> g_simTicks{1};static std::atomic<int> homeOk{1};static fing::Aff homeX{};
struct SwordPub {bool carrySheath=false,looseBlade=false; uint64_t carrySerial=0; fing::Aff carriedRail{}; avatar_rig::Owner owner;int state=0,twoHand=0,gameBlade=637;float holdW[2]{},twoW=0;
    bool contactGrip[2]{}; int joint=-1,blade=-1,mouthLok=0;float mouthL[3]{},contactRailL[3]{};
    contact_items::SwordDimensions contactSword{};};
static SwordPub published;
static contact_items::Publication contactItems;
namespace bstr {static unsigned calls=0;static float point[3]{};
static void publish(const u8*,const float *p){++calls;memcpy(point,p,12);}}
static bool publishSword=true;
static int swordSnapshot(SwordPub &out){if(!publishSword)return -1;out=published;return 0;}
#include "../mod/src/contact_game.inc"
static constexpr int JOINT_CAP=1024;
static std::atomic<int> g_freezeNow{0},g_zPhase{-1};
#include "../mod/src/contact_stereo_game.inc"
#include "../mod/src/defense_recoil_game.inc"
static bool applyContact(u8 *nd,float *pose,int count,u32 epoch,bool transition){
    return contacts::applyAt(nd,pose,count,epoch,transition,sampleNs());
}
static void initialize(){
    const contact_constraints::V at[count]={{0,0,100},{0,20,150},{0,30,150},{35,30,130},{65,30,120},
        {0,-20,150},{0,-30,150},{35,-30,130},{65,-30,120},
        {0,15,95},{10,15,50},{0,15,5},{0,-15,95},{10,-15,50},{0,-15,5},
        {70,30,120},{73,30,120},{70,-30,120},{73,-30,120},{0,0,175},{500,0,200}};
    for(int j=0;j<count;++j){for(int k=0;k<4;++k)pose[j*16+k*5]=1;memcpy(pose+j*16+12,&at[j].x,12);}
    auto N=(float*)(node+0x150);for(int k=0;k<4;++k)N[k*5]=1;
    armsD[0].clav=1;armsD[0].sh=2;armsD[0].el=3;armsD[0].hand=4;
    armsD[1].clav=5;armsD[1].sh=6;armsD[1].el=7;armsD[1].hand=8;
    legsD[0].hip=9;legsD[0].knee=10;legsD[0].foot=11;legsD[1].hip=12;legsD[1].knee=13;legsD[1].foot=14;
    for(unsigned h=0;h<2;++h){
        auto &a=armsD[h];const int roots[4]{a.clav,a.sh,a.el,a.hand};
        for(int k=0;k<4;++k)a.nSub[k]=fbik::subtree(parents,count,roots[k],a.sub[k],fbik::MAXSUB);
        auto &f=fingD[h];f.ok=true;f.hand=a.hand;f.nq=3;f.nf=1;
        f.q[0]=a.hand;f.q[1]=h?17:15;f.q[2]=h?18:16;f.isF[1]=f.isF[2]=true;
        f.rel[1].t[0]=5;f.rel[2].t[0]=8;f.f[0].n=2;f.f[0].first=0;
        f.f[0].j[0]=f.q[1];f.f[0].j[1]=f.q[2];
    }
    published.owner=rigOwner(node,count);
}
}
enum class WorldShape { Wall, Ground, Trunk };
static void provideWorld(WorldShape shape=WorldShape::Wall,float wallOffset=0.f){
    auto &service=contact_control::service;contact_service::Request request;
    assert(service.begin(sampleNs(),request));
    auto batch=std::make_shared<contact_capture::Batch>();
    batch->complete=true;batch->status=contact_capture::Status::Ok;batch->units=request.units;
    batch->originNative=request.origin;batch->minimumNative=request.minimum;batch->maximumNative=request.maximum;
    contact_capture::Shape wall;wall.id=1;wall.type=3;wall.kind=contact_constraints::Kind::World;
    const float x=.86f+wallOffset-request.origin.x/request.units;
    wall.terrain={{{x,-3,0},{x,3,0},{x,3,3}},{{x,-3,0},{x,3,3},{x,-3,3}}};
    if(shape==WorldShape::Ground){
        const float z=.45f-request.origin.z/request.units;
        wall.terrain={{{-3,-3,z},{3,-3,z},{3,3,z}},{{-3,-3,z},{3,3,z},{-3,3,z}}};
    }else if(shape==WorldShape::Trunk){
        wall.terrain.clear();
        for(unsigned i=0;i<12;++i){
            const auto point=[&](unsigned n,float z){
                const float t=n*(6.2831853f/12);
                return contact_constraints::sub({1.02f+.12f*cosf(t),-.30f+.12f*sinf(t),z},
                    contact_constraints::mul(request.origin,1/request.units));
            };
            auto a=point(i,0),b=point(i+1,0),c=point(i+1,2),d=point(i,2);
            wall.terrain.push_back({a,b,c});wall.terrain.push_back({a,c,d});
        }
    }
    batch->shapes.push_back(std::move(wall));
    assert(service.finish(request,sampleNs(),batch)&&service.prepare());
}
// A translating hilt can still be frozen in angle. Exercise the full adult
// contact mesh with an offset support wrist, then perturb the other eye by
// just 0.1 mm, enough to take the divergent-palette presentation path.
// Synthetic input, not a replay of absolute poses: the Dec 7 log retained
// distances and angular chords, not the full transforms. Use the game's adult
// joint count and independently moving shoulders. Replay the final palette
// through both the same-frame and alternate-eye consumers at each sample.
struct FastGripCase {
    bool joined,moving;float depth,height,width,roll,slope,speed;
    float gap=12.12f,offset=7.f,walk=250.f,strafe=0,spin=-3,rotation=-1.8f,rollShift=0;
    bool stretch=false,checkWrist=false,weighted=false;
};
static unsigned testGripRotation(const std::vector<float> &rest,int hz,bool pivotOnly,const FastGripCase *fast=nullptr){
    const bool joined=!fast||fast->joined;
    using namespace contact_constraints;
    fp::contacts::clear(++clockMs);++fp::rigEpoch;
    const auto previous=fp::published;const int oldParent=fp::parents[592];
    fp::parents[592]=591;
    constexpr int n=655;
    fp::published={};fp::published.owner=fp::rigOwner(fp::node,n);
    fp::published.state=sword::S_DRAWN;fp::published.twoHand=joined;fp::published.twoW=joined?1.f:0.f;
    fp::published.contactGrip[0]=joined;fp::published.contactGrip[1]=true;
    fp::armSolvedJob[0]=fp::armSolvedJob[1]=true;fp::armW[0]=fp::armW[1]=1;fp::fingState=1;
    contact_control::hands=contact_control::weapons=contact_control::enabled=true;
    auto node=reinterpret_cast<float*>(fp::node+0x150);
    std::fill(node,node+16,0.f);node[0]=node[5]=node[10]=node[15]=1;node[14]=65;
    std::vector<float> pose(n*16);V prior{},priorGoal{},oldHand{},oldWant{};
    const auto start=sampleNs();int turns=0;unsigned stalls=0;
    atk::Weight filter;atk::Cfg weight{};weight.weight=1;
    unsigned planted=0;
    for(int step=0;step<(fast?hz/3+1:hz);++step){
        const u64 ns=start+u64(std::llround((step+1)*1.e9/hz));
        clockMs=ns/1000000;fineNs=ns%1000000;
        std::copy(rest.begin(),rest.end(),pose.begin());
        const float t=float(step)/hz,sweep=std::sin(t*(fast?fast->speed:17.f));
        const float pitch=-1.57f+(fast?fast->slope:1.24f)*sweep,bearing=fast?fast->rotation*sweep:0.f;
        const float roll=fast?fast->roll+fast->rollShift*sweep:-.8f;
        if(fast&&fast->moving){
            const float yaw=fast->spin*t;
            node[0]=node[5]=std::cos(yaw);node[1]=std::sin(yaw);node[4]=-node[1];
            node[12]=fast->walk*t;node[13]=fast->strafe*t;
        }
        V up{std::sin(pitch)*std::cos(bearing),std::sin(pitch)*std::sin(bearing),std::cos(pitch)};
        if(fast&&fast->weighted){
            const auto held=filter.step(atk::v3(-up.x,-up.y,-up.z),1.f/hz,joined?1.f:0.f,weight);
            up={-held.x,-held.y,-held.z};
        }
        const V v{std::cos(pitch)*std::cos(bearing),std::cos(pitch)*std::sin(bearing),-std::sin(pitch)};
        const V q{-std::sin(bearing),std::cos(bearing),0};
        auto right=add(mul(v,std::cos(roll)),mul(q,std::sin(roll)));
        if(fast&&fast->weighted)
            assert(contact_geometry::normal(sub(right,mul(up,dot(right,up))),right));
        const V holder=fast?V{fast->depth-8.f*std::fabs(sweep),-2.f+fast->width*sweep,fast->height-5.f*sweep}:
            pivotOnly?V{44,-1,130}:V{44.f-10.f*std::fabs(sweep),-1.f+16.f*sweep,130.f-2.f*sweep};
        for(int h=joined?0:1;h<2;++h){
            if(fast)for(int i=0;i<fp::armsD[h].nSub[1];++i)
                pose[16*fp::armsD[h].sub[1][i]+14]+=(h?1.8f:-1.8f)*std::sin(t*7.f);
            auto arm=fp::armsD[h];arm.nSub[0]=0;arm.nTw=0;
            const auto wrist=h?holder:add(add(holder,mul(up,fast?fast->gap:12.12f)),mul(contact_geometry::cross(right,up),fast?fast->offset:7.f));
            fbik::Target goal{};std::memcpy(goal.pos,&wrist.x,12);
            fbik::Params param;param.clavMaxDeg=param.stretch=param.twist=0;
            if(fast&&fast->stretch)param.stretch=.6f;
            fbik::solveArm(pose.data(),arm,h,goal,1,param);
            auto *socket=pose.data()+16*arm.hand;float pivot[3];std::memcpy(pivot,socket+12,12);
            fbik::moveSet(pose.data(),arm.sub[3],arm.nSub[3],fbik::frameTo(socket+8,socket,&up.x,&right.x),pivot);
        }
        float *blade=pose.data()+20*16;
        std::memcpy(blade,pose.data()+8*16,64);
        float model[16];std::memcpy(model,blade,64);
        for(int k=0;k<3;++k){
            blade[12+k]-=9.f*up[k];model[k]=-blade[k];model[8+k]=-blade[8+k];model[12+k]=blade[12+k]+8.54f*blade[8+k];
        }
        fp::contactItems.begin(true,fp::published.owner,frameCtr(),pose.data(),fp::parents);
        assert(fp::contactItems.subtree(1,contact_items::Sword,20));
        assert(fp::contactItems.swordModel(1,20,fing::fromPose(model),node,100));
        const auto raw=pose;
        const bool moved=fp::applyContact(fp::node,pose.data(),n,7,false);
        const V shown{blade[8],blade[9],blade[10]};
        if(fast){
            const auto wrist=[](const auto& p){const auto *m=p.data()+8*16+12;return V{m[0],m[1],m[2]};};
            const V hand=wrist(pose),want=wrist(raw);
            const float turn=length(sub(up,priorGoal)),show=length(sub(shown,prior));
            const float move=length(sub(want,oldWant)),got=length(sub(hand,oldHand)),err=length(sub(hand,want));
            // Distances are cm and angle deltas are unit-vector chords. Test
            // speeds and progress ratios, not a fixed number of frozen frames.
            // Contact may reduce either component. Neither may pin the whole
            // grip during the moving, unbraced portion of these sweeps.
            // World retention (path 20) was selected for successive frames
            // during an arm-length change with no scenery to brace against.
            // A single pose can still use it at a genuine body limit.
            const auto &visible=fp::contacts::drawn.accepted;
            planted=fast->stretch&&visible.gripPath==20&&err>5&&move*hz>100?planted+1:0;
            const bool stuck=step && ((move*hz>350 && turn*hz>8 && got<move*.055f && show<turn*.05f && err>10)||
                                    (fast->checkWrist&&move*hz>170&&got<.08f*move&&err>5)||planted>=2);
            if(stuck){
                const auto& a=fp::contacts::drawn.accepted;
                ++stalls;
                std::fprintf(stderr,"grip stall hz %d held %d moving %d step %d path %u body %u requested %.1f got %.1f err %.1f angle %.1f shown %.1f\n",
                    hz,joined,fast->moving,step,a.gripPath,a.blockedBody,move,got,err,turn*57.3f,show*57.3f);
            }
            oldHand=hand;oldWant=want;
        }else if(step&&length(sub(up,priorGoal))>.07f){
            assert(length(sub(shown,prior))>.001f);++turns;
        }
        prior=shown;priorGoal=up;
        const auto stamp=fp::contacts::drawn.shown.time,grip=fp::contacts::shownGrip.time;
        const auto feedback=vrin::calls;
        const contact_stereo::Tick tick{fp::published.owner,++fp::g_simTicks,7};
        fp::contacts::stereoPair.remember(tick,node,raw.data(),pose.data(),moved,false);
        for(bool alternate:{false,true}){
            auto partner=raw;fp::g_freezeNow=alternate;fp::g_zPhase=alternate?-1:1;
            fp::contacts::applyForView(fp::node,partner.data(),n,7,false,false,true);
            assert(partner==pose);
        }
        fp::g_freezeNow=0;fp::g_zPhase=-1;
        auto other=pose;other[8*16+12]+=.01f;
        fp::contacts::applyCopiedAt(fp::node,other.data(),n,7,false,ns+2000000,false,true);
        assert(fp::contacts::drawn.shown.time==stamp&&fp::contacts::shownGrip.time==grip&&vrin::calls==feedback);
        provideWorld(WorldShape::Ground);
    }
    if(!fast)assert(turns>hz/2);
    fp::contacts::clear(++clockMs);fp::contacts::stereoPair.clear();fp::published=previous;fp::parents[592]=oldParent;
    return stalls;
}

// Move the player into geometry while the wrist is held at rest, then
// slide, stop and withdraw. Exercise real skeleton correction and both
// eye copy paths. A still controller must not orbit a curved contact.
enum class PressFixture { Palm, Hilt, Wall, DeepWall, Ground, Trunk };
static void testContactSlide(const std::vector<float>& rest,int hz,PressFixture fixture,bool joined){
    using namespace contact_constraints;
    fp::contacts::clear(++clockMs);++fp::rigEpoch;
    const auto previous=fp::published;const int oldParent=fp::parents[592];
    fp::parents[592]=591;
    constexpr int n=655;
    fp::published={};fp::published.owner=fp::rigOwner(fp::node,n);
    fp::published.state=sword::S_DRAWN;fp::published.twoHand=joined;fp::published.twoW=joined?1.f:0.f;
    fp::published.contactGrip[0]=joined;fp::published.contactGrip[1]=true;
    fp::armSolvedJob[0]=fp::armSolvedJob[1]=true;fp::armW[0]=fp::armW[1]=1;fp::fingState=1;
    contact_control::hands=contact_control::weapons=contact_control::enabled=true;
    auto node=reinterpret_cast<float*>(fp::node+0x150);
    std::fill(node,node+16,0.f);node[0]=node[5]=node[10]=node[15]=1;node[14]=65;
    const bool palm=fixture==PressFixture::Palm || fixture==PressFixture::Hilt;
    const bool trunk=fixture==PressFixture::Trunk, ground=fixture==PressFixture::Ground;
    const bool deep=fixture==PressFixture::DeepWall;
    const auto surface=trunk?WorldShape::Trunk:(ground||palm)?WorldShape::Ground:WorldShape::Wall;
    std::vector<float> pose(n*16);
    const auto start=sampleNs();
    V previousTip{};
    float drift=0,travel=0;
    bool challenged=false;
    for(int step=0;step<3*hz;++step){
        const u64 ns=start+u64(std::llround((step+1)*1.e9/hz));
        clockMs=ns/1000000;fineNs=ns%1000000;
        std::copy(rest.begin(),rest.end(),pose.begin());
        const float t=float(step)/hz;
        auto smooth=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3.f-2.f*v);};
        const bool fast=fixture==PressFixture::Palm;
        const float push=smooth((t-.2f)/(fast?.09f:.48f))*smooth((2.9f-t)/(fast?.12f:.50f));
        const float slide=smooth((t-1.12f)/.75f);
        const float pitch=palm?-1.57079632f:ground?-.10f:-1.56f,yaw=deep?.25f:0;
        const V up{std::sin(pitch)*std::cos(yaw),std::sin(pitch)*std::sin(yaw),std::cos(pitch)};
        const V right{-std::sin(yaw),std::cos(yaw),0};
        if(!palm&&!ground){
            const float noise=(!deep&&!trunk)?.12f*std::sin(43*t):0;
            node[12]=-46+(deep?41:trunk?34:26)*push+noise;
            node[13]=26.f*slide+(trunk?-24.f:0.f);
        }else if(ground){
            node[14]=20-41*push;node[13]=29.f*slide;
        }
        const V holder=palm?V{36,-23,130}:V{39,-6,128};
        const V off{fast?52.f:39.f,10-46*push,130};
        for(int h=(joined||palm)?0:1;h<2;++h){
            auto arm=fp::armsD[h];arm.nSub[0]=0;arm.nTw=0;
            const auto wrist=h?holder:joined?add(add(holder,mul(up,12.12f)),mul(contact_geometry::cross(right,up),7.f)):off;
            fbik::Target goal{};std::memcpy(goal.pos,&wrist.x,12);
            fbik::Params param;param.clavMaxDeg=param.stretch=param.twist=0;
            fbik::solveArm(pose.data(),arm,h,goal,1,param);
            if(!h&&!joined)continue;
            auto *socket=pose.data()+16*arm.hand;float pivot[3];std::memcpy(pivot,socket+12,12);
            fbik::moveSet(pose.data(),arm.sub[3],arm.nSub[3],fbik::frameTo(socket+8,socket,&up.x,&right.x),pivot);
        }

        float *blade=pose.data()+20*16;
        std::memcpy(blade,pose.data()+8*16,64);
        float model[16];std::memcpy(model,blade,64);
        for(int k=0;k<3;++k){
            blade[12+k]-=9.f*up[k];model[k]=-blade[k];model[8+k]=-blade[8+k];model[12+k]=blade[12+k]+8.54f*blade[8+k];
        }
        fp::contactItems.begin(true,fp::published.owner,frameCtr(),pose.data(),fp::parents);
        assert(fp::contactItems.subtree(1,contact_items::Sword,20));
        assert(fp::contactItems.swordModel(1,20,fing::fromPose(model),node,100));
        const auto raw=pose;
        const bool moved=fp::applyContact(fp::node,pose.data(),n,7,false);
        auto read=[&](const std::vector<float>& g){
            contact_runtime::Frame f;f.holder=1;f.playerBlade=true;f.hands=true;f.support=joined;
            fp::contacts::readHands(f,g.data(),n,node,100,true);
            assert(fp::contactItems.geometry(pose.data(),node,100,f,g.data()));
            return f;
        };
        const auto actual=read(pose);
        assert(fp::contacts::drawn.shown.time==ns);
        const auto tip=actual.hand[1].weapon[3].b;
        if(step){
            const float delta=length(sub(tip,previousTip));
            assert(delta*hz<6.f);
            if((t>.86f&&t<1.10f)||(t>2.05f&&t<2.35f))drift+=delta;
            if(t>1.15f&&t<1.86f)travel+=delta;
        }
        previousTip=tip;
        if(palm){
            const auto controller=read(raw);
            const auto& edge=actual.hand[1].weapon[0];
            assert(actual.hand[0].palm.y>edge.a.y+edge.radius);
            challenged|=controller.hand[0].palm.y<edge.a.y-.04f;
        }else{
            for(unsigned i=0;i<actual.hand[1].weapons;++i){
                const auto& p=actual.hand[1].weapon[i];
                if(ground)assert(std::min(p.a.z,p.b.z)-fabsf(p.halfWidth.z)-p.radius>=.4499f);
                else if(!trunk)assert(std::max(p.a.x,p.b.x)+fabsf(p.halfWidth.x)+p.radius<=.8601f);
                else{
                    // The tree is an inscribed 12-gon. Check the centre
                    // segment against the inscribed circle, not the corners.
                    auto flat=[](V v){v.z=0;return v;};
                    V center{1.02f,-.30f,0};float u,v;
                    const V nearest=contact_scene::closestLinks(flat(p.a),flat(p.b),center,center,u,v);
                    assert(length(nearest)>=.12f*cosf(3.14159265f/12)+p.radius-.0001f);
                }
            }
            if(t>.8f && t<1.1f)challenged|=length(sub(tip,read(raw).hand[1].weapon[3].b))>.01f;
        }
        const auto stamp=fp::contacts::drawn.shown.time,grip=fp::contacts::shownGrip.time;
        const auto feedback=vrin::calls;
        const contact_stereo::Tick tick{fp::published.owner,++fp::g_simTicks,7};
        fp::contacts::stereoPair.remember(tick,node,raw.data(),pose.data(),moved,false);
        for(bool alternate:{false,true}){
            auto partner=raw;fp::g_freezeNow=alternate;fp::g_zPhase=alternate?-1:1;
            fp::contacts::applyForView(fp::node,partner.data(),n,7,false,false,true);
            assert(partner==pose);
        }
        fp::g_freezeNow=0;fp::g_zPhase=-1;
        auto other=pose;other[8*16+12]+=.01f;
        fp::contacts::applyCopiedAt(fp::node,other.data(),n,7,false,ns+2000000,false,true);
        assert(fp::contacts::drawn.shown.time==stamp&&fp::contacts::shownGrip.time==grip&&vrin::calls==feedback);
        if(step<2 || step%std::max(1,hz/24)==0)provideWorld(surface);
    }
    assert(challenged && drift<(fixture==PressFixture::Wall?.035f:.005f));
    if(!palm)assert(travel>.035f);
    fp::contacts::clear(++clockMs);fp::contacts::stereoPair.clear();fp::published=previous;fp::parents[592]=oldParent;
}
static void testContactSlideMatrix(const std::vector<float>& rest){
    for(int hz:{30,36,45,60,72,75,80,90,120,144,165}){
        for(auto surface:{PressFixture::Palm,PressFixture::Hilt})testContactSlide(rest,hz,surface,false);
        for(bool joined:{false,true})
            for(auto surface:{PressFixture::Wall,PressFixture::DeepWall,PressFixture::Ground,PressFixture::Trunk})
                testContactSlide(rest,hz,surface,joined);
    }
    puts("PASS: held grip, free palm, fast crossings, wall, floor, rounded trunk, still and sliding, 30-165 Hz both eye paths");
}

static bool testFastGrip(const std::vector<float>& rest){
    unsigned stalls=0;
    // The headset can present twice per newly solved pose, e.g. 90/45.
    for(int hz:{30,36,40,45,48,50,52,54,60,72,75,80,90,96,100,120,144,165}){
        for(const auto& sample:{
            FastGripCase{true,false,31,129,26,-.8f,.6f,28},
            FastGripCase{false,false,31,138,18,1.7f,.6f,28},
            FastGripCase{true,true,31,135,31,-.8f,.6f,26},
            FastGripCase{false,true,38,135,31,-.8f,0,26},
            // Adult 60% reach allowance during turns, extension, withdrawal,
            // one-handed reversals and dual-hand cross-body sweeps.
            FastGripCase{false,true,58,149,58,0,0,10,12.12f,7,250,100,-3,-1.8f,.3f,true,true},
            FastGripCase{false,true,60,128,58,-.8f,0,8,12.12f,7,0,0,0,-1.8f,.3f,true,true},
            FastGripCase{false,true,50,142,58,0,-.4f,8,12.12f,7,-250,0,3,-1.8f,0,true,true},
            FastGripCase{true,true,60,140,58,.5f,-.4f,12,12.12f,7,-250,0,3,.8f,0,true,true},
            FastGripCase{true,true,24,142,58,-1.4f,.4f,8,12.12f,7,0,100,3,.8f,0,true,true},
            FastGripCase{false,true,58,149,58,0,0,10,12.12f,7,250,100,-3,-1.8f,.3f,true,true,true},
            FastGripCase{true,true,60,140,58,.5f,-.4f,12,12.12f,7,-250,0,3,.8f,0,true,true,true},
            // Wrapped wrists at different spacing and roll. A turning blade
            // must not hide a pinned wrist.
            FastGripCase{false,true,31,128,22,0,.6f,22,10,0,250,100,-3,1.8f,.8f,false,true},
            FastGripCase{false,true,31,128,31,1.8f,1.3f,20,16,7,-150,-100,2,.4f,0,false,true},
            FastGripCase{true,true,31,132,31,-.4f,.6f,16,16,7,0,-100,-3,.4f,.3f,false,true},
            FastGripCase{true,false,34,132,22,-1.7f,-.6f,28,16,0,250,100,0,.4f,0,false,true},
            FastGripCase{true,true,34,132,31,-1.5f,0,26,10,7,0,100,0,.4f,.8f,false,true},
            FastGripCase{true,true,34,128,18,.4f,.6f,26,12.12f,7,-150,0,0,-1.8f,.3f,false,true}})
            stalls+=testGripRotation(rest,hz,false,&sample);
    }
    std::printf("Fast grip: %u wrist/angle stalls or repeated world pins (one and two hands, native and AER, 30-165 Hz)\n",stalls);
    return stalls==0;
}
// Drive the same final-pose publisher as gameplay. The grip stays rigid while
// the controller rolls the blade against a floor and the shoulders move.
static void testSceneryPressure(const std::vector<float> &rest,float heading,float roll,bool twoHands=true,bool wall=false,bool checkRecoil=false,
                                int wallApproach=4,float wallTravel=1.f,bool checkWithdrawal=false,int periodMs=14,bool removePressedWall=false,
                                int swingHz=0,bool vertical=false,float swingHeight=136,float swingGap=9,float sweepWidth=18,
                                float walkCmPerSecond=0,float turnRadiansPerSecond=0,float strafeCmPerSecond=0,
                                int trackingHz=0,bool irregular=false,float joinedTipLimit=8.f,bool bodyOnlyReach=false){
    using namespace contact_constraints;
    fp::contacts::clear(++clockMs);
    ++fp::rigEpoch;
    fp::published.owner=fp::rigOwner(fp::node,fp::count);
    fp::published.state=sword::S_DRAWN;
    fp::published.twoHand=twoHands;
    fp::armSolvedJob[0]=fp::armSolvedJob[1]=true;
    fp::armW[0]=fp::armW[1]=1;
    contact_control::hands=contact_control::weapons=contact_control::enabled=true;
    auto node=reinterpret_cast<float*>(fp::node+0x150);
    const auto joint=[](int id){const float *m=fp::pose+16*id;return V{m[12],m[13],m[14]};};
    float wallX=.86f;
    const auto signedGap=[&](){
        contact_runtime::Frame drawn;
        assert(fp::contactItems.geometry(fp::pose,node,100,drawn));
        float gap=1e3f;
        for(unsigned i=0;i<drawn.hand[1].weapons;++i){
            const auto &part=drawn.hand[1].weapon[i];
            const float distance=wall?wallX-std::max(part.a.x,part.b.x)-std::fabs(part.halfWidth.x):
                std::min(part.a.z,part.b.z)-std::fabs(part.halfWidth.z)-.45f;
            gap=std::min(gap,distance-part.radius);
        }
        return gap;
    };
    unsigned pushes=0;V lastElbow{},lastTip{},lastWanted{},walk{};
    if(swingHz){fp::fingState=1;fp::published.twoW=twoHands?1:0;}
    const u64 startNs=sampleNs();
    float lastSeconds=0.f;
    for(int step=0;swingHz?step<2*swingHz:step*periodMs<150*14;++step){
        const float phase=step*periodMs/14.f;
        float seconds=0,elapsed=0,tracked=0;
        if(swingHz){
            const double skew=irregular&&(step%2==0)?.22:0.;
            const u64 ns=startNs+u64(std::llround((step+1+skew)*1.e9/swingHz));
            clockMs=ns/1000000;fineNs=ns%1000000;
            seconds=float(step+skew)/swingHz;
            elapsed=step?seconds-lastSeconds:(1.f+float(skew))/swingHz;
            lastSeconds=seconds;
            tracked=trackingHz?std::floor((step+skew)*trackingHz/swingHz)/trackingHz:seconds;
        }else clockMs+=periodMs;
        std::memcpy(fp::pose,rest.data(),rest.size()*sizeof(float));
        const float motionPhase=swingHz?0.f:removePressedWall?std::min(phase,67.f):phase;
        const auto ramp=[&](int start,int rise,int end,int fall){
            return std::clamp((motionPhase-start)/rise,0.f,1.f)*std::clamp((end-motionPhase)/fall,0.f,1.f);
        };
        const float push=wall?ramp(8,wallApproach,94,12):ramp(8,28,94,20),slide=ramp(32,32,100,20),turn=ramp(24,38,100,23);
        const float swivel=swingHz?1.f:ramp(12,28,123,32);
        const float sweep=swingHz?std::sin(tracked*(bodyOnlyReach?17.f:15.f)):0.f;
        const float yaw=swingHz?seconds*turnRadiansPerSecond:(wall?.32f:-.45f)*turn;
        const float bearing=swingHz?(vertical?0.f:-1.9f*sweep):heading*swivel*(wall?.23f:1.f);
        const float pitch=swingHz?(vertical?-1.57f+1.24f*sweep:-1.45f):wall?-1.45f+.18f*std::sin(turn*3):-(1-push)*.85f+.10f*std::sin(turn*5);
        const V up{std::sin(pitch)*std::cos(bearing),std::sin(pitch)*std::sin(bearing),std::cos(pitch)};
        const V p{std::cos(pitch)*std::cos(bearing),std::cos(pitch)*std::sin(bearing),-std::sin(pitch)};
        const V q{-std::sin(bearing),std::cos(bearing),0};
        const V right=add(mul(p,std::cos(roll*swivel)),mul(q,std::sin(roll*swivel)));
        std::fill(node,node+16,0.f);
        node[0]=node[5]=std::cos(yaw);node[1]=std::sin(yaw);node[4]=-node[1];node[10]=node[15]=1;
        if(wall){node[12]=-72+81*push*wallTravel;node[13]=18*slide;}
        else {node[12]=-14*slide;node[13]=10*slide;node[14]=(twoHands?-11.f:-25.f)*slide;}
        if(swingHz){
            walk.x+=(walkCmPerSecond*std::cos(yaw)-strafeCmPerSecond*std::sin(yaw))*elapsed;
            walk.y+=(walkCmPerSecond*std::sin(yaw)+strafeCmPerSecond*std::cos(yaw))*elapsed;
            node[12]=walk.x;node[13]=walk.y;node[14]=65.f; // No floor within reach of this sweep.
        }
        const V holder=bodyOnlyReach?V{50.f-12.f*std::fabs(sweep),-7+22*sweep,130-4*sweep}:
                         swingHz?V{41.f-(twoHands?10.f:6.f)*std::fabs(sweep),twoHands?-1+sweepWidth*sweep:-7+22*sweep,
                                twoHands?swingHeight-2*sweep:119-4*sweep}:V{43,-7,119-10*push};
        float lengths[2][2]{};
        for(int h=twoHands||bodyOnlyReach?0:1;h<2;++h){
            auto arm=fp::armsD[h];
            const float shrug=(h?2.5f:-2.5f)*std::sin(turn*3);
            for(int i=0;i<arm.nSub[1];++i)fp::pose[16*arm.sub[1][i]+14]+=shrug;
            const V requested=h?holder:bodyOnlyReach?V{23,24,98}:add(holder,mul(up,swingGap));
            fbik::Target target{};target.pos[0]=requested.x;target.pos[1]=requested.y;target.pos[2]=requested.z;
            fbik::Params par;par.clavMaxDeg=par.stretch=par.twist=0;
            arm.nSub[0]=0;arm.nTw=0;
            fbik::solveArm(fp::pose,arm,h,target,1,par);
            const float axis[3]{up.x,up.y,up.z},thin[3]{right.x,right.y,right.z};
            float *socket=fp::pose+16*arm.hand,pivot[3];
            std::memcpy(pivot,socket+12,sizeof(pivot));
            fbik::moveSet(fp::pose,arm.sub[3],arm.nSub[3],fbik::frameTo(socket+8,socket,axis,thin),pivot);
            assert(length(sub(joint(arm.hand),requested))<.055f);
            lengths[h][0]=length(sub(joint(arm.sh),joint(arm.el)));
            lengths[h][1]=length(sub(joint(arm.el),joint(arm.hand)));
        }
        auto *blade=fp::pose+20*16;
        std::memcpy(blade,fp::pose+8*16,64);
        const V guard=add(swingHz?joint(8):holder,sub(mul(right,bodyOnlyReach?0.f:8.f),mul(up,9)));
        blade[12]=guard.x;blade[13]=guard.y;blade[14]=guard.z;
        fp::contactItems.begin(true,fp::published.owner,frameCtr(),fp::pose,fp::parents);
        assert(fp::contactItems.subtree(1,contact_items::Sword,20));
        assert(fp::contactItems.sword(1,20,guard,up,{0,72,25,1},node,100));
        const auto raw=std::vector<float>(fp::pose,fp::pose+fp::count*16);
        if(signedGap()<-.001f)++pushes;
        fp::applyContact(fp::node,fp::pose,fp::count,7,false);
        assert(signedGap()>=-.001f);
        if(swingHz){
            // Physical contact with Jin can deflect a swing. It must not
            // freeze the entire arm while the controller continues moving.
            const auto *tracked=raw.data()+20*16;
            const V want{tracked[12]-72*tracked[8],tracked[13]-72*tracked[9],tracked[14]-72*tracked[10]};
            const V tip=sub(joint(20),mul(V{blade[8],blade[9],blade[10]},72.f));
            if(step&&length(sub(want,lastWanted))>4.f)assert(length(sub(tip,lastTip))>=.1f);
            assert(length(sub(tip,want))<(twoHands?joinedTipLimit:48.f));
            lastTip=tip;lastWanted=want;
            if(!bodyOnlyReach)provideWorld(WorldShape::Ground);
            continue;
        }
        if(checkRecoil && (step==5 || step==56)){
            const auto who=fp::rigOwner(fp::node,fp::count);
            const std::vector<float> clearPose(fp::pose,fp::pose+fp::count*16);
            const bool planted=step==56;
            contact_pose::Basis basis;assert(basis.set(node,100));
            const float *shaft=fp::pose+16*20;
            const V towardsTip=basis.worldVector({-shaft[8],-shaft[9],-shaft[10]});
            const V vertical{0,0,-1};
            assert(g_defenseRecoil.publish(who,71,clockMs,clockMs-67,9,towardsTip,vertical,twoHands,true));
            assert(fp::defense_view::begin(who,frameCtr(),fp::pose,clockMs));
            contact_control::enabled=false;
            assert(fp::defense_view::applyAt(fp::node,fp::pose,fp::count,7,false,clockMs,sampleNs()));
            const float unconstrainedGap=signedGap();
            assert(fp::defense_view::restore(fp::node,fp::pose,fp::count,7));
            contact_control::enabled=true;
            const bool shown=fp::defense_view::applyAt(fp::node,fp::pose,fp::count,7,false,clockMs,sampleNs());
            const float constrainedGap=signedGap();
            if(planted){
                assert(unconstrainedGap<-.002f && constrainedGap>=-.001f);
            }else{
                assert(shown && std::fabs(constrainedGap-unconstrainedGap)<.0001f);
            }
            if(shown)assert(fp::defense_view::restore(fp::node,fp::pose,fp::count,7));
            assert(!memcmp(fp::pose,clearPose.data(),clearPose.size()*sizeof(float)));
        }
        const auto elbow=joint(fp::armsD[1].el);
        const auto tip=sub(joint(20),mul(V{blade[8],blade[9],blade[10]},72.f));
        if(step&&!twoHands&&!wall){
            assert(length(sub(elbow,lastElbow))<6.5f);
            assert(length(sub(tip,lastTip))<6.5f);
        }
        if(checkWithdrawal&&step>=82&&step<=104){
            // This is the measured tip of the rendered sword in model centimetres.
            // Both original grips snapped over a metre in a single release tick.
            assert(length(sub(tip,lastTip))<28.f);
        }
        lastElbow=elbow;lastTip=tip;
        for(int h=twoHands?0:1;h<2;++h){
            const auto &arm=fp::armsD[h];
            assert(std::fabs(length(sub(joint(arm.sh),joint(arm.el)))-lengths[h][0])<.015f);
            assert(std::fabs(length(sub(joint(arm.el),joint(arm.hand)))-lengths[h][1])<.015f);
            for(unsigned k=0;k<12;++k)assert(std::fabs(fp::pose[16*arm.hand+k]-blade[k])<.0001f);
        }
        const V grip=sub(joint(20),joint(8)),between=sub(joint(4),joint(8));
        const V bladeUp{blade[8],blade[9],blade[10]},bladeRight{blade[0],blade[1],blade[2]};
        assert(length(sub(grip,sub(mul(bladeRight,8),mul(bladeUp,9))))<.06f);
        if(twoHands)assert(length(sub(between,mul(bladeUp,9)))<.11f);
        if(phase>=135){
            if(removePressedWall){
                const auto *rawBlade=raw.data()+20*16;
                const V rawTip{rawBlade[12]-72*rawBlade[8],rawBlade[13]-72*rawBlade[9],rawBlade[14]-72*rawBlade[10]};
                assert(length(sub(tip,rawTip))<.05f);
            }else assert(std::memcmp(fp::pose,raw.data(),raw.size()*sizeof(float))==0);
        }
        if(step<2||step*periodMs/42!=(step-1)*periodMs/42){
            const float wallOffset=removePressedWall&&phase>=69?2.1f:0.f;
            provideWorld(wall?WorldShape::Wall:WorldShape::Ground,wallOffset);
            wallX=.86f+wallOffset;
        }
    }
    if(swingHz){assert(!pushes);fp::published.twoW=0;fineNs=0;}
    else assert(pushes*periodMs>=40*14);
    fp::published.twoHand=0;
}


// A valid one-handed grip can put the cutting edge across its own forearm.
static void testOneHandedElbow(const std::vector<float> &rest,bool weaponContact){
    using namespace contact_constraints;
    fp::contacts::clear(++clockMs);++fp::rigEpoch;
    fp::published={};fp::published.owner=fp::rigOwner(fp::node,fp::count);fp::published.state=sword::S_DRAWN;
    fp::armSolvedJob[0]=fp::armSolvedJob[1]=true;fp::armW[0]=fp::armW[1]=1;
    contact_control::hands=contact_control::enabled=true;contact_control::weapons=weaponContact;
    auto *node=reinterpret_cast<float*>(fp::node+0x150);
    std::fill(node,node+16,0.f);for(int i=0;i<4;++i)node[i*5]=1;
    const float angle=-24.f*.0174532925f;const V up{std::cos(angle),std::sin(angle),0};
    for(int step=0;step<4;++step){
        clockMs+=16;std::memcpy(fp::pose,rest.data(),rest.size()*sizeof(float));
        for(int side=0;side<2;++side){
            const auto &arm=fp::armsD[side];const auto sh=fbik::P(fp::pose,arm.sh);
            fbik::Target target{};target.pos[0]=sh[0]+34;target.pos[1]=sh[1]+(side?-21:21);target.pos[2]=sh[2]-18;
            fbik::Params parameters;parameters.clavMaxDeg=0;parameters.twist=0;
            fbik::solveArm(fp::pose,arm,side,target,1,parameters);
        }
        const auto wr=fbik::P(fp::pose,8);const V guard=sub({wr[0],wr[1],wr[2]},mul(up,10));
        auto *root=fp::pose+20*16;std::memcpy(root,fp::pose+8*16,64);
        root[12]=guard.x;root[13]=guard.y;root[14]=guard.z;
        fp::contactItems.begin(true,fp::published.owner,frameCtr(),fp::pose,fp::parents);
        assert(fp::contactItems.subtree(1,contact_items::Sword,20));
        assert(fp::contactItems.sword(1,20,guard,up,{0,72,29,1},node,100));
        const auto raw=std::vector<float>(fp::pose,fp::pose+fp::count*16);
        fp::applyContact(fp::node,fp::pose,fp::count,7,false);
        if(step){
            assert(vrin::feedback[1].valid);
            for(int j:{3,4,8,17,18,20})assert(!std::memcmp(fp::pose+j*16,raw.data()+j*16,64));
            const auto joint=[](const float *pose,int j){const auto p=fbik::P(pose,j);return V{p[0],p[1],p[2]};};
            const auto from=joint(raw.data(),7),to=joint(fp::pose,7);
            if(weaponContact){
                assert(length(sub(to,from))>1);
                contact_avatar::Rig rig{(uintptr_t)fp::node,7,sampleNs(),fp::pose,node,fp::parents,fp::count,
                    fp::armsD,fp::legsD,100,{},Kind::Player,nullptr,true,3};
                contact_scene::Scene world;world.complete=true;world.epoch=7;world.time=sampleNs();
                world.minimum={-3,-3,-3};world.maximum={3,3,3};
                assert(contact_avatar::clearElbowPath(rig,raw.data(),1,.2f,world,nullptr,{},{}));
                auto wall=std::make_shared<contact_scene::Surface>();wall->id=8;wall->form=contact_scene::Form::Capsule;
                wall->a=wall->b=mul(to,.01f);wall->radius=.005f;world.surfaces.push_back(wall);
                assert(!contact_avatar::clearElbowPath(rig,raw.data(),1,.2f,world,nullptr,{},{}));
            }else assert(length(sub(to,from))==0);
        }
        if(step<3)provideWorld(WorldShape::Ground);
    }
}

// Turning each clear endpoint around the torso can put the middle of the cut
// through Jin. Use the full visual adapter and socket rather than only a sweep.
static void testSwordTurnsAroundBody(const std::vector<float> &rest,unsigned hz,bool forearm,bool withWorld){
 using namespace contact_constraints;
 fp::contacts::clear(++clockMs);++fp::rigEpoch;
 const auto joint=[](int j){const float *p=fbik::P(fp::pose,j);return V{p[0],p[1],p[2]};};
 const float angle=60,h=101,extent=78;
 auto *node=reinterpret_cast<float*>(fp::node+0x150);contact_control::hands=contact_control::weapons=contact_control::enabled=true;
 fp::published={};fp::published.state=sword::S_DRAWN;fp::published.owner=fp::rigOwner(fp::node,fp::count);
 V previousTip{};
 for(unsigned step=0;step<2*hz+10;++step){
   clockMs+=uint64_t(std::llround((step+1)*1000.0/hz)-std::llround(step*1000.0/hz));
   std::memcpy(fp::pose,rest.data(),rest.size()*sizeof(float));
   // Apply and then reverse a 4 cm tangential wrist displacement after a
   // second of steady pressure. Translating the shoulder keeps reach constant.
   V slip{};
   if(forearm&&step>=hz&&step<2*hz){
       assert(contact_geometry::normal(sub(joint(4),joint(3)),slip));
       slip=mul(slip,4.f*std::sin(float(step-hz)*3.14159265f/hz));
       for(int j:{5,6,7,8,17,18})for(unsigned k=0;k<3;++k)fp::pose[16*j+12+k]+=slip[k];
   }
   const V wr=joint(8),target=forearm?add(mul(add(joint(3),joint(4)),.5f),slip):V{0,0,h};
   V center;assert(contact_geometry::normal(sub(target,wr),center));
   const V ortho{-center.y,center.x,0};const float t=(step<5||step>=2*hz?-angle:angle)*.0174532925f;
   V up=mul(add(mul(center,cosf(t)),mul(ortho,sinf(t))),-1);assert(contact_geometry::normal(up,up));
   const V side{0,0,1};const auto arm=fp::armsD[1];float *hand=fp::pose+16*arm.hand;
   fbik::moveSet(fp::pose,arm.sub[3],arm.nSub[3],fbik::frameTo(hand+8,hand,&up.x,&side.x),&wr.x);
   const V guard=sub(wr,mul(up,8));float *blade=fp::pose+20*16;memcpy(blade,fp::pose+8*16,64);memcpy(blade+12,&guard.x,12);
   fp::contactItems.begin(true,fp::published.owner,frameCtr(),fp::pose,fp::parents);assert(fp::contactItems.subtree(1,contact_items::Sword,20));
   assert(fp::contactItems.sword(1,20,guard,up,{0,extent,24,1},node,100));
   
   fp::applyContact(fp::node,fp::pose,fp::count,7,false);const auto *w=fp::pose+20*16;
   const auto tip=sub(joint(20),mul(V{w[8],w[9],w[10]},extent));const auto rawtip=sub(guard,mul(up,extent));
   if(step==4)assert(length(sub(tip,rawtip))<.1f);
   if(step>=5&&step<2*hz){
       if(forearm){
           contact_runtime::Frame shown;assert(fp::contactItems.geometry(fp::pose,node,100,shown));
           const V a=contact_scene::worldPoint(joint(3),node,{},100),b=contact_scene::worldPoint(joint(4),node,{},100);
           const float armRadius=length(sub(b,a))*contact_avatar::forearmRadiusRatio;
           float gap=10.f;
           for(unsigned k=0;k<shown.hand[1].weapons;++k){
               const auto &piece=shown.hand[1].weapon[k];V separation{},onArm{};
               if(length(piece.halfWidth)>0)contact_runtime::axisToBladePanel(a,b,piece,separation,onArm);
               else {float u,v;separation=contact_scene::closestLinks(piece.a,piece.b,a,b,u,v);}
               gap=std::min(gap,length(separation)-armRadius-piece.radius);
           }
           // The previous fallback froze the tip at its pre-swing orientation.
           // The blade must reach the outside of the forearm and stay there.
           assert(gap>=-.0005f&&gap<.0015f);
           if(step>5)assert(length(sub(tip,previousTip))<2.f);
       }else assert(rawtip.y<-45.f&&tip.y>10.f&&vrin::feedback[1].valid);
   }
   if(step>=2*hz+8)assert(length(sub(tip,rawtip))<.2f);
   previousTip=tip;
   if(withWorld)provideWorld(WorldShape::Ground);
 }
}


// Slide the one-hand grip over the opposite arm along, across and around
// the junction of the two links. The fixture uses centimetres for the rig,
// metres for the scene. Check every new pose including uneven intervals.
static void testFastForearmSlide(const std::vector<float>& rest,unsigned hz,int variant,float rate,float shake){
 using namespace contact_constraints;
 fp::contacts::clear(++clockMs);++fp::rigEpoch;
 const auto joint=[](int j){const float *p=fbik::P(fp::pose,j);return V{p[0],p[1],p[2]};};
 constexpr float extent=78;
 auto *node=reinterpret_cast<float*>(fp::node+0x150);contact_control::hands=contact_control::weapons=contact_control::enabled=true;
 fp::published={};fp::published.state=sword::S_DRAWN;fp::published.owner=fp::rigOwner(fp::node,fp::count);
 V previousTip{},previousRaw{};
 fp::published.contactGrip[1]=true;
 const u64 start=clockMs*1000000;
 for(unsigned step=0;step<2*hz+10;++step){
   const float t=(step+(step%2?shake:0))/hz;
   const u64 ns=start+u64(std::llround(t*1.e9));
   clockMs=ns/1000000;fineNs=ns%1000000;
   std::memcpy(fp::pose,rest.data(),rest.size()*sizeof(float));
   float q=(t-.40f)*(rate/.11f);
   const float along=t>.40f&&t<1.65f?(t<.65f?(t-.4f)*4.f:(t>1.4f?4.f*(1.65f-t):1.f)):0;
   float wave=sinf(q)*along;
   V axis;assert(contact_geometry::normal(sub(joint(4),joint(3)),axis));
   const V rise={.31622777f,0,.9486833f};
   V slip=mul(axis,11.f*wave);
   if(variant==1||variant==5)slip=V{0,14.f*wave,0};
   if(variant==2)slip={};
   if(variant==3||variant==4||variant>=6)slip=mul(axis,8.f*wave);
   if(variant==7)slip=mul(axis,-8.f*wave);
   for(int j:{5,6,7,8,17,18})for(unsigned k=0;k<3;++k)fp::pose[16*j+12+k]+=slip[k];
   const V wr=joint(8),target=add(mul(add(joint(3),joint(4)),.5f),slip);
   float elev=variant==4?-3.f:variant==5?1.f:variant==6?3.f:variant==7?-2.f:0.f;
   if(variant==3||variant==2)elev+=2.f*wave;
   const float ramp=std::clamp((t-.05f)*5.f,0.f,1.f)-std::clamp((t-1.7f)*5.f,0.f,1.f);
   elev=elev*ramp+(variant==4||variant==7?-25:25)*(1.f-ramp);
   V alongAxis=mul(axis,variant==2?11.f*wave:0.f);
   V up=sub(wr,add(add(target,alongAxis),mul(rise,elev)));assert(contact_geometry::normal(up,up));
   V side{0,0,1};

   const auto arm=fp::armsD[1];float *hand=fp::pose+16*arm.hand;
   fbik::moveSet(fp::pose,arm.sub[3],arm.nSub[3],fbik::frameTo(hand+8,hand,&up.x,&side.x),&wr.x);
   const V guard=sub(wr,mul(up,8));float *blade=fp::pose+20*16;memcpy(blade,fp::pose+8*16,64);memcpy(blade+12,&guard.x,12);
   fp::contactItems.begin(true,fp::published.owner,frameCtr(),fp::pose,fp::parents);assert(fp::contactItems.subtree(1,contact_items::Sword,20));
   assert(fp::contactItems.sword(1,20,guard,up,{0,extent,24,1},node,100));

   fp::applyContact(fp::node,fp::pose,fp::count,7,false);
   const auto *w=fp::pose+20*16;
   const auto tip=sub(joint(20),mul(V{w[8],w[9],w[10]},extent));const auto rawtip=sub(guard,mul(up,extent));
   contact_runtime::Frame shown;assert(fp::contactItems.geometry(fp::pose,node,100,shown));
   const V a=contact_scene::worldPoint(joint(3),node,{},100),b=contact_scene::worldPoint(joint(4),node,{},100);
   const float armRadius=length(sub(b,a))*contact_avatar::forearmRadiusRatio;
   float gap=10.f;
   for(unsigned k=0;k<shown.hand[1].weapons;++k){
       const auto &piece=shown.hand[1].weapon[k];V separation{},onArm{};
       if(length(piece.halfWidth)>0)contact_runtime::axisToBladePanel(a,b,piece,separation,onArm);
       else {float u,v;separation=contact_scene::closestLinks(piece.a,piece.b,a,b,u,v);}
       gap=std::min(gap,length(separation)-armRadius-piece.radius);
   }
   if(t>.28f && t<1.66f){
       assert(fp::contacts::drawn.shown.time==ns);
       assert(gap>=-.0005f);
       const float raw=length(sub(rawtip,previousRaw)),shownDelta=length(sub(tip,previousTip));
       assert(shownDelta<=raw*1.6f+.5f);
       assert(raw<=.2f||shownDelta>=.005f);
   }
   previousRaw=rawtip;previousTip=tip;
   provideWorld(WorldShape::Ground);
 }
 fp::contacts::clear(++clockMs);
}
static void testDefenseView(const std::vector<float> &rest) {
    using namespace contact_constraints;
    const auto who=fp::rigOwner(fp::node,fp::count);
    clockMs+=600;const auto at=clockMs;
    contact_control::enabled=false;
    fp::armSolvedJob[0]=fp::armSolvedJob[1]=true;fp::gateW=0;fp::activity=false;
    fp::published={};fp::published.owner=who;fp::published.state=sword::S_DRAWN;fp::publishSword=true;
    memcpy(fp::pose,rest.data(),rest.size()*sizeof(float));
    memcpy(fp::pose+20*16,fp::pose+fp::armsD[1].hand*16,64);
    float *node=(float*)(fp::node+0x150);memset(node,0,64);node[0]=node[5]=node[10]=node[15]=1;
    assert(!g_defenseRecoil.publish(who,5,at,at,0,{0,0,1},{1,0,0},false));
    assert(g_defenseRecoil.publish(who,5,at,at,9,{0,0,1},{1,0,0},false));
    assert(!g_defenseRecoil.publish(who,5,at,at,9,{0,0,1},{1,0,0},false));
    assert(fp::defense_view::begin(who,frameCtr(),fp::pose,at+67));
    fp::contactItems.begin(true,who,frameCtr(),fp::pose,fp::parents);
    assert(fp::contactItems.subtree(1,contact_items::Sword,20));
    const std::vector<float> neutral(fp::pose,fp::pose+fp::count*16);
    fp::armSolvedJob[1]=false;
    assert(!fp::defense_view::apply(fp::node,fp::pose,fp::count,33,false,at+5));
    fp::armSolvedJob[1]=true;fp::gateW=.4f;
    assert(fp::defense_view::apply(fp::node,fp::pose,fp::count,33,false,at+67));
    const size_t w=fp::armsD[1].hand*16,l=fp::armsD[0].hand*16;
    assert(!memcmp(fp::pose+w+12,neutral.data()+w+12,12));
    assert(!memcmp(fp::pose+l,neutral.data()+l,64));
    assert(!memcmp(fp::pose,neutral.data(),64));
    assert(!memcmp(fp::pose+w,fp::pose+20*16,64));
    const float degrees=std::acos(std::clamp(fp::pose[w]*neutral[w]+fp::pose[w+1]*neutral[w+1]+
        fp::pose[w+2]*neutral[w+2],-1.f,1.f))*57.29578f;
    assert(degrees>5.8f&&degrees<6.2f);
    auto copy=std::vector<float>(fp::pose,fp::pose+fp::count*16);
    assert(!fp::defense_view::restore(fp::node,copy.data(),fp::count,34));
    assert(fp::defense_view::restore(fp::node,copy.data(),fp::count,33));
    assert(copy==neutral);
    assert(fp::defense_view::restore(fp::node,fp::pose,fp::count,33));
    assert(!memcmp(fp::pose,neutral.data(),neutral.size()*sizeof(float)));
    fp::gateW=0;
    assert(!fp::defense_view::apply(fp::node,fp::pose,fp::count,33,false,at+600));
    {
defense_recoil::Confirmations hits;
    int tries=0,shown=0;const auto fail=[&](const auto&){++tries;return false;};
    const auto success=[&](const auto &r){++shown;return true;};
    hits.record(3,8,2,11,90,110,9);hits.record(3,8,2,11,90,112,10);
    hits.deliver(11,113,fail);assert(tries==1);
    hits.record(7,8,2,11,92,114,9);
    hits.deliver(11,125,[&](const auto &r){if(r.actor==3)assert(r.outcome==10&&r.at==110);return success(r);});assert(shown==2);
    hits.record(3,8,2,11,90,151,10);hits.deliver(11,151,success);assert(shown==2);
    hits.record(3,8,3,11,176,178,9);hits.record(3,0,0,11,176,178,9);
    hits.deliver(11,179,success);assert(shown==3);
    hits.record(3,8,4,11,0,202,11);hits.record(3,8,4,11,203,205,11);hits.deliver(11,210,success);assert(shown==4);
    hits.record(3,8,5,11,220,225,9);hits.deliver(12,228,success);assert(shown==4);
    hits.record(3,8,5,12,250,254,9);hits.deliver(12,500,success);assert(shown==4);
    hits.record(3,8,6,12,0,590,8);hits.record(3,8,6,12,0,590,0);hits.deliver(12,596,success);assert(shown==4);
    }
    defense_recoil::TrackedBlade swordSample{who,at,{0,0,0},{0,0,70},{0,1,0}};
    contact_constraints::V turn{};
    assert(swordSample.deflection({0,0,1},turn)&&turn.y>.99f);
    assert(swordSample.deflection({1,0,0},turn)&&turn.x>.99f);
    assert(!swordSample.deflection({},turn));
    defense_recoil::EnemyMotion enemy;V towards{0,1,0};
    enemy.observe(99,who.epoch,100,{0,0,0},{0,0,100});
    assert(!enemy.direction(99,who.epoch,100,{0,0,40},100,towards));
    enemy.observe(99,who.epoch,116,{3,0,0},{3,0,100});
    assert(enemy.direction(99,who.epoch,118,{0,0,40},100,towards)&&towards.x>.99f);
    assert(!enemy.direction(99,who.epoch,300,{0,0,40},100,towards));
    for(int kind:{9,10,11}){
        defense_recoil::Mailbox box;defense_recoil::Events events{};
        assert(box.publish(who,42,at,at,kind,{0,0,1},{1,0,0},true));box.read(events);
        const float peak=length(defense_recoil::angleAt(events,who,at+67));
        tsushimavr_recoil::Recoil reference;
        const float axis[3]={0,0,1},strike[3]={1,0,0};float expected[3]{};
        const float target=defense_recoil::strength(kind)*tsushimavr_recoil::kBothHands;
        assert(reference.Push(axis,strike,target));
        for(int ms=0;ms<67;++ms)reference.Update(tsushimavr_recoil::kStep,expected);
        assert(std::fabs(peak-expected[1])<1e-6f && peak>target*.96f && peak<target*1.04f);
        assert(length(defense_recoil::angleAt(events,who,at+600))==0);
        auto different=who;different.epoch++;
        assert(length(defense_recoil::angleAt(events,different,at+67))==0);
    }
    for(bool joined:{false,true}){
        for(int kind:{9,10,11}){
            defense_recoil::Mailbox plain,trial;defense_recoil::Events a{},b{};
            assert(plain.publish(who,42,at,at,kind,{0,0,1},{1,0,0},joined));
            assert(trial.publish(who,42,at,at,kind,{0,0,1},{1,0,0},joined,true));
            plain.read(a);trial.read(b);
            for(unsigned t=0;t<=520;++t){
                const auto before=defense_recoil::angleAt(a,who,at+t),after=defense_recoil::angleAt(b,who,at+t);
                const float gain=kind==11?1.f:(kind==9?9.5f/6.f:7.5f/4.f)*(joined?1.4f:1.f);
                assert(length(sub(after,mul(before,gain)))<1.e-6f);
                if(kind==11)assert(length(sub(after,before))==0.f);
            }
        }
        defense_recoil::Mailbox box;defense_recoil::Events events{};
        V p{0,0,49},v{400,0,0};
        assert(!box.publishCheck(who,42,1,at,at,swordSample,p,v,100,joined,false));
        assert(!box.publishCheck(who,42,1,at,at,swordSample,p,{0,0,400},100,joined,true));
        assert(!box.publishCheck(who,42,1,at,at,swordSample,{500,0,0},v,100,joined,true));
        assert(!box.publishCheck(who,42,1,at,at+60,swordSample,p,v,100,joined,true));
        assert(!box.publishCheck(who,42,1,at,at,swordSample,p,{NAN,0,0},100,joined,true));
        assert(!box.publishCheck(who,42,0,at,at,swordSample,p,v,100,joined,true));
        assert(box.publishCheck(who,42,1,at,at+16,swordSample,p,v,100,joined,true));
        assert(!box.publishCheck(who,43,1,at+1,at+16,swordSample,p,v,100,joined,true));
        assert(box.checkActive(at+30)&&!box.active(at+30)&&!box.checkActive(at+220));
        box.read(events);box.noteShown(events,who,at+30,0);assert(!box.lastShown());
        auto other=who;other.epoch++;
        assert(length(defense_recoil::angleAt(events,other,at+22))==0);
        assert(length(defense_recoil::angleAt(events,who,at+22,at))==0);
        // Match the 15-32 ms guard callback delay in the recorded session,
        // and exercise confirmations through the maximum accepted age.
        for(unsigned delay:{0u,15u,16u,31u,32u,47u,64u,85u}){
            defense_recoil::Mailbox delayed;defense_recoil::Events reactions{};
            auto current=swordSample;current.at=at+delay;
            assert(!delayed.publishCheck(who,42,1,at,at+86,current,p,v,100,joined,true));
            assert(delayed.publishCheck(who,42,1,at,at+delay,current,p,v,100,joined,true));
            delayed.read(reactions);
            for(unsigned hz:{30,36,45,60,72,80,90,100,120,144,165}){
                float check=0,rebound=0;
                for(unsigned frame=0;frame*1000<hz*250;++frame){
                    const auto t=at+delay+(1000*frame+hz/2)/hz;
                    const auto axis=defense_recoil::angleAt(reactions,who,t);
                    assert(axis.x==0&&axis.z==0);
                    check=std::max(check,-axis.y);rebound=std::max(rebound,axis.y);
                }
                const float ratio=joined?.84f:1.f;
                assert(check>.130f*ratio&&check<.150f*ratio&&rebound>.034f*ratio&&rebound<.051f*ratio);
                assert(length(defense_recoil::angleAt(reactions,who,at+216))==0);
            }
        }
        assert(box.publish(who,42,1,at,11,{0,0,1},{1,0,0},joined,true));
        box.read(events);
        assert(defense_recoil::angleAt(events,who,at+22).y>0);
        for(unsigned i=0;i<5;++i){
            auto now=at+140+i*92;
            auto current=swordSample;current.at=now;
            assert(box.publishCheck(who,42,2+i,now,now,current,p,v,100,joined,true));
            assert(!box.publishCheck(who,42,2+i,now,now,current,p,v,100,joined,true));
            box.read(events);
            assert(defense_recoil::angleAt(events,who,now+32).y<-.11f);
        }
    }
    // A check affects only the displayed pose. Restoration returns the exact
    // tracked pose, including for a copied stereo partner.
    const auto touch=at+610;
    swordSample.at=touch;
    assert(g_defenseRecoil.publishCheck(who,42,5,touch,touch,swordSample,{0,0,55},{400,0,0},100,false,true));
    assert(!fp::defense_view::begin(who,frameCtr(),fp::pose,touch+22));
    assert(g_defenseRecoil.checkActive(touch+22));
    fp::contactItems.begin(true,who,frameCtr(),fp::pose,fp::parents);
    assert(fp::contactItems.subtree(1,contact_items::Sword,20));
    assert(fp::defense_view::apply(fp::node,fp::pose,fp::count,33,false,touch+22));
    assert(fp::pose[w+12]<neutral[w+12]-1.5f&&fp::pose[w+12]>=neutral[w+12]-3.5f);
    assert(!memcmp(fp::pose+l,neutral.data()+l,64));
    assert(memcmp(fp::pose+w,neutral.data()+w,48)!=0);
    copy.assign(fp::pose,fp::pose+neutral.size());
    assert(fp::defense_view::restore(fp::node,copy.data(),fp::count,33)&&copy==neutral);
    assert(fp::defense_view::restore(fp::node,fp::pose,fp::count,33));
    assert(!memcmp(fp::pose,neutral.data(),neutral.size()*sizeof(float)));
    // Quarter-turn owner: world deflection must remain along X regardless
    // of the owner transform. Never turn a block into a local axial twist.
    const auto next=at+1000;fp::g_simTicks++;
    node[0]=0;node[1]=1;node[4]=-1;node[5]=0;
    assert(g_defenseRecoil.publish(who,42,next,next,9,{0,0,1},{1,0,0},false,true));
    assert(fp::defense_view::begin(who,frameCtr(),fp::pose,next+67));
    assert(fp::defense_view::apply(fp::node,fp::pose,fp::count,33,false,next+67));
    contact_pose::Basis basis;assert(basis.set(node,100));
    const auto *steel=fp::pose+20*16;
    const auto actual=mul(basis.worldVector({steel[8],steel[9],steel[10]}),100);
    assert(actual.x>.15f&&actual.x<.18f&&std::fabs(actual.y)<1.e-5f);
    assert(fp::pose[w+13]<neutral[w+13]-4.5f&&fp::pose[w+13]>neutral[w+13]-6.f);
    assert(g_defenseRecoil.stats.channel[0].peak>=90);
    assert(g_defenseRecoil.stats.channel[3].shown>=1);
    for(bool native:{false,true}){
        fp::g_zPhase=native?1:-1;fp::g_freezeNow=!native;
        copy=neutral;
        assert(fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,33,false,next+76));
        assert(!memcmp(copy.data(),fp::pose,copy.size()*sizeof(float)));
        assert(!fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,33,false,next+76));
        assert(fp::defense_view::restore(fp::node,copy.data(),fp::count,33)&&copy==neutral);
        assert(!fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,34,false,next+76));
        assert(!fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,33,true,next+76));
        assert(!fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,33,false,next+170));
        copy[w+12]+=1;
        const auto other=copy;
        assert(!fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,33,false,next+76)&&copy==other);
    }
    fp::g_simTicks++;copy=neutral;
    assert(!fp::defense_view::replayFrozen(fp::node,copy.data(),fp::count,33,false,next+76));
    fp::g_zPhase=-1;fp::g_freezeNow=0;
    assert(fp::defense_view::restore(fp::node,fp::pose,fp::count,33));
    node[0]=1;node[1]=0;node[4]=0;node[5]=1;
    // Hold tracking absolutely still. Measure the rendered hand and a point
    // 72 cm up the blade, including a second wrist ten cm from the main one.
    auto fixedGrip=neutral;
    for(unsigned h=0;h<2;++h){
        fbik::Target target{};target.pos[0]=49;target.pos[1]=0;target.pos[2]=h?125:115;
        fbik::Params param;param.clavMaxDeg=0;param.twist=0;
        fbik::solveArm(fixedGrip.data(),fp::armsD[h],h,target,1,param);
    }
    auto *root=fixedGrip.data()+20*16;
    std::memcpy(root+12,fixedGrip.data()+w+12,12);
    const auto point=[](const float* m){return V{m[12],m[13],m[14]};};
    const auto tip=[&](const float* m){return add(point(m),mul(V{m[8],m[9],m[10]},72));};
    const float hands=length(sub(point(fixedGrip.data()+l),point(fixedGrip.data()+w)));
    float leastWrist=100,leastTip=100;
    clockMs=next+800;
    for(bool joined:{false,true})for(unsigned hz:{30,45,60,72,80,90,120,144,165}){
        const auto start=clockMs;
        fp::published.twoW=joined?1.f:0.f;fp::published.twoHand=joined;
        assert(g_defenseRecoil.publish(who,74,start,start,9,{0,0,1},{-1,0,0},joined,true));
        std::memcpy(fp::pose,fixedGrip.data(),fixedGrip.size()*sizeof(float));
        fp::contactItems.begin(true,who,frameCtr(),fp::pose,fp::parents);
        assert(fp::contactItems.subtree(1,contact_items::Sword,20));
        float peakWrist=0,peakTip=0;
        for(unsigned frame=0;frame*1000/hz<520;++frame){
            const auto now=start+16+frame*1000/hz;
            fp::g_simTicks++;
            fp::defense_view::begin(who,frameCtr(),fp::pose,now);
            if(!fp::defense_view::apply(fp::node,fp::pose,fp::count,33,false,now))continue;
            const auto grip=point(fp::pose+w);
            const auto steel=fp::pose+20*16;
            assert(length(sub(grip,point(steel)))<.001f);
            peakWrist=std::max(peakWrist,point(fixedGrip.data()+w).x-grip.x);
            peakTip=std::max(peakTip,length(sub(tip(steel),tip(root))));
            if(joined)assert(std::fabs(length(sub(point(fp::pose+l),grip))-hands)<.002f);
            else assert(!std::memcmp(fp::pose+l,fixedGrip.data()+l,64));
            fp::g_zPhase=1;
            auto partner=fixedGrip;
            partner[w+12]+=.005f;
            assert(fp::defense_view::replayFrozen(fp::node,partner.data(),fp::count,33,false,now+1));
            assert(!std::memcmp(fp::pose,partner.data(),partner.size()*sizeof(float)));
            fp::g_zPhase=-1;
            assert(fp::defense_view::restore(fp::node,fp::pose,fp::count,33));
            assert(!std::memcmp(fp::pose,fixedGrip.data(),fixedGrip.size()*sizeof(float)));
        }
        assert(peakWrist>4.f&&peakWrist<6.f&&peakTip>12.f);
        leastWrist=std::min(leastWrist,peakWrist);leastTip=std::min(leastTip,peakTip);
        clockMs+=800;
    }
    std::memcpy(fp::pose,neutral.data(),neutral.size()*sizeof(float));
    fp::published.twoHand=0;fp::published.twoW=0;
    printf("PASS: stationary block 1H/2H 30-165 Hz minimum peaks %.2f cm wrist %.2f cm tip, partner and exact return\n",leastWrist,leastTip);
    puts("PASS: native defense recoil rotates the held hand and blade about their grip; copied partners, false events, time and rig changes are gated");
    puts("PASS: trial 30-165 Hz, 0-85ms confirmation, repeated guards, unchanged perfect, rotated owner, stereo replay and tracking restoration");
}
// A broad-phase query centered on the requested wrist can miss the opposite
// side of the shoulder while scenery still holds the displayed fingers there.
static void testStoppedPalmCoverage(){
    using contact_constraints::V;
    for(unsigned hand=0;hand<2;++hand){
        for(unsigned condition=0;condition<11;++condition){
            contact_runtime::Frame current;
            current.hands=true;current.epoch=3;current.time=200000000;
            auto &target=current.hand[hand];
            target.valid=true;target.palm={1.25f,0,0};target.shape.bound=.12f;
            fp::contacts::DrawnContact previous;
            previous.shown=current;previous.shown.time-=14000000;
            auto &shown=previous.shown.hand[hand];
            shown.palm={.08f,0,0};shown.shape.bound=.095f;
            previous.accepted.valid[hand]=true;previous.accepted.contact[hand].worldHand=true;
            switch(condition){
            case 1:current.hands=false;break;
            case 2:++current.epoch;break;
            case 3:previous.shown.time=1;break;
            case 4:previous.shown.time=current.time;break;
            case 5:previous.accepted.valid[hand]=false;break;
            case 6:previous.accepted.contact[hand].worldHand=false;break;
            case 7:shown.fixedGrip=true;break;
            case 8:target.palmTracked=false;break;
            case 9:target.item=123;break;
            case 10:shown.palm={.7f,0,0};break;
            }
            V minimum{.30f,-1,-1},maximum{2,1,1};
            fp::contacts::coverStoppedPalms(current,previous,minimum,maximum);
            const float skin=target.shape.bound+contact_scene::HandShape::coverError;
            assert(maximum.x==2.f&&maximum.y==1.f&&maximum.z==1.f&&minimum.y==-1.f&&minimum.z==-1.f);
            if(condition==0)assert(minimum.x<=shown.palm.x-skin&&minimum.x>shown.palm.x-skin-.002f);
            else assert(minimum.x==.30f);
        }
    }
    puts("PASS: stopped free palms keep their true skin in the next native scene; stale grips and clear bounds stay local");
}
#include "scenery_contact_cases.inc"
static void testReleasedScabbardFloor(){
    contact_control::enabled=false;contact_control::hands=false;contact_control::weapons=false;
    fp::activity=false;g_playFlat=false;
    const auto who=fp::rigOwner(fp::node,655);
    const scabbard_slide::Pose high{{0,0,1},{0,0,1},{1,0,0}},low{{0,0,.4f},{0,0,1},{1,0,0}};
    scabbard_slide::Contact h;
    assert(!scabbard_contact_game::sweepLoose(who,high,low,.7625f,.275f,h));
    // The settings-off branch must never access/edit the pose, even while
    // a live request starts/finishes the ordinary native capture sequence.
    auto view=[&](bool copied){assert(!fp::contacts::applyForView(fp::node,nullptr,655,90,false,false,copied));};
    fp::g_freezeNow=1;view(true);fp::g_freezeNow=0;
    contact_service::Request r;auto &service=contact_control::service;
    assert(!service.begin(contact_control::nowNs(),r));
    view(false);assert(service.begin(contact_control::nowNs(),r));
    auto data=std::make_shared<contact_capture::Batch>();data->complete=true;data->status=contact_capture::Status::Ok;
    data->units=r.units;data->originNative=r.origin;data->minimumNative=r.minimum;data->maximumNative=r.maximum;
    contact_capture::Shape floor;floor.id=7;floor.type=3;floor.kind=contact_constraints::Kind::World;
    floor.terrain={{{-2,-2,0},{2,-2,0},{2,2,0}},{{-2,-2,0},{2,2,0},{-2,2,0}}};data->shapes.push_back(floor);
    assert(service.finish(r,contact_control::nowNs(),data)&&service.prepare());
    view(true);assert(scabbard_contact_game::sweepLoose(who,high,low,.7625f,.275f,h));
    assert(h.fraction>0&&h.fraction<1&&h.normal.z>.9f);
    std::puts("PASS: loose sword lands on native terrain with both optional collision settings off; partner eye leaves acquisition untouched");
}
static bool testCarriedHilt(){
    using namespace contact_constraints;
    std::vector<float> rig(655*16);
    const fing::Aff node{{0,-1,0,1,0,0,0,0,1},{-22898.6f,-393046.2f,6270.f}};
    const fing::Aff seat{{1,0,0,0,0,-1,0,1,0},{13,27,143}};
    const fing::Aff parked{{1,0,0,0,1,0,0,0,1},{4,-3,1}};
    fp::homeX={{0,1,0,-1,0,0,0,0,1},{2,4,-7}};
    auto guard=seat;guard.t[1]-=37;
    fing::toPose(seat,rig.data()+591*16);fing::toPose(fing::mul(seat,parked),rig.data()+592*16);
    fing::toPose(fing::mul(guard,fp::homeX),rig.data()+637*16);
    float nodeMatrix[16],actualMesh[16];
    fing::toPose(node,nodeMatrix);fing::toPose(fing::mul(guard,parked),actualMesh);
    fp::parents[592]=591;fp::SwordPub sword{};sword.carrySheath=true;sword.carrySerial=3;
    sword.joint=591;sword.blade=592;sword.state=sword::S_DRAWING;
    katana_gadget::Seen seen;seen.entity=0x1000;seen.joint=637;seen.why=katana_gadget::Found;
    fp::katanaShared.publish(seen,637,false,false,fp::g_simTicks.load());
    contact_runtime::Frame measured{},reference{};
    contact_items::sheathedModel(reference,actualMesh,nodeMatrix,100);
    auto read=[&](){fp::contacts::readSheath(measured,rig.data(),655,nodeMatrix,100,true,sword,false,true);};
    read();
    const float error=length(sub(measured.hilt.b,reference.hilt.b));
    bool ok=measured.sheathedHilt&&measured.sheathedGuardCount==reference.sheathedGuardCount&&error<.001f;
    for(unsigned i=0;i<reference.sheathedGuardCount;++i)
        ok&=length(sub(measured.sheathedGuard[i].a,reference.sheathedGuard[i].a))<.001f;
    std::printf("partial draw 37 cm, physical hilt error %.2f cm\n",error*100);
    sword.looseBlade=true;read();ok&=!measured.sheathedHilt;sword.looseBlade=false;
    fp::katanaShared.publish(seen,592,false,false,fp::g_simTicks.load());
    read();ok&=measured.sheathedHilt&&length(sub(measured.hilt.b,reference.hilt.b))>.35f;
    fp::g_simTicks+=4;read();ok&=!measured.sheathedHilt;
    fp::g_simTicks=1;fp::katanaShared.publish({},-1,false,false,1);read();ok&=!measured.sheathedHilt;
    return ok;
}
int main(int argc,char** argv){
    {
        activity_sample::Total sample;
        sample.record(1499);sample.record(1500);sample.record(0);
        auto w=sample.take();
        assert(w.count==3 && w.us==3 && w.meanUs()==1.0);
        assert(!sample.take().count && !sample.take().meanUs());
    }
    {
        using fp::contacts::PosePublication;
        fp::SwordPub job{},read{};
        job.carrySerial=9;job.carrySheath=true;job.contactGrip[1]=true;
        const auto before=fp::published;
        {
            PosePublication scoped(job,1);
            fp::published={};
            assert(PosePublication::snapshot(read)==1&&read.carrySerial==9&&read.contactGrip[1]);
            { PosePublication invalid(job,-1);assert(PosePublication::snapshot(read)==-1); }
            assert(PosePublication::snapshot(read)==1&&read.carrySerial==9);
        }
        assert(PosePublication::snapshot(read)==0&&!read.carrySheath&&!read.contactGrip[1]);
        fp::published=before;
    }
    for(unsigned hz:{45,72,90,120}){
        using namespace contact_constraints;
        contact_scene::Scene base;base.epoch=7;base.time=100000000;base.complete=true;
        base.origin={-228.986f,-3930.462f,62.7f};
        contact_avatar::Rig rig{};rig.owner=100;rig.epoch=7;rig.time=base.time;
        contact_runtime::Frame previous{},visible{};previous.epoch=visible.epoch=7;
        previous.time=base.time-1000000000/hz;visible.time=base.time;
        for(unsigned side=0;side<2;++side){
            auto& hand=visible.hand[side];hand.valid=true;hand.elbowTracked=true;
            hand.wrist=add(base.origin,{.40f,side?-.20f:.20f,1.4f});
            hand.palm=add(hand.wrist,{.05f,0,0});hand.elbow=add(hand.wrist,{-.23f,0,-.10f});
            hand.reach={{-.45f,0,.12f},.7f};previous.hand[side]=hand;
            for(unsigned i=1;i<=2;++i){
                auto s=std::make_shared<contact_scene::Surface>();s->form=contact_scene::Form::Capsule;
                s->id=(1ull<<63)|(rig.owner<<5)|(4*side+i);s->kind=Kind::Player;s->attachedHandMask=1u<<side;
                s->bodyHistory=true;s->radius=.04f;s->a=s->b={.01f,0,0};
                base.surfaces.push_back(s);
            }
        }
        scabbard_slide::Pose casing;casing.guard=add(base.origin,{.4f,-.13f,1.42f});
        const auto solved=fp::contacts::freePalmAgainstCase(base,rig,previous,visible,casing,7,nullptr,true);
        assert(solved->surfaces.size()==5&&base.surfaces.size()==4);
        assert(length(sub(add(base.origin,solved->surfaces[3]->b),visible.hand[1].wrist))<.0005f);
        assert(length(sub(add(base.origin,solved->surfaces[4]->a),visible.hand[1].palm))<.0005f);
        assert(base.surfaces[3]->b.x==.01f); // immutable acquired scene, never the moving hand
    }
    if(argc==2&&std::strcmp(argv[1],"--contact-slide")==0){
        fp::initialize();testContactSlideMatrix(std::vector<float>(fp::pose,fp::pose+fp::count*16));return 0;
    }
    if(argc==2&&std::strcmp(argv[1],"--fast-grip")==0){
        fp::initialize();const auto rest=std::vector<float>(fp::pose,fp::pose+fp::count*16);
        return testFastGrip(rest)?0:1;
    }
    if(argc==2&&std::strcmp(argv[1],"--defense-feedback")==0){
        fp::initialize();const auto rest=std::vector<float>(fp::pose,fp::pose+fp::count*16);
        testDefenseView(rest);
        for(bool joined:{false,true})testSceneryPressure(rest,.9f,.65f,joined,false,true);
        return 0;
    }
    if(argc==2&&std::strcmp(argv[1],"--carried-hilt")==0)return testCarriedHilt()?0:1;
    if(argc==2&&std::strcmp(argv[1],"--loose-floor")==0){testReleasedScabbardFloor();return 0;}
    assert(testCarriedHilt());
    testPhysicalDoorContact();
    {
        // Sample the same adult mounted joint the render job wrote. The hip
        // calibration, node translation and activation state all matter.
        std::vector<float> rig(655*16);float *mount=rig.data()+16*591;
        float node[16]{};for(int i:{0,5,10,15})mount[i]=node[i]=1;
        node[12]=-22898.6f;node[13]=-393046.2f;node[14]=6270.f;
        mount[12]=13;mount[13]=27;mount[14]=143;
        fp::SwordPub pub{};pub.state=sword::S_DRAWN;pub.carrySheath=true;pub.carrySerial=3;
        pub.mouthLok=1;pub.joint=591;pub.contactRailL[2]=1;pub.mouthL[0]=2;
        pub.contactSword=contact_items::SwordDimensions::drawn(17.5f,72,27.5f,1);
        scabbard_slide::Pose measured{};
        assert(fp::contacts::carriedCase(pub,rig.data(),655,node,100,measured));
        using namespace contact_constraints;
        assert(length(sub(measured.guard,{(node[12]+15)/100,(node[13]+27)/100,(node[14]+160.5f)/100}))<.0006f);
        contact_runtime::Frame held{};
        assert(fp::contacts::readSheath(held,rig.data(),655,node,100,true,pub,false,false)==1u);
        pub.state=sword::S_DRAWING;assert(fp::contacts::carriedCase(pub,rig.data(),655,node,100,measured));
        pub.state=sword::S_DRAWN;pub.carrySheath=false;assert(!fp::contacts::carriedCase(pub,rig.data(),655,node,100,measured));
    }
    testStoppedPalmCoverage();
    fp::initialize();const auto before=std::vector<float>(fp::pose,fp::pose+fp::count*16);
    {
        float node[16];std::memcpy(node,fp::node+0x150,sizeof node);
        contact_runtime::Frame near,far;
        fp::contacts::readHands(near,fp::pose,fp::count,node,100,false,3);
        node[12]+=15670000;node[13]-=8650000;node[14]+=5570000;
        fp::contacts::readHands(far,fp::pose,fp::count,node,100,false,3);
        for(unsigned h=0;h<2;++h){
            const auto &a=near.hand[h].reach,&b=far.hand[h].reach;
            assert(a.radius>.1f&&a.radius==b.radius&&contact_constraints::length(contact_constraints::sub(a.center,b.center))==0);
        }
    }
    assert(!fp::applyContact(nullptr,nullptr,0,0,false)&&vrin::calls==0); // production/off path
    contact_control::hands=true;contact_control::enabled=true;
    {
        // Actual pre-hide publication: copied stereo data cannot recapture a
        // collapsed head or give a previous rig ownership of a new actor.
        fp::pose[19*16+12]=fp::pose[12];fp::pose[19*16+13]=fp::pose[13];fp::pose[19*16+14]=fp::pose[14]+25;
        fp::contacts::beforeHead(fp::node,fp::pose,fp::count,0,19,false,0);
        assert(fp::contacts::headOwner.matches(fp::rigOwner(fp::node,fp::count)));
        const auto head=fp::contacts::headVolume;fp::pose[19*16]=0;
        fp::contacts::beforeHead(fp::node,fp::pose,fp::count,0,19,true,0);
        assert(!memcmp(&head,&fp::contacts::headVolume,sizeof head));
        ++fp::rigEpoch;assert(!fp::contacts::headOwner.matches(fp::rigOwner(fp::node,fp::count)));--fp::rigEpoch;
        contact_control::enabled=false;fp::contacts::beforeHead(fp::node,fp::pose,fp::count,0,19,true,0);
        assert(!fp::contacts::headOwner.valid());contact_control::enabled=true;
        memcpy(fp::pose,before.data(),before.size()*sizeof(float));
    }
    fp::publishSword=false; // bare palms still meet scenery without a katana snapshot
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(contact_control::requests==1&&contact_control::missing==1);
    assert(!memcmp(before.data(),fp::pose,before.size()*sizeof(float)));
    provideWorld();clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(contact_control::solved==1&&vrin::feedback[0].valid&&vrin::feedback[1].valid);
    const float radius=fp::contacts::volumes[0].radius;
    // Curl/rotate a finger within its bind volume: the collision radius and
    // sweep episode stay fixed rather than resetting on every tiny pose change.
    fp::pose[16*16+12]-=1;clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(fp::contacts::volumes[0].radius==radius&&vrin::feedback[0].valid);
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));
    clockMs+=16;auto N=(float*)(fp::node+0x150);N[12]=15;float originalNode[16];memcpy(originalNode,N,64);
    assert(fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(contact_control::moved==1&&vrin::feedback[0].count&&vrin::feedback[1].count);
    assert(fp::pose[4*16+12]<before[4*16+12]&&fp::pose[8*16+12]<before[8*16+12]);
    assert(!memcmp(N,originalNode,64)); // camera/body anchor is not the constrained output
    puts("PASS: both bare hands meet the wall with no sword publication");
    fp::publishSword=true;
    const auto corrected=std::vector<float>(fp::pose,fp::pose+fp::count*16);const unsigned pulses=vrin::calls;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false)); // same publication, no second pulse
    assert(vrin::calls==pulses&&!memcmp(corrected.data(),fp::pose,corrected.size()*sizeof(float)));
    // The same edited pose/frame must not be pushed again just because the
    // high-resolution clock advances between native job entries.
    fineNs+=1000000;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(vrin::calls==pulses&&!memcmp(corrected.data(),fp::pose,corrected.size()*sizeof(float)));
    // A new simulated body tick can move a copied render palette through
    // the wall between two controller samples. Both wrists must stay planted
    // without another impact. A true stereo partner or a released item gets
    // no extra solve (the caller gates that branch on a simulated tick).
    {
        auto copy=corrected;
        N[12]+=4.f;
        const u64 at=sampleNs()+1000000;
        assert(!fp::contacts::applyCopiedAt(fp::node,copy.data(),fp::count,2,false,at));
        assert(!fp::contacts::applyCopiedAt(fp::node,copy.data(),fp::count,1,true,at));
        vrin::bowHeld=1;
        assert(!fp::contacts::applyCopiedAt(fp::node,copy.data(),fp::count,1,false,at));
        vrin::bowHeld=0;
        assert(!std::memcmp(copy.data(),corrected.data(),copy.size()*sizeof(float)));
        assert(fp::contacts::applyCopiedAt(fp::node,copy.data(),fp::count,1,false,at));
        for(int side=0;side<2;++side){
            const size_t axis=size_t(fp::armsD[side].hand)*16+12;
            assert(std::fabs(copy[axis]+4.f-corrected[axis])<.15f);
        }
        assert(vrin::calls==pulses);
        std::memcpy(N,originalNode,64);
    }
    // A distinct 120Hz raw pose may share GetTickCount64's coarse bucket.
    // It must STILL stop at the wall, with an unchanged body/camera node.
    fineNs+=7333333;++frameOffset;
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));
    assert(fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(contact_control::moved==2&&vrin::feedback[0].valid&&vrin::feedback[1].valid);
    assert(vrin::impactGate[0].sampleNs==sampleNs() && vrin::impactGate[1].sampleNs==sampleNs());
    assert(!memcmp(N,originalNode,64));
    // A pose without usable fingers still has both wrists. They must stop at
    // this same world surface and the corrected skeleton must follow them.
    fp::fingState=0;fineNs+=8333333;++frameOffset;
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));
    assert(fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(vrin::feedback[0].count&&vrin::feedback[1].count);
    assert(fp::pose[4*16+12]<before[4*16+12]&&fp::pose[8*16+12]<before[8*16+12]);
    assert(!memcmp(N,originalNode,64));fp::fingState=1;
    // An unchanged frame cannot bypass world freshness indefinitely.
    fineNs+=101000000;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false));
    assert(vrin::feedback[0].count==0 && vrin::feedback[1].count==0 &&
           !vrin::lastImpact[0].milliseconds && !vrin::lastImpact[1].milliseconds);
    fp::published.state=sword::S_DRAWN;clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false)&&!fp::contacts::active);
    assert(!vrin::feedback[0].enabled&&!vrin::feedback[1].enabled); // unadapted item does not detach from hand
    fp::published.state=sword::S_SHEATHED;memcpy(fp::pose,before.data(),before.size()*sizeof(float));N[12]=0;clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false));const auto epoch=fp::contacts::epoch;
    provideWorld();clockMs+=16;fp::armW[0]=0;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,1,false)&&fp::contacts::active);
    assert(!vrin::feedback[0].valid&&vrin::feedback[1].valid);
    assert(contact_control::service.read(epoch,sampleNs()));
    fp::armW[0]=1;clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false)&&fp::contacts::epoch>epoch);
    assert(!contact_control::service.read(fp::contacts::epoch,sampleNs())); // old world cannot constrain new load
    contact_control::hands=false;clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false)&&!fp::contacts::active);
    // Actual game seam: a positively placed sword stays with the constrained
    // right palm, including its exact rotation. No native combat input changes.
    contact_control::hands=true;fp::published.state=sword::S_DRAWN;
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));N[12]=0;
    memcpy(fp::pose+20*16,fp::pose+8*16,64);fp::pose[20*16+12]+=5;
    const auto heldPose=std::vector<float>(fp::pose,fp::pose+fp::count*16);
    const auto publishSword=[&](){fp::contactItems.begin(true,fp::rigOwner(fp::node,fp::count),frameCtr(),fp::pose,fp::parents);
        assert(fp::contactItems.subtree(1,contact_items::Sword,20));};
    clockMs+=16;publishSword();assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false));provideWorld();
    clockMs+=16;publishSword();assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false));
    clockMs+=16;N[12]=15;publishSword();assert(fp::applyContact(fp::node,fp::pose,fp::count,2,false));
    for(unsigned axis=0;axis<3;++axis)assert(fabsf((fp::pose[20*16+12+axis]-fp::pose[8*16+12+axis])-
        (heldPose[20*16+12+axis]-heldPose[8*16+12+axis]))<.0001f);
    assert(!memcmp(fp::pose+20*16,heldPose.data()+20*16,12*sizeof(float)));
    // A new frame without successful sword placement must not reuse that item.
    clockMs+=16;assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false)&&!fp::contacts::active);
    assert(!vrin::feedback[1].enabled);
    // The same binding path also owns the young native socket; no adult IDs.
    fp::contactItems.begin(true,fp::rigOwner(fp::node,fp::count),frameCtr(),fp::pose,fp::parents);
    const uint16_t socket=20;assert(fp::contactItems.record(1,contact_items::TrainingSword,&socket,1));
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false)&&fp::contacts::active);
    contact_control::hands=false;clockMs+=16;fp::applyContact(fp::node,fp::pose,fp::count,2,false);
    // The owner excludes bows and throwables entirely. Even valid item
    // publication and both options enabled must not move hands/items or rumble.
    contact_control::hands=true;contact_control::weapons=true;
    fp::published.state=sword::S_SHEATHED;
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));N[12]=15;
    const auto excludedPose=std::vector<float>(fp::pose,fp::pose+fp::count*16);
    for(int mode=0;mode<4;++mode){
        vrin::bowHeld=(mode<2);vrin::bowArrowSt=mode==1?bow::A_NOCKED:bow::A_NONE;
        vrin::thrHeld[0]=mode==2;vrin::thrHeld[1]=mode==3;
        clockMs+=16;
        fp::contactItems.begin(true,fp::rigOwner(fp::node,fp::count),frameCtr(),fp::pose,fp::parents);
        assert(fp::contactItems.subtree(0,mode<2?contact_items::Bow:contact_items::Throwable,19));
        assert(fp::contactItems.subtree(1,mode<2?contact_items::Arrow:contact_items::Throwable,20));
        fp::contactItems.nock(fp::pose+20*16+12);
        assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false)&&!fp::contacts::active);
        assert(!memcmp(fp::pose,excludedPose.data(),excludedPose.size()*sizeof(float)));
        assert(!vrin::feedback[0].enabled&&!vrin::feedback[1].enabled&&fp::bstr::calls==0);
    }
    contact_control::hands=false;vrin::bowHeld=0;vrin::bowArrowSt=bow::A_NONE;
    vrin::thrHeld[0]=vrin::thrHeld[1]=0;
    // Weapon-only contact uses the final shown blade, independent of the hand
    // radius, and validates the resulting Jin arm before committing the pose.
    contact_control::weapons=true;fp::published.state=sword::S_DRAWN;
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));N[12]=0;
    memcpy(fp::pose+20*16,fp::pose+8*16,64);fp::pose[20*16+12]+=10;
    const auto weaponPose=std::vector<float>(fp::pose,fp::pose+fp::count*16);
    fp::armSolvedJob[0]=false;fp::fingState=0; // an independent sword needs no off-hand pose or finger fit
    const auto publishWeapon=[&](){publishSword();const auto root=fp::pose+20*16;
        assert(fp::contactItems.sword(1,20,{root[12],root[13],root[14]},{0,0,-1},{0,72,25,1},N,100));};
    clockMs+=16;publishWeapon();assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false));provideWorld();
    clockMs+=16;publishWeapon();assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false));
    assert(vrin::feedback[1].valid);
    clockMs+=16;N[12]=15;publishWeapon();assert(fp::applyContact(fp::node,fp::pose,fp::count,2,false));
    assert(vrin::feedback[1].valid&&vrin::feedback[1].count&&!vrin::feedback[0].count);
    assert(!memcmp(fp::pose+4*16,weaponPose.data()+4*16,64)); // independent left arm never moved
    assert(fabsf((fp::pose[20*16+12]-fp::pose[8*16+12])-10)<.0001f);
    contact_control::weapons=false;clockMs+=16;fp::applyContact(fp::node,fp::pose,fp::count,2,false);
    fp::armSolvedJob[0]=true;fp::fingState=1;
    // An owned hand can put a blade into its own forearm. Deferring that arm
    // during the provisional solve is NOT permission to commit the overlap.
    contact_control::weapons=true;memcpy(fp::pose,weaponPose.data(),weaponPose.size()*sizeof(float));N[12]=0;
    fp::pose[20*16+12]=fp::pose[8*16+12]+3;
    const auto intersecting=std::vector<float>(fp::pose,fp::pose+fp::count*16);
    clockMs+=16;publishWeapon();assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false));provideWorld();
    const auto rejected=contact_control::refused.load();
    clockMs+=16;publishWeapon();assert(!fp::applyContact(fp::node,fp::pose,fp::count,2,false));
    assert(contact_control::refused>rejected&&!vrin::feedback[1].valid);
    assert(!memcmp(fp::pose,intersecting.data(),intersecting.size()*sizeof(float)));
    contact_control::weapons=false;clockMs+=16;fp::applyContact(fp::node,fp::pose,fp::count,2,false);
    // The displayed tip and wrist use actual contact_game pose output. Start
    // with no native geometry, then deliver the captured batch on a later tick.
    for(const auto surface:{WorldShape::Ground,WorldShape::Trunk}){
        for(const bool hands:{false,true}){
            clockMs+=16;contact_control::hands=contact_control::weapons=false;
            fp::applyContact(fp::node,fp::pose,fp::count,2,false);
            contact_control::hands=hands;contact_control::weapons=true;
            fp::armSolvedJob[0]=false;N[12]=N[14]=0;
            const bool ground=surface==WorldShape::Ground;
            auto step=[&](float offset){
                clockMs+=16;memcpy(fp::pose,weaponPose.data(),weaponPose.size()*sizeof(float));
                N[ground?14:12]=offset;publishSword();const float *root=fp::pose+20*16;
                assert(fp::contactItems.sword(1,20,{root[12],root[13],root[14]},
                    ground?contact_constraints::V{0,0,1}:contact_constraints::V{0,0,-1},{0,72,25,1},N,100));
                return fp::applyContact(fp::node,fp::pose,fp::count,2,false);
            };
            // The floor already cuts the uncorrected blade when acquisition
            // finishes. On the trunk, start outside and move into the bark.
            assert(!step(ground?-8.f:0.f));provideWorld(surface);
            if(ground)assert(step(-8.f));else assert(!step(0.f));
            assert(!vrin::lastImpact[1].milliseconds); // acquiring a pose has no physical impact
            // Hold through a pause in physics updates, beyond the fresh-world
            // deadline. Check the final drawn coordinates on every body tick.
            for(int i=0;i<20;++i){
                const auto beforeWorld=contact_control::worldWeapon.load();
                assert(step(ground?-15.f:23.f));
                assert(contact_control::worldWeapon==beforeWorld+1);
                if(!ground&&i==1)assert(vrin::lastImpact[1].amplitude>.1f);
                else assert(!vrin::lastImpact[1].milliseconds);
                if(i==0)provideWorld(surface); // native second sample measures this obstacle's velocity
                assert(vrin::feedback[1].valid&&vrin::feedback[1].count&&!vrin::feedback[0].count);
                assert(!memcmp(fp::pose+4*16,weaponPose.data()+4*16,64));
                const float *item=fp::pose+20*16;
                if(ground)assert((item[14]+N[14]-72)/100.f>=.45f+.019f);
                else assert((item[12]+N[12])/100.f<=.90f-.018f);
                assert(fabsf((item[12]-fp::pose[8*16+12])-10.f)<.001f);
            }
            step(ground?35.f:-20.f);
            assert(vrin::feedback[1].valid&&!vrin::feedback[1].count&&!vrin::lastImpact[1].milliseconds);
        }
    }
    contact_control::hands=contact_control::weapons=false;clockMs+=16;
    fp::applyContact(fp::node,fp::pose,fp::count,2,false);
    fp::armSolvedJob[0]=true;N[12]=N[14]=0;
    // The opposite palm still meets a wall while one hand owns the moving hilt or sheath.
    for(int state:{sword::S_SHEATHED,sword::S_DRAWING,sword::S_SHEATHING})for(int held=0;held<2;++held){
        contact_control::hands=true;fp::published.state=state;
        fp::published.contactGrip[held]=true;fp::published.holdW[held]=1.f;
        N[12]=0;memcpy(fp::pose,before.data(),before.size()*sizeof(float));clockMs+=16;
        fp::applyContact(fp::node,fp::pose,fp::count,3,false);provideWorld();
        clockMs+=16;fp::applyContact(fp::node,fp::pose,fp::count,3,false);
        N[12]=15;clockMs+=16;
        assert(fp::applyContact(fp::node,fp::pose,fp::count,3,false));
        const int heldWrist=held?8:4,freeWrist=held?4:8;
        assert(!memcmp(fp::pose+heldWrist*16,before.data()+heldWrist*16,64));
        assert(fp::pose[freeWrist*16+12]<before[freeWrist*16+12]);
        assert(vrin::feedback[1-held].count);
        fp::published.contactGrip[held]=false;fp::published.holdW[held]=0;
        fp::contacts::clear(++clockMs);
    }
    fp::published.state=sword::S_SHEATHED;
    puts("PASS: free palm stops at a wall during draw and sheathe while the gripping wrist stays on the rail");
    // Check the actual rendered wrists, without a hilt or wall at the contact point.
    // A hand already gripping the sheathed weapon still occupies space for the other hand.
    for(int holder=0;holder<2;++holder){
        const int free=1-holder,sign=free? -1:1;
        const int heldJoint=fp::armsD[holder].hand,freeJoint=fp::armsD[free].hand;
        fp::published.contactGrip[holder]=true;fp::published.holdW[holder]=1;
        fp::published.joint=-1;N[12]=0;
        const auto sample=[&](float approach){
            memcpy(fp::pose,before.data(),before.size()*sizeof(float));
            for(const int side:{holder,free}){
                const auto &fingers=fp::fingD[side];
                for(int k=0;k<fingers.nq;++k){
                    float *joint=fp::pose+fingers.q[k]*16;
                    joint[12]-=12.f;joint[13]=side==holder?0.f:sign*approach;
                }
            }
            const auto raw=std::vector<float>(fp::pose,fp::pose+fp::count*16);
            clockMs+=14;
            fp::applyContact(fp::node,fp::pose,fp::count,3,false);
            assert(!memcmp(fp::pose+heldJoint*16,raw.data()+heldJoint*16,64));
            return sign*(fp::pose[freeJoint*16+13]-raw[freeJoint*16+13]);
        };
        fp::armW[holder]=.65f; // the attached palm is present in this tick's blended arm pose
        assert(fabsf(sample(24))<.01f);
        for(unsigned n=0;n<12;++n){
            const float correction=sample(2);
            if(!n)std::fprintf(stderr,"Sheathed grip %d near other hand: corrected %.2f cm\n",holder,correction);
            assert(correction>2 && vrin::feedback[free].count);
        }
        fp::published.contactGrip[free]=true;
        assert(fabsf(sample(2))<.01f);
        fp::published.contactGrip[free]=false;fp::armSolvedJob[holder]=false;
        assert(fabsf(sample(2))<.01f); // a lost hand cannot supply a stale obstacle
        fp::armSolvedJob[holder]=true;fp::armW[holder]=1;
        fp::published.contactGrip[0]=fp::published.contactGrip[1]=false;
        fp::published.holdW[holder]=0;fp::contacts::clear(++clockMs);
    }
    // Zero or backwards producer time cannot reuse a previous world episode.
    contact_control::hands=true;fp::published.state=sword::S_SHEATHED;
    memcpy(fp::pose,before.data(),before.size()*sizeof(float));N[12]=0;clockMs+=16;
    assert(!fp::applyContact(fp::node,fp::pose,fp::count,3,false));provideWorld();
    clockMs+=16;assert(!fp::applyContact(fp::node,fp::pose,fp::count,3,false));
    const auto oldEpoch=fp::contacts::epoch;
    assert(!fp::contacts::applyAt(fp::node,fp::pose,fp::count,3,false,sampleNs()-20000000));
    assert(fp::contacts::epoch>oldEpoch && vrin::feedback[0].count==0 && !vrin::lastImpact[0].milliseconds);
    assert(!fp::contacts::applyAt(fp::node,fp::pose,fp::count,3,false,0)&&!fp::contacts::active);
    for(int hz:{72,90,120})for(bool joined:{false,true})for(bool vertical:{false,true})
        testSceneryPressure(before,0,.1f,joined,false,false,4,1,false,14,false,hz,vertical);
    puts("PASS: rapid horizontal and vertical swings stay live, one and two hands at 72/90/120 Hz");
    // Same model-space path while moving and turning. These used to retain the
    // entire grip for consecutive samples even without any scenery in reach.
    for(int hz:{30,36,45,60,72,75,80,90,100,120,144,165}){
        const auto moving=[&](float walk,float turn,float strafe,int tracking=0,bool irregular=false){
            for(bool joined:{false,true})for(bool vertical:{false,true}){
                // A fast sweep briefly presses the hilt against the torso. Allow
                // one low-rate interval of body travel for the rebound, while
                // still checking every frame individually for a stuck pose.
                const float limit=hz<45?8.f+std::hypot(walk,strafe)/hz:8.f;
                testSceneryPressure(before,0,.1f,joined,false,false,4,1,false,14,false,hz,vertical,
                                    136,9,18,walk,turn,strafe,tracking,irregular,limit);
            }
        };
        moving(350,-4,0);moving(-350,2.5f,0);moving(650,-4,0);moving(0,2.5f,350);
        if(hz==72||hz==90||hz==120||hz==144)moving(350,-4,0,72,true);
    }
    puts("PASS: swinging while turning, walking, sprinting and strafing, 30-165 Hz, including uneven and mismatched tracking");
    for(int hz:{30,36,45,60,72,80,90,96,100,120,144,165})for(bool irregular:{false,true}){
        testSceneryPressure(before,0,-1.2f,true,false,false,4,1,false,14,false,hz,true,116.f,8.f,16.f,0,0,0,0,irregular);
        // This rolled horizontal stroke actually meets the torso. Allow
        // deflection while retaining the same frame-by-frame no-freeze test.
        if(hz>=45)testSceneryPressure(before,0,1.2f,true,false,false,4,1,false,14,false,hz,false,136.f,8.f,16.f,0,0,0,0,irregular,52.f);
    }
    puts("PASS: close two-hand swings keep moving through both axes at regular and uneven intervals");
    // Repeated one-hand extension and reversal, off hand down. A missing
    // scenery sample used to lock the displayed grip to the last arm pose.
    for(int hz:{45,72,90,120})
        testSceneryPressure(before,0,-.8f,false,false,false,4,1,false,14,false,hz,false,136,9,18,0,0,0,0,false,8.f,true);
    puts("PASS: a reached one-hand swing stays live with body-only collision data");
    fp::contacts::clear(++clockMs);
    // Run the actual published grip into the torso, then withdraw it. The
    // native world is absent initially, appears, expires and appears again.
    // Inspect the rendered edge and arm matrices after every production solve.
    contact_control::hands=contact_control::weapons=true;fp::armSolvedJob[0]=fp::armSolvedJob[1]=true;
    fp::armW[0]=fp::armW[1]=1;fp::fingState=1;fp::published.state=sword::S_DRAWN;fp::published.twoW=0;
    N[12]=N[13]=N[14]=0;bool retained=false,returned=false;
    const auto vector=[](contact_constraints::V v){return melee::V3{v.x,v.y,v.z};};
    for(int step=0;step<54;++step){
        clockMs+=16;std::memcpy(fp::pose,before.data(),before.size()*sizeof(float));
        for(int joint:{8,17,18}){fp::pose[joint*16+12]-=15;fp::pose[joint*16+13]-=10;}
        auto root=fp::pose+20*16;std::memcpy(root,fp::pose+8*16,64);root[12]+=10;
        const float progress=step>28?std::max(0.f,1.f-float(step-28)/20.f):
            std::clamp(float(step-2)/20.f,0.f,1.f);
        const float angle=progress*2.51327412f,up[3]={0,0,1};float pivot[3];
        std::memcpy(pivot,fp::pose+8*16+12,sizeof(pivot));
        const uint16_t grip[]={8,17,18,20};fbik::moveSet(fp::pose,grip,4,fbik::axisAngle(up,angle),pivot);
        float requested[12];std::memcpy(requested,root,sizeof(requested));
        publishSword();
        assert(fp::contactItems.sword(1,20,{root[12],root[13],root[14]},
            {-std::cos(angle),-std::sin(angle),0},{0,72,25,1},N,100));
        fp::applyContact(fp::node,fp::pose,fp::count,4,false);
        contact_runtime::Frame drawn;assert(fp::contactItems.geometry(fp::pose,N,100,drawn));
        const auto &edge=drawn.hand[1].weapon[0];
        const auto gap=[&](melee::V3 a,melee::V3 b,float radius){
            float s,t;return std::sqrt(melee::segSeg(vector(edge.a),vector(edge.b),a,b,s,t))-edge.radius-radius;
        };
        assert(gap({0,0,.95f},{0,0,1.5f},.252f)>=-.0001f);
        const auto palm=fp::pose+4*16;
        const melee::V3 center{(palm[12]+5.125f*palm[0])*.01f,
            (palm[13]+5.125f*palm[1])*.01f,(palm[14]+5.125f*palm[2])*.01f};
        assert(gap(center,center,.07125f)>=-.0001f);
        retained|=fp::contacts::holdingContact;
        if(step>=49&&!fp::contacts::holdingContact&&!std::memcmp(requested,root,sizeof(requested)))returned=true;
        assert(!std::memcmp(fp::pose+8*16,root,12*sizeof(float)));
        if(step<3||step>18)provideWorld(WorldShape::Ground);
    }
    assert(retained&&returned);
    puts("PASS: drawn katana, torso and free palm stay clear as native world coverage changes; grip releases on withdrawal");
    // A slow approach can wedge both grips between the wall and Jin. Previously
    // a single rejected pose put the raw blade over 30 cm through the wall.
    for(bool support:{false,true})
        testSceneryPressure(before,1.05f,-.4f,support,true,false,4,1.f,true);
    // A low game tick rate can carry the wrist nearly half a metre in one sample.
    testSceneryPressure(before,.3f,.25f,false,true,false,4,1.f,false,33);
    testSceneryPressure(before,-1.68f,-.73f,true,true,false,36,1.15f);
    testSceneryPressure(before,1.42f,.94f,true,true,false,36,.85f);
    testSceneryPressure(before,.9f,.65f,false,false,true);
    testSceneryPressure(before,.9f,1.05f);
    testSceneryPressure(before,2.2f,-1.05f);
    for(float heading:{-1.8f,-1.2f,-.6f,0.f,.6f,1.2f,1.8f})
        for(float roll:{-1.3f,-.65f,0.f,.65f,1.3f})testSceneryPressure(before,heading,roll,false);
    puts("PASS: 35 one-handed pressure paths stop, slide and release without crossing the floor or jumping");
    for(float heading:{-1.8f,-1.2f,-.6f,0.f,.6f,1.2f,1.8f})
        for(float roll:{-1.3f,-.65f,0.f,.65f,1.3f})
            for(bool twoHands:{false,true})testSceneryPressure(before,heading,roll,twoHands,true);
    puts("PASS: 70 running wall approaches retain the blade, hand placement and arm lengths until withdrawal");
    puts("PASS: braced two-hand katana stays above the floor through body rotation, preserves both wrists and releases on withdrawal");
    testSwordTurnsAroundBody(before,90,false,true);
    for(unsigned hz:{72u,90u,120u})for(bool withWorld:{false,true})
        testSwordTurnsAroundBody(before,hz,true,withWorld);
    // Leave both controllers planted while the prop moves clear of the blade.
    testSceneryPressure(before,.35f,.25f,true,true,false,13,.85f,false,14,true);
    testOneHandedElbow(before,false);
    testOneHandedElbow(before,true);
    puts("PASS: one-handed elbow clears its katana with fixed wrist, blade and free arm; scenery vetoes a blocked swivel");
    testDefenseView(before);
    puts("actual contact game adapter: request/copy/prepare/body solve, stable finger volume, wall correction, feedback, unchanged camera node, holding/tracking/epoch/disable gates PASS");
    testReleasedScabbardFloor();
    for(int hz:{45,90})for(bool fixed:{false,true})testGripRotation(before,hz,fixed);
    assert(testFastGrip(before));
    testContactSlideMatrix(before);
    auto *testNode=reinterpret_cast<float*>(fp::node+0x150);
    std::fill(testNode,testNode+16,0.f);
    testNode[0]=testNode[5]=testNode[10]=testNode[15]=1;
    for(unsigned hz:{24u,45u,72u,90u,120u,144u})for(float skew:{0.f,.22f})
        for(int v:{0,1,3,5})testFastForearmSlide(before,hz,v,3.f,skew);
    puts("PASS: fast forearm slides across rates and uneven frame intervals");
    puts("PASS: joined grip rotates at 11/22 ms, native and alternate eye copies preserve the physical grip");
}
