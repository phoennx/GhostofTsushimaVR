#include "scabbard_slide.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace scabbard_slide;
static constexpr float katana=.72f,grip=.2f;
static auto clear=[](const Pose&,const Pose&,float,float,Contact&){return true;};
static auto unknown=[](const Pose&,const Pose&,float,float,Contact&){return false;};

static float shake(float t) {
    // An upward bump with the sheath mouth pointing down: 11 cm of continuous
    // hand travel over 150 ms; no invented gravity inversion or velocity seed.
    if(t<=0 || t>=.15f)return 0;
    const float sine=std::sin(3.14159265f*t/.15f);
    return .11f*sine*sine;
}
static State shakeOut(int hz,float& when,bool inverted=true) {
    State s;Pose r;r.guard={0,0,1.7f};r.out={0,0,inverted?-1.f:1.f};
    const float dt=1.f/hz;
    unsigned exits=0;
    for(int i=0;i<hz*2;++i){
        const float t=i*dt;
        r.guard.z=1.7f+shake(t-.1f);
        if(s.railStep(r,r.guard,dt,katana,grip)){++exits;when=t;}
        if(t<.09f)assert(!s.loose && s.extension==0);
    }
    assert(exits==unsigned(inverted));return s;
}
static V end(const Pose& p,float d){return add(p.guard,mul(p.out,d));}
static float lowest(const Pose& p){return std::min(end(p,-katana).z,end(p,grip).z)-.015f;}

