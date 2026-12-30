// No game, mesh, renderer or timing dependency. Exercise the production
// reader and the same Core::step used for raw and fitted controller paths.
#include "../mod/src/shield_gadget.h"
#include "../mod/src/shield_impact.h"
#include "../mod/src/world_sparks_math.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace melee;
using death_fx::Address;
static int checks=0;
static void check(bool pass,const char* why){
    ++checks;
    if(!pass){std::fprintf(stderr,"FAIL shield %d: %s\n",checks,why);std::exit(1);}
}

namespace native {
constexpr Address actor=0x100000,combat=actor+0x1000,list=actor+0x1200,
    sword=actor+0x1500,item=actor+0x2000,other=actor+0x2800,
    definition=actor+0x3000,modes=actor+0x3400,held=modes+0xe0,
    model=actor+0x4000,skeleton=actor+0x4400,rig=actor+0x4600,
    names=actor+0x4800,palette=actor+0x6000,vtable=actor+0x15000;
constexpr int joint=634;
constexpr Address mount=palette+64*(joint+1)+48;
static unsigned char data[0x16000];
static Address deny;
static int reads;
static bool copy(void* dst,const void* p,size_t n){
    const Address src=Address(p);
    ++reads;
    if(src<actor || src+n>actor+sizeof data || (src<=deny && deny<src+n))return false;
    std::memcpy(dst,data+(src-actor),n);
    return true;
}
template<class T> void put(Address p,const T& value){
    std::memcpy(data+(p-actor),&value,sizeof value);
}
static void setup(){
    std::memset(data,0,sizeof data);
    deny=reads=0;
    put(actor+0x9c8,combat);put(combat+0x28,actor);
    put(combat+0x40,list);put(combat+0x48,2);put(list,sword);put(list+8,item);
    put(sword,vtable);put(sword+0x28,sword+0x100);put(sword+0x430,9);
    put(item,vtable);put(item+0x28,definition);put(item+0x38,actor);
    put(item+0x5a8,combat);put(item+0x5e8,held);
    put(item+0xe2,uint8_t(4));put(item+0xf0,joint);put(item+0xf4,uint8_t(1));
    put(definition+0x330,17);put(definition+0x350,modes);put(definition+0x358,2);
    put(modes+0x50,6);put(modes+0x54,2); // Even a stowed mode can set bit 1.
    put(held+0x50,2);put(held+0x54,1);
    put(actor+0x28,model);put(model+0x190,skeleton);put(skeleton+0x18,rig);
    put(rig+0x18,655);put(rig+0x20,names);put(names+joint*8,0x26124d93678d90ull);
    put(actor+0x278,palette);put(actor+0x280,656);
    put(actor+0x180,V3{100,0,0});put(mount,V3{55,0,100});
    const float b[]={-2.f,-34.f,-34.f,1.f,12.f,34.f,34.f,1.f};
    const float m[]={-1.f,0.f,0.f,0.f,0.f,-1.f,0.f,0.f,0.f,0.f,1.f,0.f,55.f,0.f,100.f,1.f};
    put(definition+0x290,b);put(item+0x150,m);
}
static Shield read(shield_gadget::BoundModel bound=nullptr){
    return shield_gadget::equipped({copy,nullptr},actor,vtable,bound);
}
static void weaponModes(){
    const auto role=[](){
        int value=-1;
        (void)shield_gadget::equipped({copy,nullptr},actor,vtable,nullptr,&value);
        return value;
    };
    for(int slot:{7,8,9,15,16,17,18,48,49,56}){
        const bool pole=slot==15 || slot==16 || slot==48;
        const bool plate=slot==17 || slot==18 || slot==56;
        for(int hand=0;hand<=1;hand++){
            if(!pole && hand!=(slot==9 || plate))continue;
            setup();
            const int mountJoint=hand?joint:632;
            put(names+8*632,uint64_t(0x26124d93678d8full));
            put(item+0xf0,mountJoint);put(held+0x54,hand);
            put(held+0x50,1<<hand); put(definition+0x330,slot);
            const int wanted=pole?shield_gadget::Pole:shield_gadget::Separate;
            check(role()==wanted,"live native hand socket and equipped mode");
            check(reads<75,"bounded active grip classification");
            for(const auto p:{actor+0x9c8,combat+0x28,list+8,item,item+0x28,item+0x38,
                 item+0x5a8,item+0x5e8,item+0xe2,item+0xf0,item+0xf4,definition+0x330,
                 definition+0x350,definition+0x358,held+0x50,held+0x54,names+8*mountJoint,
                 actor+0x278,actor+0x280}){
                deny=p;check(role()==0,"missing mode, socket or owner never supplies a grip");
            }
            deny=0;
            put(item+0x5e8,modes);check(role()==0,"stowed weapon with active low flags");
            put(item+0x5e8,held);put(item+0xf0,hand?632:joint);
            check(role()==0,"mismatched physical hand");
            put(item+0xf0,mountJoint);
            put(names+8*mountJoint,uint64_t(0x261254ddfb78ecull));
            check(role()==0,"spine attachment is not a hand");
            put(names+8*mountJoint,hand?uint64_t(0x26124d93678d90ull):uint64_t(0x26124d93678d8full));
            put(item+0x38,other);check(role()==0,"wrong character");
            put(item+0x38,actor);put(item+0x5e8,held+8);
            check(role()==0,"misaligned live mode");
            put(item+0x5e8,held);put(definition+0x358,193);
            check(role()==0,"invalid number of modes");
            if(!plate){
                put(definition+0x358,154);check(role()==wanted,"large native mode table");
                put(held+0x50,2>>hand);check(role()==0,"opposite hand flag");
            }
        }
    }
}
static void ownership(){
    setup();
    auto plate=read();
    check(plate.item==item && plate.definition==definition && plate.slot==17 &&
          plate.center.x==50 && plate.radius.x==7 && plate.radius.y==34 && plate.radius.z==34,
          "shield on this actor's hand after a non-shield item");
    check(reads<55,"bounded lookup");
    put(actor+0x28,Address{});
    check(!read().item && read([](const death_fx::Memory&,Address who){
        return who==actor?model:Address{};
    }).item==item,"hand socket checked against the bound model when required");
    for(const auto p:{actor+0x9c8,combat+0x28,list+8,item,item+0x28,item+0x38,
        item+0x5a8,item+0x5e8,item+0xe2,item+0xf0,item+0xf4,definition+0x330,
        definition+0x350,definition+0x358,held+0x50,held+0x54,names+8*joint,
        actor+0x278,actor+0x280,mount,actor+0x180,definition+0x290,item+0x150}){
        setup();deny=p;
        check(!read().item,"unavailable or unloaded ownership, pose or model fails closed");
    }
    const auto reject=[](Address p,auto value){
        setup();put(p,value);
        check(!read().item,"wrong ownership, visibility, attachment, mode, bone or transform");
    };
    reject(combat+0x28,other);reject(item+0x38,other);reject(item+0x5a8,other);
    reject(item,other);reject(item+0xe2,uint8_t(5));reject(item+0xe2,uint8_t(0));
    reject(item+0xf4,uint8_t(0));reject(item+0xf0,-1);reject(item+0xf0,8);
    reject(item+0x5e8,modes);reject(item+0x5e8,held+8);reject(held+0x50,4);
    reject(definition+0x358,1);reject(combat+0x48,33);reject(combat+0x48,-1);
    reject(names+joint*8,0x261254ddfb78ecull);
    reject(mount,V3{50,0,0});reject(item+0x150,0.f);reject(item+0x154,.5f);
    reject(definition+0x290,std::numeric_limits<float>::infinity());
    reject(item+0x180,std::numeric_limits<float>::quiet_NaN());
    for(const int slot:{7,9,15,16,41,52})reject(definition+0x330,slot);
    setup();std::memcpy(data+(other-actor),data+(item-actor),0x600);
    put(list,other);check(!read().item,"two different active shields on the same hand");
    setup();put(list,Address{});put(list+8,sword);
    check(!read().item,"shield absent even if registry still names this enemy");
}
}
static Target enemy(){
    native::setup();
    Target t{};t.id=bodyOwnerId(1,25);t.reeval=t.reevalPass=true;
    t.stroke=991;t.swingAt=1000;t.a={100,0,25};t.b={100,0,170};t.r=26;t.shield=native::read();
    return t;
}
static Cfg rules(){
    Cfg c{};c.sweepMs=1;c.rigidArc=true;c.oneTarget=0;c.contactCm=10;
    return c;
}
static Edge blade(float x,float z=100.f){
    return {{x,-65,z},{x,65,z}};
}
static int step(Core& core,uint64_t now,const Edge& edge,Target& t,Hit& out,
                const Edge* tracked=nullptr,Cfg c=rules()){
    const auto& raw=tracked?*tracked:edge;
    return core.step(now,raw.guard,raw.tip,&t,1,c,&out,1,{},nullptr,0,&edge);
}
static void trajectories(){
    for(int hz:{24,30,36,45,60,72,80,90,120,144}){
        for(int direction:{-1,1})for(auto source:{Edge::Physical,Edge::Fitted,Edge::Published}){
            Target t=enemy();Core core{};Hit out{};V3 finalGuard{};
            int n=0;
            for(int j=0;j<40;++j){
                const int elapsed=(j*1000+hz/2)/hz;
                auto e=blade((direction>0?-35.f:189.f)+direction*2.1f*elapsed);
                e.source=source;
                Hit hit{};
                if(step(core,1000+elapsed,e,t,hit)){++n;out=hit;finalGuard=e.guard;}
                if(elapsed>=200)break;
            }
            check(n==1 && out.stroke==t.stroke && out.target==t.id,"one receipt for both shapes at every sample rate");
            check(out.shieldSlot==(direction>0?17:0),"physical order works in both directions");
            if(direction>0)check(fabsf(out.at.x-43.f)<.15f,"impact at front face rather than final tip");
            const auto plate=shield_impact::sample(out,t.shield,finalGuard,100,9,2,3);
            check(direction>0 ? (plate.slot==17 && plate.normal[0]<-.99f &&
                  fabsf(plate.event(1234,1).point[0]-.43f)<.0015f) : !plate.slot,
                  "carried visual witness stays on the swept plate and never appears on a body hit");
        }
    }
    auto t=enemy();Hit h{};
    // Measured slot-18 gadget bounds. Sweep the hilt through either
    // surface with the plate turning and translating under the blade.
    for(int sign:{-1,1}){
        t=enemy();
        const float b[]={-13.66f,-57.046303f,-40.85f,1.f,15.f,66.43f,40.37f,1.f};
        native::put(native::definition+0x290,b);
        native::put(native::definition+0x330,18);t.shield=native::read();
        t.a.x=t.b.x=290;
        auto prior=t.shield;
        prior.center.x+=sign*34.f;
        prior.axis[0]={-.8f,-.6f,0};prior.axis[1]={.6f,-.8f,0};
        const auto from=blade(55.f+sign*90.f),to=blade(55.f-sign*65.f);
        shield_sweep::Contact crossed{};
        check(shield_sweep::beforeBody(t,{prior,t.a,t.b,t.id},&from,to,rules(),false,crossed),
              "moving slot-18 plate has a swept face");
        const auto impact=shield_sweep::poseAt(prior,t.shield,crossed.time);
        const auto expected=mul(impact.axis[0],float(-sign));
        Core core{};const auto end=t.shield;t.shield=prior;
        check(!step(core,1000,from,t,h),"separate first pose before moving plate");
        t.shield=end;
        check(step(core,1030,to,t,h) && h.shieldSlot==18,"moving slot-18 hit from either side");
        const auto plate=shield_impact::sample(h,t.shield,to.guard,100,9,2,3);
        const V3 normal{plate.normal[0],plate.normal[1],plate.normal[2]};
        check(plate.slot==18 && dot(normal,expected)>.9999f && fabsf(normal.y)>.1f &&
              dot(sub(h.at,impact.center),normal)>0 && dot(sub(to.guard,h.at),normal)<0,
              "spark points out of the sampled face even when hilt has crossed");
    }
    t=enemy();
    for(int slot:{17,18,56}){
        Core core{};t.shield.slot=slot;
        check(!step(core,1000,blade(-40),t,h) && step(core,1028,blade(160),t,h) &&
              h.shieldSlot==slot && !h.endedInside,"one-sample crossing of both shield and body");
    }
    t=enemy();
    for(float x:{50.f,79.f,95.f,134.f}){
        Core core{};t.shield.center.x=x;
        step(core,1000,blade(-40),t,h);
        check(step(core,1028,blade(160),t,h) && h.shieldSlot==(x-7.f<74.f?17:0),
              "body padding is not a physical surface");
    }
    t=enemy();
    for(float y:{0.f,33.9f,34.1f,36.f}){
        Core core{};t.shield.center.y=y;
        Edge a{{-140,0,100},{-10,0,100}},b{{0,0,100},{130,0,100}};
        step(core,1000,a,t,h);
        check(step(core,1030,b,t,h) && h.shieldSlot==(y<34?17:0),
              "thrust across and just beyond rim, no body padding on shield");
    }
    t=enemy();
    for(bool behind:{false,true}){
        shield_sweep::Contact contact{};
        Edge e{{0,0,100},{175,0,100}};
        t.shield.center.x=behind?142.f:50.f;
        check(shield_sweep::beforeBody(t,{},nullptr,e,rules(),true,contact)!=behind,
              "overlap at stroke onset resolved along the blade");
    }
    t=enemy();
    {
        Core guard{};shield_sweep::Contact contact{};
        const Edge hilt{{54,0,100},{150,0,100}};
        check(!shield_sweep::beforeBody(t,{},nullptr,hilt,rules(),true,contact),
              "the non-cutting span next to the hilt cannot intercept a body hit");
        const V3 near{54,0,100},clear{61,0,100};
        check(guard.guardTarget(1000,near,clear,{},&t,1,rules(),0)<0,
              "the same non-cutting hilt cannot request native guard");
        const Edge shortBlade{{-70,0,100},{42.99f,0,100}};
        check(!shield_sweep::beforeBody(t,{},nullptr,shortBlade,rules(),false,contact),
              "no additional reach beyond the measured gameplay edge");
        const Edge longer{{-70,0,100},{43.01f,0,100}};
        check(shield_sweep::beforeBody(t,{},nullptr,longer,rules(),false,contact),
              "outermost gameplay edge can still hit the plate");
    }
    {
        Core core{};
        t.shield={};step(core,1000,blade(-40),t,h);
        t.shield=enemy().shield;t.shield.center.x=157;
        check(step(core,1030,blade(157),t,h) && !h.shieldSlot,
              "newly visible plate cannot steal an earlier body crossing");
    }
    t=enemy();
    {
        shield_sweep::Contact contact{};
        const auto a=blade(25),b=blade(60);
        auto old=t.shield;old.center.x=5;
        check(!shield_sweep::beforeBody(t,{old,t.a,t.b,t.id},&a,b,rules(),false,contact),
              "moving away from the plate cannot hit its later pose");
        old.center.x=85;
        check(shield_sweep::beforeBody(t,{old,t.a,t.b,t.id},&a,b,rules(),false,contact) &&
              contact.time>.74f && contact.time<.78f,"relative motion at a shield crossing");
        old=t.shield;
        old.axis[0]={-.8f,-.6f,0};old.axis[1]={.48f,-.64f,.6f};old.axis[2]={-.36f,.48f,.8f};
        const auto mid=shield_sweep::poseAt(old,t.shield,.5f);
        check(fabsf(dot(mid.axis[0],mid.axis[1]))<1.e-5f &&
              fabsf(dot(mid.axis[0],mid.axis[2]))<1.e-5f &&
              fabsf(dot(mid.axis[1],mid.axis[2]))<1.e-5f,"moving rim stays perpendicular to the normal");
    }
    {
        const float a=.75f;
        const Edge from{{-50,0,100},{-50+104*cosf(a),-104*sinf(a),100}},
                   to{{-50,0,100},{-50+104*cosf(a),104*sinf(a),100}};
        Core core{};
        step(core,1000,from,t,h);
        check(step(core,1030,to,t,h) && h.shieldSlot==17,
              "rotating edge hits a shield outside both endpoint blades and the tip chord");
    }
    {
        Core core{};auto c=rules();c.sweepMs=0;
        const Edge a{{-20,-92,100},{-20,0,100}},b{{175,-92,100},{175,0,100}};
        step(core,1000,a,t,h,nullptr,c);
        check(step(core,1030,b,t,h,nullptr,c) && h.shieldSlot==17,
              "legacy tip chord still stops at the shield");
        Core outside{};
        step(outside,1000,blade(-40),t,h,nullptr,c);
        check(!step(outside,1030,blade(169),t,h,nullptr,c),"no mid-blade extension in legacy tip-only mode");
    }
    {
        // Turning path that nearly grazes the face before entering it.
        // A dense reference first crosses at 0.24425 of this interval.
        auto p=t.shield;p.center={31.15225f,7.22021f,99.03680f};
        const float r=-.2826514f;
        p.axis[0]={-cosf(r),-sinf(r),0};p.axis[1]={sinf(r),-cosf(r),0};
        const auto edge=[](V3 origin,float angle){
            return Edge{origin,add(origin,{115*cosf(angle),115*sinf(angle),0})};
        };
        const auto a=edge({63.00392f,7.11061f,133.14844f},-2.9466581f);
        const auto b=edge({21.17192f,53.2798f,133.65462f},-1.5931331f);
        shield_sweep::Contact hit{};
        check(shield_sweep::beforeBody(t,{p,t.a,t.b,t.id},&a,b,rules(),false,hit) &&
              fabsf(hit.time-.24425f)<.0005f,"earlier near-miss cannot hide a later crossing");
    }
    t=enemy();
    for(int reason=0;reason<6;++reason){
        Core core{};auto a=blade(-40),b=blade(61);
        const auto original=t;
        step(core,1000,a,t,h);
        if(reason==0)++t.shield.item;
        if(reason==1)++t.shield.definition;
        if(reason==2)++t.id;
        if(reason==3)b.source=Edge::Published;
        if(reason==4)t.shield={};
        check(!step(core,reason==5?1150:1030,b,t,h),"no inferred shield path across missing history or equipment handoff");
        t=original;
    }
    Core core{};
    step(core,1000,blade(-40),t,h);
    check(step(core,1030,blade(58),t,h) && h.shieldSlot==17,"shield hit wholly outside body");
    check(!step(core,1060,blade(110),t,h),"same pass cannot then hit body");
    for(int j=0;j<8;++j)step(core,1090+30*j,blade(180),t,h);
    t.swingAt+=350;++t.stroke;
    check(step(core,1340,blade(85),t,h) && !h.shieldSlot,"a new cut around the shield lands after exit");
    Core fitted{};const auto held=blade(-40);
    step(fitted,1000,held,t,h,&held);
    check(!step(fitted,1030,blade(61),t,h,&held),"mesh movement alone cannot produce a swing");
    Core both{};Target pair[]={enemy(),enemy()};
    pair[1].id=bodyOwnerId(3,25);pair[1].shield={};
    Hit out[2]{};
    auto first=blade(-40),last=blade(180);
    both.step(1000,first.guard,first.tip,pair,2,rules(),out,2);
    check(both.step(1030,last.guard,last.tip,pair,2,rules(),out,2)==2 &&
          out[0].shieldSlot==17 && out[1].shieldSlot==0,"one block cannot protect the second enemy");
}
static void surfaces(){
    auto t=enemy();auto s=t.shield;float k;
    for(float y:{0.f,25.f,34.01f}){
        const bool cuts=shield_sweep::contact(s,{0,y,125},{100,y,125},0,k);
        check(cuts==(y==0.f),"empty corners of the bounding box do not block");
    }
    native::put(native::definition+0x2a0,28.f);s=native::read();
    check(s.spike>0 && shield_sweep::contact(s,{19,0,100},{31,0,100},0,k) &&
          !shield_sweep::contact(s,{19,15,100},{31,15,100},0,k),"center spike cannot extend the entire rim");
    for(const int slot:{18,56}){
        const float y=slot==18?64.f:10.f,z=slot==18?41.f:17.f;
        const float b[]={-2.f,-y,-z,1.f,6.f,y,z,1.f};
        native::put(native::definition+0x330,slot);native::put(native::definition+0x290,b);
        s=native::read();
        check(s.slot==slot && s.radius.y==y && s.radius.z==z &&
              shield_sweep::contact(s,{0,y-.1f,100},{100,y-.1f,100},0,k) &&
              !shield_sweep::contact(s,{0,y+.1f,100},{100,y+.1f,100},0,k),
              "heavy shield and buckler have individual measured extents");
    }
    s=t.shield;s.axis[0]={0,-1,0};s.axis[1]={1,0,0};
    check(shield_sweep::contact(s,{69,-80,100},{69,80,100},0,k) &&
          !shield_sweep::contact(s,{0,20,100},{90,20,100},0,k),"edge-on shield follows the held orientation");
}
// These linear sweeps have analytic entry times. Include cases where
// independent coarse samplers used to reverse the two actual crossings.
static void orderedSurfaces(){
    int samples=0;
    for(int origin:{0,-186681,-287368})
    for(int bodyMove=-12;bodyMove<=12;bodyMove+=3)
    for(int plateMove=-26;plateMove<=26;plateMove+=2)
    for(float gap:{-.12f,-.06f,-.035f,-.02f,-.01f,-.005f,-.002f,-.001f,
                    .001f,.002f,.005f,.01f,.02f,.035f,.06f,.12f}){
        auto t=enemy();Core core{};Hit h{};
        t.a.x=t.b.x=origin+100.f;
        const float body=(100.f-26.f-48.f)/(56.f-bodyMove);
        t.shield.center.x=origin+(55.f+body*(56.f-plateMove)+gap);
        // Use the stored world positions. At large coordinates some
        // requested separations round to identical floating-point values.
        const float plate=(t.shield.center.x-origin-55.f)/(56.f-plateMove);
        if(fabsf(plate-body)<.000008f)continue;
        check(!step(core,1000,blade(origin+48.f),t,h),"clear at onset");
        t.a.x+=bodyMove;t.b.x+=bodyMove;t.shield.center.x+=plateMove;
        check(step(core,1028,blade(origin+104.f),t,h)==1 &&
              h.shieldSlot==(plate<body?17:0) && h.clearedShield==(plate>body?17:0),
              "first physical surface and carried body proof agree with both moving trajectories");
        check(fabsf(h.bodyTime-body)<.000004f && fabsf(h.plateTime-plate)<.000004f,
              "both measured entry times survive large world offsets");
        ++samples;
    }
    check(samples>11000,"sufficient distinguishable crossings");
    for(int i=0;i<8;++i){
        auto t=enemy();Core core{};Hit h{};
        t.shield.center.y=110;
        auto to=blade(i==1?69.f:85.f);
        step(core,1000,blade(34.f),t,h);
        if(i==2)++t.shield.item;
        if(i==3)++t.shield.definition;
        if(i==4)++t.shield.slot;
        if(i==5)++t.id;
        if(i==6)to.source=Edge::Fitted;
        if(i==7)t.r=45;
        check(step(core,1028,to,t,h)==1 && !h.shieldSlot && h.clearedShield==(i==0?17:0),
              "only a continuous, unpadded body crossing proves exposure");
    }
}
// A body crossing the cut sideways can be well outside the static
// admission capsule at the end of the sample. Solve its entry directly.
static void movingBody(){
    Cfg cfg=rules();cfg.contactCm=6;
    for(int slot:{17,18,56})for(float side:{-1.f,1.f})for(float y0:{15.f,18.f,20.f})
    for(float y1:{34.f,37.f,40.f})for(float at:{.02f,.06f,.18f,.32f,.55f,.8f}){
        auto t=enemy();Core core{};Hit h{};
        t.a.y=t.b.y=side*y0;
        t.shield={123,456,slot,{81+at*71,side*(y0-18),100},{{1,0,0},{0,1,0},{0,0,1}},{7,34,30}};
        Edge a{{74,0,40},{74,0,160}},b{{145,0,40},{145,0,160}};
        check(!step(core,1000,a,t,h,nullptr,cfg),"transverse onset");
        t.a.y=t.b.y=side*y1;t.shield.center.y=side*(y1-18);
        const double d=y1-y0,A=71*71+d*d,B=-26*71+y0*d,C=y0*y0;
        const double body=B*B<A*C?2.:(-B-std::sqrt(B*B-A*C))/A;
        const bool exposed=body<at;
        check(step(core,1042,b,t,h,nullptr,cfg)==1 && h.shieldSlot==(exposed?0:slot) &&
              h.clearedShield==(exposed?slot:0),"transverse motion keeps earlier entry");
        check(fabs(h.at.x-(74+71*(exposed?body:at)))<.001,
              "contact location belongs to the earlier surface");
    }
    for(int i=0;i<10;++i){
        auto t=enemy();Core core{};Hit h{};
        t.a.y=t.b.y=15;
        t.shield={123,456,17,{120,0,100},{{1,0,0},{0,1,0},{0,0,1}},{7,34,30}};
        Edge a{{74,0,40},{74,0,160}},b{{145,0,40},{145,0,160}};
        if(i==0)a.limited=true;
        if(i==1)b.limited=true;
        if(i==2)t.stroke=0;
        if(i==3)t.shieldPending=true;
        if(i==4)t.owner=1;
        if(i==5)t.shield={};
        if(i==6)t.shield.center.z=320;
        if(i==7)t.a.y=t.b.y=0; // already overlapping at onset
        if(i==8)t.r=25;
        if(i==9)t.shield.item=456;
        step(core,1000,a,t,h,nullptr,cfg);
        t.a.y=t.b.y=37;t.r=26;
        if(i==9)t.shield.item=123;
        const int n=step(core,1042,b,t,h,nullptr,cfg);
        check(!n || (!h.clearedShield && h.shieldSlot),"no moving body recovery without fresh measured plate evidence");
    }
}
static void rimFeedback(){
    for(int slot:{17,18,56})for(float side:{-1.f,1.f})for(float dx:{-5.f,0.f,5.f,12.f}){
        auto t=enemy();Core core{};Hit h{};
        t.shield={123,456,slot,{50,0,100},{{1,0,0},{0,1,0},{0,0,1}},{7,34,30}};
        t.shield.spike=12;
        const float x=50+dx;
        Edge a{{x,side*64,40},{x,side*64,160}},b{{x,-side*8,40},{x,-side*8,160}};
        step(core,1000,a,t,h);
        check(step(core,1032,b,t,h)==1 && h.shieldSlot==slot,"rim crossing");
        const auto w=shield_impact::sample(h,t.shield,b.guard,100,186,8,13);
        check(w.normal[1]*side>.999f,"rim and boss normal follow the side");
        for(int id=1;id<=32;++id){
            const auto e=w.event(1040,id);
            world_sparks::Burst burst{};
            for(int j=0;j<3;++j){burst.at[j]=e.point[j];burst.away[j]=e.normal[j];}
            burst.power=e.power;burst.seed=id;
            for(int p=0;p<world_sparks::kSparks;++p){
                float out[3],k=0;world_sparks::Place(burst,p,.004f,out);
                V3 q{out[0]*100,out[1]*100,out[2]*100};
                check(!shield_sweep::contact(t.shield,q,q,0,k),"spark starts outside the measured side");
            }
        }
    }
}
int main(){
    native::weaponModes();native::ownership();surfaces();trajectories();orderedSurfaces();
    movingBody();rimFeedback();
    std::printf("PASS %d checks of shield ownership, model dimensions, rim and first contact, 24-144 Hz, same-pass and follow-up strokes\n",checks);
    return 0;
}
