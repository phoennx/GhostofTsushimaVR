// A cut that starts slowly out of a refused repeat, from the armor ronin duel.
// Reconstructed poses: only the event times and travel come from the recording.
//   last turn    -117 ms
//   pass onset      0 ms
//   repeat ends  +148 ms, by age, with its four turns still stored
//   recognized   +220 ms, tip 39.7 cm, grip 24.5 cm
//   body contact +250 ms, refused as "repeated sweep 0"
// Drives the production recognizer, pass identity and rhythm classes. It does
// not prove enemy HP loss, native guard or headset feel.
#include "../mod/src/combat_style.h"
#include "../mod/src/combat_contact_identity.h"
#include "../mod/src/strike_motion.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
constexpr double pi=3.141592653589793;
int checks=0,failures=0;
struct Label { const char* what; int hz,feed,hand; bool two; };
void expect(bool ok,const char* rule,const Label& l){
    ++checks;
    if(ok)return;
    if(++failures<=12)
        std::fprintf(stderr,"FAIL %s | %s, %d Hz, feed %d, wiggle hand %d cm, %d hand(s), %s\n",
            rule,l.what,l.hz,l.feed,l.hand,l.two?2:1,combat_style::classic()?"Classic":"Realism");
}

struct Pose { double yaw=0,side=0,forward=0,up=0; };
struct Sample {
    double t=0;
    bool swing=false,recognized=false,driven=false,active=false,refused=false,arcs=false;
    std::uint64_t pass=0;
    int turns=0;
    // The same two questions judgeBlade asks before it queues a touch.
    bool open()const{return !active && !refused;}
};
struct Player {
    bool two;
    atk::Cfg cfg{};
    atk::Intent intent{};
    combat_contact::BladePass pass{};
    strike_motion::ContactSamples samples{};
    explicit Player(bool two):two(two){cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;}
    Sample step(double t,double packet,const Pose& p){
        const auto now=std::uint64_t(41000+std::llround(1000.*t));
        const auto ns=61000000000LL+std::llround(1.e9*packet);
        const float head[3]={0.f,1.65f,-.3f};
        const float grip[3]={float(.01*p.side),1.15f+float(.01*p.up),-.6f-float(.01*p.forward)};
        const double y=p.yaw*pi/360.;
        const float q[4]={0.f,float(-std::sin(y)),0.f,float(std::cos(y))};
        const auto hand=atk::relativeGrip(grip,head);
        const auto tip=atk::relativeTip(grip,q,head,72.f);
        const atk::V3 hands[2]={{hand.x,hand.y-10.f,hand.z},hand};
        Sample s;s.t=t;
        samples.sample(intent,now,tip,hand,true,true,ns);
        s.swing=(intent.step(now,tip,hands,two,0.f,cfg,true,false,!combat_style::classic())&atk::E_SWING)!=0;
        s.pass=pass.sample(now,intent.motionAt,intent.swingBeganAt,s.swing,intent.armed,
                           intent.lastSpeed<cfg.rearmSpeed,intent.turns,40);
        const auto motion=strike_motion::measure(intent,now,s.pass,&cfg);
        s.recognized=pass.recognizedPass && !pass.rearmed;
        s.driven=s.pass && !pass.rearmed &&
            (strike_motion::drivenContact(intent,now,s.pass,motion,cfg,pass.recognizedPass,4.f) ||
             samples.trace.finishes(intent,now,s.pass,cfg,pass.recognizedPass,2.5f));
        const float origin[3]{};
        auto& rhythm=samples.rhythm;
        rhythm.update(now,ns,tip,hand,s.swing?s.pass:0,samples.arcs,atk::relativeGrip(grip,origin));
        // As in combatFrame: every pass alive during a repeat is refused.
        s.active=rhythm.active(now);
        if(s.active)rhythm.refuse(s.pass);
        s.refused=rhythm.rejected(s.pass);
        s.arcs=samples.arcs.suppress(now);
        s.turns=rhythm.count;
        return s;
    }
};

// Controller packets and game polls run at their own rates.
enum Feed { Locked, Tracking72, Dropped, Repeated, FeedCount };
double packetAt(int feed,int i,int hz){
    if(feed==Tracking72)return std::floor(72.*i/hz+.1)/72.;
    if(feed==Repeated && i%9==4)return double(i-1)/hz;
    return double(i)/hz;
}
bool skipped(int feed,int i){return feed==Dropped && ((i%11)+11)%11==3;}