// One real swept test at each endpoint. This planar witness is exact for the
// aligned released rod, including the pommel touching before the guard.
static bool floorSweep(const Pose&a,const Pose&b,float bladeLength,float hiltLength,Contact& hit) {
    assert(std::fabs(bladeLength-katana)<.0001f && std::fabs(hiltLength-grip)<.0001f);
    for(float d:{-bladeLength,hiltLength}){
        const V old=end(a,d),next=end(b,d);
        const float height=old.z-.015f,delta=next.z-old.z;
        if(delta>=-.0000001f||height+delta>=0)continue;
        const float f=std::clamp(height/-delta,0.f,1.f);
        if(f>=hit.fraction)continue;
        hit.fraction=f;hit.normal={0,0,1};hit.point=add(old,mul(sub(next,old),f));hit.point.z=0;
        hit.staticWorld=true;
    }
    return true;
}
// Run the packet detector and rail together. Controller samples may repeat
// across simulation ticks; the release and grab window stay in seconds.
static void flickCases(int simulationHz,int inputHz,bool downward){
    const float dt=1.f/simulationHz;
    Flick physical;
    State state;
    Pose rail; rail.guard={0,0,1.3f}; rail.out={1,0,0}; rail.side={0,1,0};
    float maxShown=0,lastShown=0;int opens=0;float openAt=0,closedAt=0;
    bool blockedOnce=false;
    for(int i=0;i<simulationHz*2;++i){
        const float t=i*dt;
        const int packet=i*inputHz/simulationHz;
        const float sample=float(packet)/inputHz;
        const float f=std::clamp((sample-.3f)/.09f,0.f,1.f);
        const float wave=std::sin(f*3.14159265f);
        V hand{0,(downward?-.062f:.062f)*wave,0};
        const float theta=.12f*wave;
        rail.out={std::cos(theta),0,std::sin(theta)};
        rail.guard={.8f*t,hand.y,1.3f}; // stick locomotion
        const bool opened=physical.step(1000000000ull+uint64_t(packet)*1000000000ull/inputHz,hand,rail.out,hand);
        if(opened){++opens;openAt=t;}
        assert(!state.railStep(rail,hand,dt,katana,grip,opened));
        if(state.extension>.025f && !blockedOnce) {state.limitTo(.024f);blockedOnce=true;}
        maxShown=std::max(maxShown,state.extension);
        if(t>.56f && t<.96f) assert(state.extension>.10f);
        if(t>1.f && lastShown>0 && !state.extension)closedAt=t;
        lastShown=state.extension;
    }
    assert(opens==1 && blockedOnce && maxShown>.10f && closedAt-openAt>1.35f && closedAt-openAt<1.65f);
    std::printf("%d/%d Hz %s flick: one presentation, %.1f cm, returned after %.2f s\n",
                simulationHz,inputHz,downward?"down":"up",100*maxShown,closedAt-openAt);
}
// Rotate about controller X from -angle to +angle and back, with 8 cm
// between the wrist pivot and the tracked grip. Also exercise a fixed grip.
static int xRoll(int hz,float degrees,float pivot){
    Flick detector;int pops=0;
    for(int i=0;i<hz;++i){
        const float t=float(i)/hz;
        const float pulse=std::sin(3.14159265f*std::clamp((t-.35f)/.105f,0.f,1.f));
        const float angle=degrees*.01745329f*(2.f*pulse-1.f);
        const V hand{0,-std::sin(angle)*pivot,std::cos(angle)*pivot};
        const float q[]{std::sin(angle*.5f),0,0,std::cos(angle*.5f)};
        pops+=detector.step(1000000000ull+uint64_t(i)*1000000000ull/hz,hand,gripUp(q),hand);
    }
    return pops;
}
static void smallRollsAndTracking(int hz){
    for(float degrees:{-9.f,9.f,-12.f,12.f,-16.f,16.f,-24.f,24.f}){
        assert(xRoll(hz,degrees,0)==0);
        assert(xRoll(hz,degrees,.08f)==0 && xRoll(hz,degrees,.12f)==0);
    }
    Flick sparse;
    constexpr uint64_t low=1000000000u,period=27777778u;
    for(int k=0;k<3;k++)sparse.step(low+k*period,{},{0,1,0},{});
    assert(Flick::doubleInterval(2*period,period,period));
    assert(!Flick::doubleInterval(3*period,period,period) && !Flick::doubleInterval(2*period+4000000,period,period));
    auto stalled=sparse;
    stalled.step(low+4*period,{},{0,1,0},{});
    assert(stalled.count==1);
    sparse.step(low+4*period,{},{0,1,0},{},true);
    assert(sparse.count==4);
    Flick missed,rewound,invalid,sideReturn;
    const uint64_t start=1000000000ull;const V axis{0,0,1},peak{0,.06f,0};
    for(auto* f:{&missed,&rewound,&invalid,&sideReturn}){
        assert(!f->step(start,{},axis,{}));
        assert(!f->step(start+22000000,{0,.028f,0},axis,{0,.028f,0}));
        assert(!f->step(start+44000000,peak,axis,peak));
    }
    assert(!missed.step(start+100000000,{},axis,{}));
    assert(!rewound.step(start+30000000,{},axis,{}));
    assert(!rewound.step(start+66000000,{},axis,{}));
    assert(!invalid.step(0,{},axis,{}));
    assert(!invalid.step(start+66000000,{},axis,{}));
    const V sideways{.04f,.035f,0};
    assert(!sideReturn.step(start+66000000,sideways,axis,sideways));
    Flick spike;
    for(int i=0;i<hz;++i){
        const V oneBadPacket{0,i==hz/2?.061f:0.f,0};
        assert(!spike.step(start+uint64_t(i)*1000000000ull/hz,oneBadPacket,axis,oneBadPacket));
    }
    std::printf("%d Hz: small and large X rotations, tracking gaps and sideways rebounds produce zero pops\n",hz);
}
static void normalMotion(int hz){
    Flick physical[6];
    for(int i=0;i<hz*4;++i){
        float t=float(i)/hz,cycle=6.2831853f*1.8f*t,tilt=.14f*std::sin(cycle);
        const V armSwing{.014f*std::cos(cycle),.034f*std::sin(cycle),.12f*std::sin(.5f*cycle)};
        const V head{.04f*std::sin(cycle),.038f*std::cos(cycle),t*.3f};
        const V axis{std::cos(tilt),std::sin(tilt),0};
        const uint64_t ns=1000000000ull+uint64_t(i)*1000000000ull/hz;
        assert(!physical[0].step(ns,armSwing,axis,add(head,armSwing))); // Walking with actual hand swing and head bob.
        assert(!physical[1].step(ns,mul(head,-1.f),{1,0,0},{}));       // Only head turned/shifted.
        const float raise=std::clamp((t-.4f)/.10f,0.f,1.f);
        const V hand{0,.085f*raise,0},wrist{std::cos(.52f*raise),0,std::sin(.52f*raise)};
        assert(!physical[2].step(ns,hand,wrist,hand));                 // Brisk lift/reorient then hold.
        const V little{.012f*std::sin(cycle*2),.012f*std::sin(cycle*2),0};
        assert(!physical[3].step(ns,little,axis,little));               // Barely moving hand.
        const float sideways=t*.5f+.06f*std::sin(3.f*cycle);V side{sideways,0,0};
        assert(!physical[4].step(ns,side,{1,0,0},side));             // Lateral jostle and recoil.
        // A 31 cm upper arm and 28 cm forearm can produce a sharp-looking
        // vertical reversal during a regular running stride with a bent elbow.
        const float phase=6.2831853f*1.57f*t;
        const float shoulder=(15.f+40.f*std::sin(phase))*.01745329f,elbow=shoulder+1.5707963f;
        const V stride{.025f*std::cos(phase),-.31f*std::cos(shoulder)-.28f*std::cos(elbow),
                       -.31f*std::sin(shoulder)-.28f*std::sin(elbow)};
        const float q[]{std::sin(elbow*.5f),0,0,std::cos(elbow*.5f)};
        assert(!physical[5].step(ns,stride,gripUp(q),add(stride,{0,1.65f+.03f*std::cos(2.f*phase),.12f*t})));
    }
    std::printf("%d Hz: walking, head-only movement, lifting, small and lateral motion produce zero pops\n",hz);
}
static void actualGrabWindow(int hz){
    State s;Pose r;r.out={1,0,0};r.side={0,1,0};
    const float dt=1.f/hz;
    for(int i=0;i<hz*5;++i){
        const float t=i*dt;
        const bool visible=t>=1.9f && !(t>2.13f&&t<2.57f);
        assert(!s.railStep(r,{},dt,katana,grip,i==hz/3,visible));
        if(t>.5f&&t<.88f)s.limitTo(.007f);        // wall blocks all but 7 mm
        if(t>1.15f&&t<3.35f)assert(s.extension>.10f); // includes a late/temporarily lost mesh
        if(t>4.f)assert(s.extension==0&&!s.presenting());
    }
}
static void longGrabPause(int hz){
    const float dt=1.f/hz;
    for(bool blocked:{false,true}){
        State state;Pose rail;rail.out={1,0,0};rail.side={0,1,0};
        float seen=0,firstRetraction=0;
        for(int i=0;i<10*hz;++i){
            const float t=i*dt;const bool waiting=t<6.5f;
            const bool visible=!blocked || !waiting,grabbable=blocked || !waiting;
            const float before=state.extension;
            state.railStep(rail,{},dt,katana,grip,i==hz/3,visible,grabbable);
            if(blocked && waiting)state.limitTo(std::min(.007f,state.extension));
            if(t>1.f && waiting)assert(state.presenting());
            if(!firstRetraction && state.extension<before && !waiting)firstRetraction=t;
            if(visible && grabbable && before>=.115f*.9f && !firstRetraction)seen+=dt;
        }
        assert(firstRetraction>0 && seen>=1.05f-.0001f && seen<1.05f+2.f*dt);
        assert(!state.presenting() && state.extension==0);
        std::printf("%d Hz: %.3f s of reachable hilt after a %s pause over six seconds\n",
                    hz,seen,blocked?"clearance":"right-hand tracking");
    }
    State absent;Pose rail;
    for(int i=0;i<8*hz;++i)absent.railStep(rail,{},dt,katana,grip,i==hz/3,false,true);
    assert(!absent.presenting() && absent.extension==0);
}
static void gentleTilt(int hz){
    State state;Flick physical;
    Pose r;r.side={0,1,0};float outAt=0;
    for(int i=0;i<hz*3;++i){
        const float dt=1.f/hz,t=i*dt;
        float theta=std::min(t,1.f)*1.5708f;
        r.out={std::cos(theta),0,-std::sin(theta)};
        assert(!physical.step(uint64_t(i+1)*1000000000ull/hz,{},r.out,{}));
        if(state.railStep(r,{},dt,katana,grip))outAt=t;
    }
    assert(outAt>1.5f && outAt<1.75f);
    std::printf("%d Hz: slow inversion releases after %.2f s\n",hz,outAt);
    State rocking,blocked; // four separate brief inversions cannot add up to a release.
    for(int i=0;i<hz*3;++i){
        const float t=float(i)/hz;
        const float angle=(24.f+10.f*std::cos(6.2831853f*2.f*t))*.01745329f;
        r.out={std::sin(angle),0,-std::cos(angle)};
        rocking.railStep(r,{},1.f/hz,katana,grip);
        assert(rocking.extension==0 && !rocking.loose);
        r.out={0,0,-1};
        blocked.railStep(r,{},1.f/hz,katana,grip,false,true,true,false);
        assert(blocked.extension==0 && !blocked.loose);
    }
}
// A short up/down bump with mild horizontal drift and wrist tilt was lost
// whenever the sampled peak was between updates. Include smaller controls.
static void compactBumps(){
    for(float amplitude:{.030f,.045f,.050f}){
        int count=0,trials=0;
        for(int hz:{45,55,60,72,80,90,120,144})for(int phase=0;phase<8;++phase)
        for(float sign:{-1.f,1.f})for(float angle:{0.f,8.f,12.f})for(float drift:{0.f,.3f}){
            Flick f;int opens=0;
            for(int i=0;i<hz*.8f;++i){
                const float t=(i-phase*.125f)/hz;
                const float pulse=std::sin(3.14159265f*std::clamp((t-.31f)/.11f,0.f,1.f));
                const float theta=angle*.01745329f*pulse;
                const V p{.007f*pulse,sign*amplitude*pulse,.006f*pulse+drift*t};
                const V room=add(p,V{0,1.65f+.012f*std::sin(11.f*t),0});
                const float q[]{std::sin(theta*.5f),0.f,0.f,std::cos(theta*.5f)};
                opens+=f.step(1000000000ull+uint64_t(i)*1000000000ull/hz,p,gripUp(q),room);
            }
            assert(opens<=1);
            count+=opens;++trials;
        }
        std::printf("%.1f cm, 110 ms compact bump: %d/%d presentations\n",100.f*amplitude,count,trials);
        assert(amplitude<.035f ? count==0 : count>=.95f*trials);
    }
}
// Movement starts with a little drift. Test both a quick diagonal pull
// and a strong vertical drop with a pause and a slower partial reversal.
static void outAndBack(){
    int n=0,success=0;
    for(int hz:{45,55,60,72,90,120})for(int phase=0;phase<8;++phase)
    for(float reach:{0.f,.16f})for(float pause:{0.f,.15f})for(float fraction:{.45f,.9f}){
        Flick detector;int opens=0;
        for(int i=0;i<hz;++i){
            const float t=(i-phase*.125f)/hz,elapsed=t-.31f;
            const float up=.085f,back=.135f;
            const float wave=elapsed<0?0.f:elapsed<up?std::sin(1.5707963f*elapsed/up):
                1.f-fraction+fraction*std::cos(1.5707963f*std::clamp((elapsed-up-pause)/back,0.f,1.f));
            const float a=.21f*wave;
            const float q[]{std::sin(a*.5f),0.f,0.f,std::cos(a*.5f)};
            const V p{.11f*t,-.08f*wave+.01f*t,-reach*wave+.05f*t};
            const V room=add(p,V{0,1.65f+.012f*std::sin(11.f*t),0});
            opens+=detector.step(1000000000ull+uint64_t(i)*1000000000ull/hz,p,gripUp(q),room);
        }
        assert(opens<=1);success+=opens;++n;
    }
    std::printf("Forward/down, paused and partial returns: %d/%d presentations\n",success,n);
    assert(success==n);
}
int main() {
    outAndBack();
    compactBumps();
    for(int hz:{90,120,144,165,240})for(int phase=0;phase<8;++phase){
        Flick detector;int pops=0;
        for(int i=0;i<hz;++i){
            const float t=(i-phase/8.f)/hz;
            const float u=std::clamp((t-.36f)/.15f,0.f,1.f);
            const V hand{0,.085f*std::sin(3.14159265f*u),0};
            pops+=detector.step(1000000000ull+uint64_t(i)*1000000000ull/hz,hand,{0,1,0},hand);
        }
        assert(pops==1);
    }
    float earliest=10,latest=0;
    for(int hz:{72,90,120}){
        flickCases(hz,hz,false);flickCases(hz,hz,true);
        flickCases(hz,45,false);flickCases(hz,120,true);
        gentleTilt(hz);normalMotion(hz);smallRollsAndTracking(hz);actualGrabWindow(hz);longGrabPause(hz);
        const float dt=1.f/hz;
        float at=0;State s=shakeOut(hz,at);assert(s.loose && s.extension==katana);
        earliest=std::min(earliest,at);latest=std::max(latest,at);
        // Missing world data does not let the blade fall or accumulate gravity.
        const Pose frozen=s.blade;for(int i=0;i<hz;++i)s.advance(dt,katana,grip,unknown);
        assert(length(sub(frozen.guard,s.blade.guard))==0 && s.loose && !s.touchedFloor);
        const auto g0=s.blade.guard;
        s.advance(dt,katana,grip,clear);
        assert(length(sub(s.blade.guard,g0))<.15f && s.blade.guard.z<g0.z);
        for(int i=0;i<hz*3;++i){s.advance(dt,katana,grip,floorSweep);assert(lowest(s.blade)>-.0003f);}
        assert(std::fabs(lowest(s.blade))<.002f && s.loose && s.touchedFloor);
        for(int kind=0;kind<3;++kind){
            State control=shakeOut(hz,at);
            auto other=[&](const Pose&a,const Pose&b,float blade,float hilt,Contact& c){
                if(!floorSweep(a,b,blade,hilt,c))return false;
                if(kind==0)c.staticWorld=false;               // held casing / avatar
                if(kind==1)c.normal={1,0,0};                  // vertical wall
                if(kind==2)c.normal={0,0,-1};                 // ceiling
                return true;
            };
            for(int i=0;i<hz;++i)control.advance(dt,katana,grip,other);
            assert(!control.touchedFloor);
        }
        PickupRest rest;Pose placed;placed.out={0,0,-1};
        assert(!rest.ready({},placed,dt));
        placed.guard.z=.133f;assert(!rest.ready(placed.guard,placed,dt));
        placed.guard.z=.226f;assert(!rest.ready(placed.guard,placed,dt));
        for(int i=0;i<int(.12f*hz);++i)assert(!rest.ready(placed.guard,placed,dt));
        for(int i=0;i<3;++i)rest.ready(placed.guard,placed,dt);
        assert(rest.armed);
        const V hilt=end(s.blade,.10f);
        assert(!s.catchHilt(end(s.blade,-.45f),true,true,true,dt,grip,.08f));
        assert(!s.catchHilt(hilt,true,true,false,dt,grip,.08f)); // no delayed catch even one tick later
        for(int i=0;i<hz/4;++i)assert(!s.catchHilt(end(s.blade,-.45f),true,true,false,dt,grip,.08f));
        assert(!s.catchHilt(hilt,true,true,false,dt,grip,.08f)); // already closed
        assert(!s.catchHilt(hilt,true,false,false,dt,grip,.08f));
        assert(s.catchHilt(hilt,true,true,true,dt,grip,.08f) && !s.loose);
        assert(!s.catchHilt(hilt,true,true,true,dt,grip,.08f));
        for(bool paused:{false,true}){
            s=shakeOut(hz,at);const V here=end(s.blade,.1f);
            assert(!s.catchHilt(add(here,{1,0,0}),true,true,true,dt,grip,.08f));
            if(paused)s.pauseCatch();
            assert(!s.catchHilt(here,true,true,false,paused?dt:.1f,grip,.08f));
            assert(!s.catchHilt(here,true,false,false,dt,grip,.08f));
            assert(s.catchHilt(here,true,true,true,dt,grip,.08f));
        }

        // Fast hilt crossings between controller samples; an invalid previous
        // hand cannot bridge the gap, but a fresh valid squeeze in place can.
        s=shakeOut(hz,at);const V near=end(s.blade,.1f);
        const float sideDistance=.5f*9.f*dt;
        s.catchHilt(add(near,{sideDistance,0,0}),true,false,false,dt,grip,.015f);
        assert(s.catchHilt(sub(near,{sideDistance,0,0}),true,true,true,dt,grip,.015f));
        s=shakeOut(hz,at);
        s.catchHilt(add(near,{sideDistance,0,0}),false,false,false,dt,grip,.015f);
        assert(!s.catchHilt(sub(near,{sideDistance,0,0}),true,true,true,dt,grip,.015f));

        State walking;Pose r;r.out={1,0,0};r.side={0,1,0};
        for(int i=0;i<hz;++i){
            r.guard={i*dt*4.f,0,1.2f}; // body walks at 4m/s
            assert(!walking.railStep(r,{0,0,1.2f},dt,katana,grip));
            assert(walking.extension==0);
        }
        walking.seed(.20f);walking.railStep(r,{},dt,katana,grip);
        walking.railStep(r,{},dt,katana,grip);
        r.guard.x+=10;walking.railStep(r,r.guard,dt,katana,grip);
        assert(walking.extension==.20f && !walking.loose);
        walking.pauseRail();r.guard.x=0;
        walking.railStep(r,{},dt,katana,grip);
        assert(walking.extension==.20f && !walking.loose);
        shakeOut(hz,at,false); // ordinary upright motion never produced a loose blade
        // A partly disengaged blade inherits rotation of a moving scabbard.
        State turning;turning.seed(.69f);
        for(int i=0;i<hz&&!turning.loose;++i){
            const float yaw=i*dt*1.1f;
            r.guard={0,0,1.4f};r.out={.6f*std::cos(yaw),.6f*std::sin(yaw),-.8f};
            r.side={-std::sin(yaw),std::cos(yaw),0};
            turning.railStep(r,r.guard,dt,katana,grip);
        }
        assert(turning.loose);
        const V oldOut=turning.blade.out;
        turning.advance(dt,katana,grip,clear);
        assert(length(sub(turning.blade.out,oldOut))>.003f);
        for(int i=0;i<5*hz;++i){
            turning.advance(dt,katana,grip,floorSweep);
            assert(validPose(turning.blade) && lowest(turning.blade)>-.0015f);
        }
        assert(std::fabs(lowest(turning.blade))<.005f);
        std::printf("%d Hz: shake clear at %.3fs, loose hilt caught, ground supported\n",hz,at);
    }
    assert(latest-earliest<.05f);
}

