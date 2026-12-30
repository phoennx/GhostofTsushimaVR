// Synthetic LOCAL poses only. Exercise the motion gate before contact,
// automatic steps and assists. Native damage and headset feel need play tests.
#include "../mod/src/combat_style.h"
#include "../mod/src/combat_contact_identity.h"
#include "../mod/src/strike_motion.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
constexpr double pi=3.141592653589793;
int tested=0;
void require(bool ok,const char* label,int hz,int mode=0,int degrees=0,int wave=0,int hand=0) {
    ++tested;
    if(ok)return;
    std::fprintf(stderr,"FAIL %s, %s %d Hz, mode %d, %d degrees, %d Hz motion, %d cm hand\n",
        label,combat_style::classic()?"Classic":"Realism",hz,mode,degrees,wave,hand);
    std::exit(1);
}

struct Pose {
    double yaw=0,pitch=0,side=0,forward=0,up=0;
};
struct Frame {
    bool swing,drive,suppressed;
    std::uint64_t pass;
};
struct Replay {
    int hz;
    float length;
    bool two;
    atk::Cfg cfg{};
    atk::Intent intent{};
    combat_contact::BladePass pass{};
    strike_motion::ContactSamples samples{};

    Replay(int hz,float length=72.f,bool two=true):hz(hz),length(length),two(two){
        cfg.minSpeed=1.8f;
        cfg.minTravelCm=14.f;
    }
    Frame step(int i,Pose p){return stepAt(i,p,double(i)/hz);}
    Frame stepAt(int i,Pose p,double packet) {
        const auto now=std::uint64_t(41000+std::llround(1000.*i/hz));
        const auto ns=61000000000LL+std::llround(1.e9*packet);
        // Keep the headset and controller in the same moving LOCAL frame.
        const float h[]={float(.5*std::sin(4.*packet)),1.65f,-.3f};
        const float q[]={h[0]+float(.01*p.side),h[1]-.5f+float(.01*p.up),h[2]-.3f-float(.01*p.forward)};
        const double y=p.yaw*pi/360.,x=p.pitch*pi/360.;
        const float rot[]={float(std::sin(x)*std::cos(y)),float(-std::cos(x)*std::sin(y)),
                           float(std::sin(x)*std::sin(y)),float(std::cos(x)*std::cos(y))};
        const auto grip=atk::relativeGrip(q,h);
        const auto tip=atk::relativeTip(q,rot,h,length);
        const atk::V3 hands[]={{grip.x,grip.y-10,grip.z},grip};
        samples.sample(intent,now,tip,grip,true,true,ns);
        const bool swing=intent.step(now,tip,hands,two,0.f,cfg,true,false,!combat_style::classic())&atk::E_SWING;
        const auto id=pass.sample(now,intent.motionAt,intent.swingBeganAt,swing,intent.armed,
                                  intent.lastSpeed<cfg.rearmSpeed,intent.turns,40);
        const auto motion=strike_motion::measure(intent,now,id,&cfg);
        // Give the blade ample station speed so a weak control cannot hide
        // a classifier failure. This measures eligibility, not queued damage.
        const bool driven=id && !pass.rearmed &&
            (strike_motion::drivenContact(intent,now,id,motion,cfg,pass.recognizedPass,4.f) ||
             samples.trace.finishes(intent,now,id,cfg,pass.recognizedPass,2.5f));
        const float origin[3]{};
        samples.rhythm.update(now,ns,tip,grip,swing?id:0,samples.arcs,atk::relativeGrip(q,origin));
        return {swing,driven,samples.arcs.suppress(now),id};
    }
};