// Two seconds of short sweeps, ending at a crest at t=0.
constexpr double beat=4.;
Pose sweep(double t,double hand){
    const double c=std::cos(2*pi*beat*t);
    return {22*c,hand*c};
}
constexpr double lull=.117,onset=lull,expiry=.265,start=onset+.220,contact=onset+.250;
enum Exit {
    SlowCut,        // the recorded cut
    ArmCut,         // the same timing, with less wrist
    HeldBlade,      // sweeps end in a still guard
    SlowPush,       // a guard pushed out slowly
    SameArc,        // one more sweep over the same arc, only slower
    ShortSlide,     // drifts on, never leaving the volume of the sweeps
    FirmPush,       // a guard carried well forward, below strike speed
};
Pose after(int exit,double t,double hand){
    Pose p{22,hand};
    if(exit==HeldBlade)return p;
    // Come off the crest slowly. The tip is too slow for a stroke, and the
    // grip and blade together move too much to count as a settled guard.
    const double run=std::max(0.,t-lull),k=run/.220,cubed=k*k*k;
    const double off=(exit==SlowCut || exit==ArmCut ? t : std::min(t,lull))/lull;
    p.yaw-=4.5*off;p.side-=3.2*off;
    if(exit==SlowCut){
        p.side-=18.5*cubed;p.yaw-=3.5*cubed;
    }else if(exit==ArmCut){
        p.side-=23*cubed;
    }else if(exit==SlowPush){
        p.forward+=16*run;p.yaw-=6*run;
    }else if(exit==SameArc){
        p.yaw-=35*std::min(1.,run/.50);p.side-=std::min(1.,run/.50)*hand;
    }else if(exit==ShortSlide){
        p.yaw-=16*std::min(1.,run/.25);p.side-=1.5*std::min(1.,run/.25);
    }else if(exit==FirmPush){
        p.forward+=45*run;p.yaw-=6*run;
    }
    return p;
}
std::vector<Sample> play(int hz,int feed,double hand,bool two,int exit,double seconds){
    Player player(two);
    std::vector<Sample> out;
    for(int i=-2*hz;i<=int(std::ceil(seconds*hz));++i){
        if(skipped(feed,i))continue;
        const double packet=packetAt(feed,i,hz);
        const auto s=player.step(double(i)/hz,packet,packet<=0?sweep(packet,hand):after(exit,packet,hand));
        if(i>=0)out.push_back(s);
    }
    return out;
}
const int rates[]={60,72,80,90,120,144};