enum Motion { Yaw, Pitch, Center, Variable, Skipped, Duplicate, Opposed, Mixed };
void wiggles(int hz) {
    for(int mode:{Yaw,Pitch,Center,Variable,Skipped,Duplicate,Opposed,Mixed}) {
        int swings=0,driven=0;
        for(int wave:{3,4,5,6,7})for(int degrees:{8,10,12,18,24,30,35})for(int hand:{0,2,3,4}){
            if(mode==Variable && wave!=5)continue;
            Replay r(hz,mode==Center?85.f:mode==Variable?32.f:72.f,hand!=0);
            int leaks=0;
            for(int i=-hz/4;i<=hz*2;++i) {
                if(mode==Skipped && i>0 && i%11==3)continue;
                const bool copy=mode==Duplicate && i>0 && i%9==4;
                // Read a 72 Hz stream at a different game update rate.
                const double packet=mode==Mixed?std::floor(72.*i/hz+.1)/72.:double(i-int(copy))/hz;
                const double t=std::max(0.,packet);
                // The varying beat stays between three and seven cycles/s.
                const double phase=2*pi*wave*t+(mode==Variable?4*pi/9*std::sin(9*t):0.);
                const double s=mode==Center?std::sin(phase):std::cos(phase);
                Pose p{degrees*s,0,hand*s};
                if(mode==Pitch)p={0,degrees*s,0,0,hand*s};
                // Opposite grip travel can almost cancel a 10-degree
                // rotation at a short lever, while the actual tip sweeps 17 cm.
                if(mode==Opposed)p.side=-hand*s;
                if(mode==Variable){
                    p.yaw*=.85+.15*std::sin(10*t);
                    p.pitch=.20*degrees*std::sin(phase);
                    p.side=hand*std::cos(phase+.7);
                }
                const auto f=r.stepAt(i,p,packet);
                // Allow the first cut and immediate return. From midpoint
                // of the third stroke, no subsequent motion may escape.
                if(phase<2.5*pi)continue;
                swings+=f.swing;
                driven+=f.drive;
                if((f.swing || f.drive) && !f.suppressed)++leaks;
            }
            require(!leaks,"repeated motion leaked",hz,mode,degrees,wave,hand);
        }
        require(swings && driven,"control did not exercise both motion paths",hz,mode);
    }
}

// At 60 game ticks and 72 tracking packets per second this curve
// puts the first two measured extrema 208 ms apart.
void cadence(){
    Replay r(60);
    int driven=0;
    for(int i=-15;i<=60;++i){
        const double packet=std::floor(72.*i/60+.1)/72.;
        const double phase=6*pi*std::max(0.,packet);
        const auto f=r.stepAt(i,{-12*std::sin(phase),3*std::cos(phase),4*std::cos(phase)},packet);
        if(i<30)continue;
        require(f.suppressed,"uneven tracking cadence",60);
        driven+=f.drive;
    }
    require(driven,"uneven cadence control reached no motion checks",60);
}
enum Cut { Across, Overhead, Wide, Arm, WideOpposed, WideWrist, WindUp, WindUpHold };
void cuts(int hz) {
    const int leg=int(std::lround(.135*hz));
    for(int mode:{Across,Overhead,Wide,Arm,WideOpposed,WideWrist,WindUp,WindUpHold}){
        Replay r(hz,72.f,mode%2);
        const int rise=(mode==WindUp || mode==WindUpHold)?hz/2:0;
        const int hold=mode==WindUpHold?hz/18:0;
        const int strokes=mode==Across || mode==Overhead || rise?2:6;
        std::uint64_t previous=0;
        int swings=0,driven=0;
        for(int i=-hz/4-rise-hold;i<=strokes*leg;++i) {
            const double f=std::cos(pi*std::max(i,0)/leg);
            // Compact cut plus immediate return, then unrestricted chains
            // with either a wide wrist arc or a committed hand translation.
            Pose p{24*f,0,2*f};
            if(mode==Overhead)p={0,24*f,0,0,2*f};
            if(mode==Wide)p={60*f};
            if(mode==Arm)p={12*f,0,16*f};
            if(mode==WideOpposed)p={55*f,0,-4*f};
            if(mode==WideWrist)p={55*f};
            if(rise)p.yaw-=24*std::clamp(-double(i+hold)/rise,0.,1.);
            const auto frame=r.step(i,p);
            require(!frame.suppressed,"intentional slash blocked",hz,mode);
            require(!r.samples.rhythm.active(r.intent.lastNow),"sustained veto on an intentional cut",hz,mode);
            if(i<=0)continue;
            if(frame.swing && frame.pass!=previous){++swings;previous=frame.pass;}
            if(frame.drive)++driven;
            if(i%leg==0){
                require(swings && driven,"cut needs a distinct recognized pass and drive",hz,mode);
                swings=driven=0;
            }
        }
    }
}

enum Exit { Rest, Push, Lateral, Vertical, FollowThrough };
void escape(int hz) {
    for(int mode:{Rest,Push,Lateral,Vertical,FollowThrough}){
        Replay r(hz);
        // End on the positive crest, where measuring only net direction
        // from the opposite crest can hide a clean cut in a new plane.
        for(int i=-hz;i<=0;++i)r.step(i,{22*std::cos(8*pi*i/hz)});
        require(r.samples.arcs.suppress(r.intent.lastNow),"missing repeated lead-in",hz,mode);
        int i=0;
        if(mode==Rest) {
            for(;i<hz/4;++i)r.step(i+1,{22});
            require(!r.samples.arcs.suppress(r.intent.lastNow),"quiet poses did not clear history",hz);
        }
        int open=0;
        for(int j=1;j<=std::ceil(.14*hz);++j) {
            const double progress=std::min(1.,j/(.14*hz));
            Pose p{22};
            if(mode==Rest)p.yaw-=44*progress;
            if(mode==Push)p.forward=35*progress;
            if(mode==Lateral)p.side=-35*progress;
            if(mode==Vertical)p.pitch=65*progress;
            if(mode==FollowThrough)p.yaw-=120*progress;
            const auto frame=r.step(i+j,p);
            if(frame.drive && !frame.suppressed && !r.samples.rhythm.active(r.intent.lastNow))++open;
        }
        require(open,"fresh cut never escaped during its approach",hz,mode);
    }
}
// The hit path has the additional evidence of an actual contact. Do not
// turn the preparation of an ordinary slash into a spent first cut.
void contactHistory(int hz) {
    const int leg=int(std::lround(.145*hz));
    for(int touch:{-1,leg/2,leg}){
        Replay r(hz);
        for(int i=-hz/3;i<=4*leg;++i) {
            r.step(i,{24*std::cos(pi*std::max(i,0)/leg)});
            if(i<0 || (i!=touch && (i<leg || i%leg!=leg/2)))continue;
            const int stroke=i/leg;
            const bool repeated=stroke>=3 || (stroke==2 && touch==leg/2);
            auto &a=r.samples.arcs;
            const auto tick=r.intent.lastNow;
            require(a.refuseContact(tick)==repeated,"contact after preparation",hz,touch,stroke);
            require(a.refuseContact(tick)==repeated,"second target on same sample",hz,touch,stroke);
        }
        for(int i=1;i<=hz/4;++i)r.step(4*leg+i,{24});
        for(int i=1;i<=leg/2;++i)r.step(4*leg+hz/4+i,{24*std::cos(pi*i/leg)});
        require(!r.samples.arcs.refuseContact(r.intent.lastNow),"new attack after rest",hz,touch);
    }
}
void handOnly(int hz) {
    Replay steady(hz),side(hz),up(hz);
    int driven=0;
    for(int i=0;i<=hz;++i) {
        const auto idle=steady.step(i,{});
        require(!idle.swing && !idle.drive && !idle.suppressed,"walking with a still blade",hz);
        const double d=7.5*std::cos(2*pi*6*i/hz);
        const auto a=side.step(i,{0,0,d}),b=up.step(i,{0,0,0,0,d});
        if(i<hz/3)continue;
        require(a.suppressed && b.suppressed,"short repeated hand translations",hz);
        driven+=a.drive;
    }
    require(driven,"short slide control reached no motion checks",hz);
}
// One outlying packet in a quiet controller history cannot establish
// the first two strokes and turn the next deliberate cut into a repeat.
void spike(int hz){
    const int leg=int(std::lround(.135*hz));
    for(bool copy:{false,true}){
        if(copy && hz<72)continue;
        Replay r(hz);
        int driven=0,swings=0;
        for(int i=-hz/3;i<=leg;++i){
            const bool duplicate=copy && i==-4;
            const double f=.5-.5*std::cos(pi*std::max(i,0)/leg);
            const Pose p=i==-5 || duplicate ? Pose{8} : Pose{35*f,0,3*f};
            const auto a=r.stepAt(i,p,double(i-int(duplicate))/hz);
            if(i<=0)continue;
            require(!a.suppressed,"isolated spike blocked a real slash",hz,copy);
            require(!r.samples.rhythm.active(r.intent.lastNow),"spike counted as multiple returns",hz,copy);
            driven+=a.drive;
            swings+=a.swing;
        }
        require(swings && driven,"missing slash after spike",hz,copy);
    }
}
// Losing a crest shortens the observed angle dramatically. A gap in
// time must not turn a large wrist cut into a series of small reversals.
void sparseTracking() {
    struct Case { int hz, repeat, period, cycles, degrees, phase, contact; };
    for(auto c:{Case{36,1,4,6,50,1,15},Case{45,1,4,5,50,0,16},
                Case{45,1,4,6,55,1,23},Case{45,2,4,6,50,1,16},
                Case{90,2,3,6,50,0,35}}) {
        Replay r(c.hz);
        for(int i=-c.hz/3;i<=c.contact;++i){
            const int j=i>0 && i%c.period<=c.repeat ? i-i%c.period : i;
            const double t=double(j)/c.hz;
            const double y=c.degrees*std::cos(std::min(6*pi,2*pi*c.cycles*std::max(t,0.))+c.phase*pi/2);
            r.stepAt(i,{y},t);
            if(i>0 && i<=2)r.samples.arcs.refuseContact(r.intent.lastNow);
        }
        require(!r.samples.arcs.refuseContact(r.intent.lastNow),"skipped crest blocked full cut",c.hz,c.period,c.degrees,c.cycles);
    }
    // Regular short beats still need to be recognized with sparse input.
    for(int hz:{36,45,72,90})for(int count:{1,2}) {
        Replay r(hz);
        int checked=0;
        for(int i=-hz/4;i<=2*hz;++i){
            const int j=i>0 && i%4<=count ? i-i%4 : i;
            const double t=double(j)/hz;
            r.stepAt(i,{20*std::cos(8*pi*std::max(0.,t))},t);
            const bool deny=r.samples.arcs.refuseContact(r.intent.lastNow);
            if(i>=hz && deny)++checked;
        }
        require(checked>hz/2,"duplicate stream lost compact history",hz,count);
    }
}
void discontinuities() {
    Replay r(72);
    for(int i=0;i<=72;++i)r.step(i,{24*std::cos(8*pi*i/72)});
    const auto arc=r.samples.arcs;
    const auto now=r.intent.lastNow;
    require(arc.suppress(now) && !arc.suppress(now+100),"stale suppression",72);
    const auto last=62000000000LL; // Packet 72 at 72 Hz, one second after the epoch.
    auto duplicate=arc;
    duplicate.push(now+40,last,{88,72,0},{88,0,0});
    require(duplicate.suppress(now+40) && !duplicate.suppress(now+80),
            "duplicate changed or renewed a rejection",72);
    for(int mode=0;mode<7;++mode) {
        auto test=arc;
        auto tip=r.intent.tp[r.intent.n-1],grip=r.intent.grip[r.intent.n-1];
        auto ns=last+14000000;
        auto tick=now+14;
        if(mode==0)ns=0;
        if(mode==1)ns=last-1;
        if(mode==2)tick=now+125;
        if(mode==3)ns=last+125000000;
        if(mode==4)tip.x=std::numeric_limits<float>::quiet_NaN();
        if(mode==5)tip=grip;
        if(mode==6)tick=now-1;
        test.push(tick,ns,tip,grip);
        require(!test.suppress(tick),"invalid packet retained a stale rejection",72,mode);
    }
}
// HMD rotation, changing tracking cadence, both styles, two-handed wrist
// oscillation, hand translation, and deliberate large arm strokes. No video,
// save or telemetry is needed for these production-classifier regressions.
void rhythmCases(int hz){
    using R=strike_motion::SwordRhythm;
    for(bool two:{false,true})for(int stream:{60,72,90,120,144,240})for(int phase:{0,1,2}){
        for(int mode=0;mode<9;++mode){
            Replay r(hz,72.f,two);
            for(int i=-hz/5;i<=hz*3;++i){
                double packet=std::floor(double(i)*stream/hz+phase*.31)/stream;
                double t=std::max(packet,0.),angle=2*pi*3.45*t+.50*std::sin(8*t);
                double c=std::cos(angle),v=std::sin(angle),h=std::sin(9*t);
                Pose pose{24*c,0,2*c};
                if(mode==1)pose={35*c,17*v,10*c,6*h,4*v};
                if(mode==2)pose={53*c,18*v,14*c,2*v,8*h};
                if(mode==3)pose={48*c,31*h*c,9*c,5*v,12*h};
                if(mode==4)pose={22*c,0.,c,0,5*v};
                if(mode==5)pose={44*c,22*v,7*c,2*v,7*h};
                if(mode==6)pose={54*c+8*h,19*c,9*c,3*v,4*h};
                if(mode==7)pose={12*c,7*v,17*c,0,2*h}; // deliberate arm-driven cuts
                if(mode==8)pose={74*std::cos(4*pi*t),0,18*std::cos(4*pi*t)};
                r.stepAt(i,pose,packet);
                bool blocked=r.samples.rhythm.active(r.intent.lastNow);
                if(mode>=7)require(!blocked,"committed arm cut lost",hz,mode,stream,phase,two);
                else if(t>1.65)require(blocked,"sustained flail escaped",hz,mode,stream,phase,two);
            }
        }
    }
    for(int test=0;test<4;++test){
        R rhythm{};
        strike_motion::RepeatedArc arcs{};
        for(int i=0;i<=3*hz;++i){
            const double t=i/double(hz),phase=8*pi*t;
            atk::V3 grip{float(7*std::sin(phase)),0.f,-30.f},offset{0,72,0};
            auto room=grip;
            if(test==0)room={0,0,-30};       // head only
            if(test==1)grip={0,0,-30};       // walking, constant body pose
            if(test==2)grip=room={};         // rapid fire recognitions without movement
            auto ns=1000000000LL+std::llround(t*1e9);
            auto now=std::uint64_t(5000+std::llround(1000*t));
            atk::V3 tip=atk::add(grip,offset);
            arcs.push(now,ns,tip,grip);
            bool active=rhythm.update(now,ns,tip,grip,now,arcs,room);
            if(test<3)require(!active,"head, steps, or recognition alone created a veto",hz,test);
            if(test==3 && t>1.0)require(active,"rapid hand-only flailing escaped",hz,test);
            unsigned turns=rhythm.count;
            rhythm.update(now,ns,tip,grip,now+1,arcs,room);
            require(turns==unsigned(rhythm.count),"duplicate view counted as a turn",hz,test);
        }
    }
    for(int mode=0;mode<4;++mode){
        Replay r(hz);
        for(int i=-2*hz;i<=0;++i)r.step(i,{28*std::cos(8*pi*i/hz)});
        auto &rhythm=r.samples.rhythm;
        auto last=r.intent.lastNow;
        require(rhythm.active(last),"oscillating setup",hz,mode);
        rhythm.refuse(last);
        require(rhythm.rejected(last)&&!rhythm.rejected(last+1),"pass ownership",hz,mode);
        if(!mode){
            for(int i=1;i<=std::ceil(hz*.11);++i)r.step(i,{28});
            require(!rhythm.active(r.intent.lastNow),"settled guard still denied",hz);
            require(rhythm.rejected(last),"spent swing after settling",hz);
        }else if(mode==1){
            r.step(hz/4,{28});require(!rhythm.active(r.intent.lastNow),"tracking gap",hz);
        }else if(mode==2){
            const auto s=rhythm.prev.at;
            rhythm.update(last+10,s-1,{}, {},0,r.samples.arcs,{});
            require(!rhythm.active(last+10)&&!rhythm.count,"invalid pose",hz);
        }else {
            int i=0;
            for(;i<std::ceil(.11*hz);++i)r.step(i+1,{28,0,0,30*(i+1)/(.11*hz)});
            require(!rhythm.active(r.intent.lastNow),"deliberate thrust",hz);
        }
    }
}

}
int main(){
    for(bool classic:{false,true}) {
        combat_style::useClassic=classic;
        for(int hz:{36,45,60,72,80,90,120,144}) {
            wiggles(hz);
            cuts(hz);
            contactHistory(hz);
            handOnly(hz);
            spike(hz);
            escape(hz);
        }
        for(int hz:{20,24,30,36,45,60,72,80,90,120,144,165,240})rhythmCases(hz);
        sparseTracking();
        cadence();
        discontinuities();
    }
    std::printf("PASS repeated arc checks %d, Realism and Classic, 13 update rates, 6 XR streams\n",tested);
}