void recordedCut(bool two,int hz,int feed,int hand,int exit){
    const Label l{exit==ArmCut?"arm cut":"slow start",hz,feed,hand,two};
    const auto run=play(hz,feed,hand,two,exit,contact+.045);
    expect(run.front().active,"the sweeps themselves must be refused first",l);
    // The gate may stay shut early in the movement. By the recorded contact
    // the hand has left the volume of the sweeps and it must be open.
    bool late=false,usable=false;
    for(const auto& s:run){
        if(s.t<contact-.5/hz)continue;
        late=true;
        if(s.recognized && s.driven && !s.arcs && s.open())usable=true;
    }
    expect(late,"no sample at the contact",l);
    expect(usable,"a committed cut keeps the refusal of the sweeps before it",l);
}
// Prove the scenario reaches the timed end of the repeat with its turns still
// stored. Without this the case above could pass by a different route.
int timedOut(bool two,int hz,int feed,int hand,int exit){
    const auto run=play(hz,feed,hand,two,exit,contact);
    for(size_t i=1;i<run.size();++i)
        if(run[i-1].active && !run[i].active)return run[i].turns>=2;
    return 0;
}
void spent(bool two,int hz,int feed,int hand,int exit,const char* name){
    const Label l{name,hz,feed,hand,two};
    const auto run=play(hz,feed,hand,two,exit,.70);
    expect(run.front().active,"negative control needs a refused repeat",l);
    // Include a pass that began while the sweeps were still being refused.
    std::vector<std::uint64_t> old;
    for(const auto& s:run){
        if(s.active && (old.empty() || old.back()!=s.pass))old.push_back(s.pass);
        if(std::find(old.begin(),old.end(),s.pass)!=old.end())
            expect(!s.open(),"a refused pass was handed back without a new cut",l);
    }
}
// Carrying a guard well forward may leave the volume of the sweeps, as it
// already could during a repeat. It still never has the motion of a strike.
void pushed(bool two,int hz,int feed,int hand){
    const Label l{"firm push",hz,feed,hand,two};
    for(const auto& s:play(hz,feed,hand,two,FirmPush,.70))
        expect(!(s.open() && (s.driven || s.swing)),"a push became a strike",l);
}
// Sweeps that never stop. No pass that was refused may become usable, also
// not in the short intervals where a curved sweep outlasts the detector.
void endless(bool two,int hz,int feed){
    for(int mode=0;mode<5;++mode){
        const Label l{"endless sweeps",hz,feed,mode,two};
        Player player(two);
        for(int i=-hz/5;i<=hz*3;++i){
            if(skipped(feed,i))continue;
            const double packet=packetAt(feed,i,hz),t=std::max(0.,packet);
            const double a=2*pi*3.45*t+.5*std::sin(8*t),c=std::cos(a),v=std::sin(a);
            Pose p{24*c,2*c};
            if(mode==1)p={35*c,10*c,6*std::sin(9*t),4*v};
            if(mode==2)p={53*c,14*c,2*v,8*std::sin(9*t)};
            if(mode==3)p={22*c,c,0,5*v};
            if(mode==4)p={44*c,7*c,2*v,7*std::sin(9*t)};
            const auto s=player.step(double(i)/hz,packet,p);
            if(t>1.65)expect(!s.open(),"sustained sweeps reached a usable touch",l);
        }
    }
}
// Release only the old refusal. Resuming the sweeps is found again at once,
// because the turns before the release were not forgotten.
void resumed(int hz){
    using R=strike_motion::SwordRhythm;
    R r{};
    const auto at=[&](double cm,double yaw,double t){
        R::Pose p{};p.hand=atk::v3(float(cm),0,-30);p.at=R::Time(1.e9*(1.+t));
        p.point=atk::v3(float(32*std::sin(yaw*pi/180)),float(32*std::cos(yaw*pi/180)),0);p.room=p.hand;
        return p;
    };
    r.begin(at(0,0,0),1000);
    for(int i=0;i<4;++i){
        const double s=i%2?1:-1;
        r.legs[i]={at(4*s,22*s,-.12*(i+1)),at(-4*s,-22*s,-.12*i),25.f,8.f};
    }
    r.count=4;r.reason=0;r.refuse(77);
    r.base=at(4,22,0);r.peak=r.prev=r.moving=at(-6,10,.27);r.tick=1270;
    strike_motion::RepeatedArc none{};
    const Label l{"release after expiry",hz,0,0,true};
    const auto far=at(-34,-12,.27+1./hz);
    r.update(1270+1000/hz,far.at,atk::add(far.hand,atk::mul(far.point,72.f/32.f)),far.hand,0,none,far.room);
    expect(!r.rejected(77),"a cut out of the old volume ends the refusal",l);
    expect(r.count==4,"the release must not erase the recent turns",l);
}
}
int main(){
    for(bool classic:{false,true}){
        combat_style::useClassic=classic;
        int reached=0,cases=0;
        for(int hz:rates)for(int feed=0;feed<FeedCount;++feed)for(bool two:{false,true}){
            for(int hand:{2,4})for(int exit:{SlowCut,ArmCut}){
                recordedCut(two,hz,feed,hand,exit);
                reached+=timedOut(two,hz,feed,hand,exit);++cases;
            }
            for(int hand:{2,4}){
                spent(two,hz,feed,hand,HeldBlade,"held guard");
                spent(two,hz,feed,hand,SlowPush,"slow push");
                spent(two,hz,feed,hand,SameArc,"same arc again");
                spent(two,hz,feed,hand,ShortSlide,"short slide");
                pushed(two,hz,feed,hand);
            }
            endless(two,hz,feed);
        }
        const Label l{"scenario",0,0,0,true};
        std::printf("%s: %d of %d cuts met the timed end of a repeat with stored turns\n",
            classic?"Classic":"Realism",reached,cases);
        expect(reached*2>cases,"the recorded sequence was not reproduced",l);
        for(int hz:rates)resumed(hz);
    }
    std::printf("%s duel strike rhythm: %d checks, %d failed\n",failures?"FAIL":"PASS",checks,failures);
    return failures?1:0;
}
