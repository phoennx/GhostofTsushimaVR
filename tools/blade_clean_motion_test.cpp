#include "../mod/src/wipe.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

struct Wrist {
    clean_flick::State state;
    uint64_t base=1000;
    int seq=0,fires=0;
    void at(int ms,float angle,float x=0,bool allowed=true,bool opposite=false) {
        const float sign=opposite ? -1.f : 1.f;
        float q[4]{0,sign*std::sin(angle*.5f),0,sign*std::cos(angle*.5f)};
        float pos[3]{x,0,0};
        if(state.step(++seq,base+ms,q,pos,allowed)) ++fires;
        assert(!state.step(seq,base+ms,q,pos,allowed));
    }
};
static float saturate(float f){return std::fmax(0.f,std::fmin(1.f,f));}
// Three independent snaps separated by a measured rest. The slow return is
// setup for the next snap, not another flick. Vary the input phase as the
// headset can deliver a different number of samples on each physical stroke.
static void testRepeatedFlick(int hz,int offset,float arc){
    Wrist w;
    for(int i=0;i<=3*hz;++i){
        const int t=1000*i/hz;
        const int at=t-offset-120;
        const int cycle=at<0?-1:at/670;
        const int within=cycle<0?0:at%670;
        float angle=0;
        if(cycle>=0 && cycle<3)
            angle=arc*(saturate(within/76.f)-saturate((within-200)/250.f));
        w.at(t,angle,.09f*std::sin(angle),true,(i&1)!=0);
    }
    assert(w.fires==3);
}
static void testWristSamples(int hz){
    Wrist pivot,jump,largeJump,preloaded,gap;
    for(int i=0;i<=hz;++i){
        const int ms=1000*i/hz;
        const float snap=.38f*saturate(float(ms-100)/76);
        pivot.at(ms,snap,.15f*std::sin(snap));
        // Late or duplicate poses with a dramatic rotation cannot replace the
        // last measured right-hand pose or manufacture a subsequent stroke.
        const float old[4]={1,0,0,0},stationary[3]={};
        assert(!pivot.state.step(pivot.seq-1,999+ms,old,stationary,true));
        jump.at(ms,ms>=155?.38f:ms>=142?.03f:0.f);
        largeJump.at(ms,ms>=245?.59f:ms>=230?.04f:0.f);
        // A small preparatory movement stops, then a separate wrist snap
        // travels the other way. Its angle starts at the settled wrist.
        const float prepare=.16f*saturate(float(ms-82)/20);
        preloaded.at(ms,prepare-.38f*saturate(float(ms-200)/80));
        if(ms>=110 && ms<225)gap.state.trackingLost();
        else gap.at(ms,snap+.42f*saturate(float(ms-330)/80));
    }
    assert(pivot.fires==1 && jump.fires==0 && largeJump.fires==0 && preloaded.fires==1 && gap.fires==1);
}
static void testShortWipe(int hz) {
    for (float distance : {5.f, 12.1f}) {
        wipe::Rub rub; wipe::In in{}; wipe::Cfg config;
        in.armPose = in.rightGrip = true;
        in.foreDir[2] = 1;
        int fires = 0;
        for (int i=0; i<=hz; ++i) {
            const int ms = i*1000/hz;
            const float stroke = distance*saturate(float(ms-100)/180);
            in.t = 1000+ms;
            in.guard[0] = -35+stroke; in.tip[0] = in.guard[0]+72;
            in.guard[1] = in.tip[1] = ms<300 ? 4.f : 22.f;
            if (rub.step(in,config,28)) ++fires;
        }
        assert(fires==(distance>10));
    }
    Wrist w;
    for (int i=0; i<=hz; ++i) {
        const int ms=i*1000/hz;
        const float arc=.70f*saturate(float(ms-100)/95);
        // Rotate 40 degrees, then brake to a small ongoing angular drift.
        // There is no reversal or complete stop before the hand translates.
        const float drift=ms>195 ? (ms-195)*.00155f : 0.f;
        const float travel=.035f*saturate(float(ms-100)/95)+.14f*saturate(float(ms-240)/100);
        w.at(ms,arc+drift,travel);
    }
    assert(w.fires==1);
}
static void testFlick(int hz) {
    for(int kind=0;kind<9;++kind){
        Wrist w;
        for(int i=0;i<=hz;++i) {
            const int t=1000*i/hz;
            // An already-moving controller enters the sweep with no quiet arming.
            const float a=.78f*saturate((t-45)/100.f);
            const float back=.40f*saturate((t-145)/80.f);
            switch(kind) {
            case 0:w.at(t,a,t*.00005f);break;
            case 1:w.at(t,a-back,t*.00008f,true,i%2);break;
            case 2:w.at(t,a-back,.45f*saturate((t-45)/140.f));break;
            case 3:w.at(t,.08f*std::sin(t*.04f),0,true,i%2);break;
            case 4:w.at(t,0,0,true,i%2);break;
            case 5:w.at(t,a,0,false);break;
            case 6:if(t>=77 && t<=330)w.state.trackingLost();else w.at(t,a);break;
            case 7:w.at(t,t<50?0:.8f);break; // a single-frame tracking correction
            case 8:w.at(t,t<150?0:.75f*saturate((t-150)/85.f),.32f*saturate(t/150.f));break;
            }
        }
        assert(w.fires==(kind<=1));
    }
}
// The owner had arcs past 90 degrees rejected for translation or no settle.
static void testArcWithDrift(int hz){
    Wrist w;
    for(int i=0;i<=hz;++i){
        const int t=1000*i/hz;
        float arc=1.38f*saturate((t-70)/105.f);
        if(t>175)arc+=(t-175)*.0019f; // continues rotating without settling
        w.at(t,arc,.108f*1.38f*saturate((t-70)/105.f));
    }
    assert(w.fires==1);
}
static void testRub(int hz) {
    for(int kind=0;kind<12;++kind) {
        wipe::Rub rub;wipe::In in{};wipe::Cfg cfg;int fires=0;
        in.rightGrip=in.armPose=true;
        in.foreDir[2]=1;
        const bool reverse=kind==1;
        for(int i=0;i<=hz;++i){
            const int t=1000*i/hz;
            in.t=1000+t;
            const float move=24.f*saturate((t-180)/240.f);
            const float fullBody=t*.055f;
            float slide=reverse?-move:move;
            float guardY=std::fmax(2.f,18.f-16.f*saturate(t/150.f));
            float guardZ=10.f;
            if(kind==2)slide=0; // place on sideways and leave there
            if(kind==3){slide=0;guardY=18.f-32.f*saturate((t-150)/220.f);} // slash across shaft
            if(kind==4){in.armPose=false;}
            if(kind==5){guardZ=29.f;} // contact near wrist only
            if(kind==6){guardY=20.f;}
            if(kind==7){in.rightGrip=false;}
            if(kind==8){slide=0;} // locomotion shared by both arms
            if(kind==9){slide=80.f*saturate((t-180)/65.f);} // combat-speed stab
            if(kind==10 && t>245 && t<525)continue; // interrupted halfway
            in.crook[0]=fullBody;
            in.guard[0]=fullBody-32.f+slide;in.guard[1]=guardY;in.guard[2]=guardZ;
            const float yaw=kind==11?.9f*saturate((t-180)/200.f):0;
            in.tip[0]=in.guard[0]+72.f*std::cos(yaw);
            in.tip[1]=in.guard[1]+72.f*std::sin(yaw);in.tip[2]=in.guard[2];
            if(rub.step(in,cfg,30.f))++fires;
            assert(!rub.step(in,cfg,30.f));
        }
        assert(fires==(kind<=1));
    }
}
static void testForearmWindow(int hz){
    for(int kind=0;kind<10;++kind){
        wipe::Rub rub;wipe::In in{};wipe::Cfg cfg{14,22,35,150};
        int fired=0;
        in.foreDir[2]=1;
        for(int i=0;i<=hz;++i){
            const int t=i*1000/hz;
            const float stroke=(kind==3?5.f:7.4f)*saturate((t-110)/175.f);
            in.t=1000+t;in.armPose=true;in.rightGrip=true;
            in.guard[0]=-30+stroke;in.tip[0]=in.guard[0]+72;
            in.guard[1]=in.tip[1]=kind==4?14.5f:12.f;
            in.guard[2]=in.tip[2]=kind==5?26.f:6.f;
            if(kind==1 && t>=195 && t<280)in.armPose=false;
            if(kind==2)in.guard[1]=in.tip[1]=12.f+4.f*(saturate((t-155)/35.f)-saturate((t-240)/35.f));
            if(kind==6 && t>=190)in.armPose=false;
            if(kind==7 && t>=190 && t<460)in.armPose=false;
            if(kind==8 && t>=190 && t<260)in.rightGrip=false;
            if(kind==9 && t>=190 && t<460)continue;
            if(rub.step(in,cfg,28)){
                assert(in.armPose && in.rightGrip);++fired;
            }
        }
        if(fired!=(kind<3))std::fprintf(stderr,"failed: %d Hz scenario %d fired %d (%s)\n",hz,kind,fired,rub.reason);
        assert(fired==(kind<3));
    }
}
static void approachStroke(int hz){
    for(int variant=0;variant<5;++variant){
        wipe::Rub rub; wipe::In in{}; wipe::Cfg cfg{14,22,35,150};
        in.armPose=in.rightGrip=true;in.foreDir[2]=1;
        int count=0;
        for(int i=0;i<=hz;++i){
            const float time=float(i)/hz;
            in.t=1000+1000*i/hz;
            const float theta=variant==0 && time<.19f ? .65f:0;
            float dx=std::cos(theta),dy=std::sin(theta),dz=0;
            if(variant==1){dx=.63f;dz=std::sqrt(1.f-dx*dx);}
            const float move=variant>=3?0.f:18.f*saturate((time-.3f)/.25f);
            const float y=variant==2 && time<.2f ? -11.f:2.f;
            in.guard[0]=dx*(move-35);in.guard[1]=y+dy*(move-35);
            in.guard[2]=variant==4?26.f:(variant==1?21.f:6.f)+dz*(move-35);
            in.tip[0]=in.guard[0]+72*dx;in.tip[1]=in.guard[1]+72*dy;in.tip[2]=in.guard[2]+72*dz;
            if(rub.step(in,cfg,30))++count;
            const auto gap=wipe::segmentGap(in,30);
            assert(gap>=0 && (variant!=4 || gap>=11));
        }
        assert(count==(variant<3));
    }
}
static void testNaturalRub(int hz) {
    const wipe::Cfg config{14,22,35,150};
    for(int kind=0;kind<9;++kind){
        wipe::Rub rub; int events=0;
        for(int frame=0;frame<hz;++frame) {
            const int t=frame*1000/hz;
            const float progress=saturate((t-140)/145.f);
            // Advance the grip 7.4 cm while the wrist inclines 18 degrees.
            // The local elbow is the origin, and the shoulder and wrist
            // reproduce the same pose on the raw and the displayed paths.
            const float theta=(kind==2?0.f:.31416f)*progress;
            const float slide=(kind==3?0.f:kind==4?5.f:7.4f)*progress;
            float shoulder[]={-25.f,0.f,5.f}, elbow[]={0,0,0};
            float wrist[]={0.f,kind==0?25.f:15.f,kind==0?0.f:-21.f};
            if(kind==5){shoulder[0]=0;shoulder[1]=-15;shoulder[2]=21;}
            if(kind==6)wrist[1]=2;
            const float y=kind==7?-12.f:2.f;
            float guard[]={-32.f+slide,y,-2.f};
            float tip[]={guard[0]+72*std::cos(theta),y+72*std::sin(theta),-2.f};
            wipe::Approach approach;approach.set(shoulder,elbow,wrist,guard,tip,1.f);
            auto &in=approach.pose;in.t=t+1000;
            if(kind==8 && t>170 && t<370)in.rightGrip=false;
            if(kind==1)assert(in.lowRubPose&&!in.armPose);
            if(rub.step(in,config,approach.foreCm))++events;
            assert(!rub.step(in,config,approach.foreCm));
        }
        if(events!=(kind<3))std::fprintf(stderr,"short rub %d Hz case %d fired %d (%s, %.1f cm)\n",hz,kind,events,rub.reason,rub.travelCm);
        assert(events==(kind<3));
    }
}
static void testSurface(int hz,int phase){
    for(int kind=0;kind<18;++kind){
        wipe::Cfg config{14,22,35,150};wipe::SurfaceStroke surface;
        int count=0;
        for(int i=0;i<hz;++i) {
            const int t=phase+i*1000/hz;
            const float slide=(kind==7?4.f:kind==8?45.f:11.f)*saturate((t-165)/(kind==8?46.f:188.f));
            const float common=(kind==9?100:6)*t*.001f;
            const bool alongArm=(kind==1||kind==2);
            float sh[]={common,0,26},el[]={common,0,0},w[]={common,0,-27.f};
            if(kind==4){sh[0]-=25;sh[2]=0;w[1]=1;}
            if(kind==5){sh[0]-=25;sh[2]=1;w[1]=26;w[2]=-4;}
            if(kind==6){sh[0]-=25;sh[2]=1;w[1]=25;w[2]=1;}
            const float x=(kind==2||kind==3)?-slide:slide;
            float guard[]={common-35+(alongArm||kind==9||kind==10||kind==11?0.f:x),
                           kind==10?slide:kind==12?11.f:kind==3?.3f:3.4f,
                           kind==13?-26.f:kind==2?-16+slide:kind==1?-4-slide:-6.f};
            if(kind==5||kind==6){guard[1]=6;guard[2]=2;}
            float tip[]={guard[0]+72,guard[1],guard[2]};
            if(kind==11){tip[0]=guard[0]+72*std::cos(slide*.036f);tip[1]+=72*std::sin(slide*.036f);}
            if(kind==14){tip[0]=guard[0];tip[2]-=72;}
            wipe::Approach a;
            a.set(sh,el,w,guard,tip,1);a.pose.t=1000+t;
            if(kind==15&&t>200&&t<330)a.pose.rightGrip=false;
            if(kind==16&&t>200&&t<330)continue;
            if(kind==17)a.pose.measuredArm=false;
            if(kind<=4)assert(!a.pose.rubPose());
            if(surface.step(a.pose,config,a.foreCm))++count;
            assert(!surface.step(a.pose,config,a.foreCm));
        }
        if(count!=(kind<7))std::fprintf(stderr,"surface %d Hz phase %d case %d fired %d %s %.1fcm\n",hz,phase,kind,count,surface.verdict,surface.travel);
        assert(count==(kind<7));
    }
}
int main(){
    for(int hz:{18,20,24,30,36,45,60,72,75,80,90,100,120,144,165})
        for(int phase:{0,5,11,17})testSurface(hz,phase);
    std::puts("PASS measured sleeve strokes across and along a low forearm, 15 rates and four phases, false positives rejected");
    for(int hz:{18,20,24,30,36,45,60,72,75,80,90,100,120,144,165})testNaturalRub(hz);
    assert(wipe::selfTest() && bowg::selfTest());
    for(int hz:{30,36,45,60,72,75,80,90,100,120,144,165}) {
        approachStroke(hz);testForearmWindow(hz);testFlick(hz);testRub(hz);testArcWithDrift(hz);testShortWipe(hz);testWristSamples(hz);
        for(int offset:{0,5,11,17})for(float arc:{.38f,.78f})testRepeatedFlick(hz,offset,arc);
    }
    std::puts("PASS both compact wrist gestures and axial elbow rubbing at twelve rates, translated strikes, tracking gaps, quaternion sign, fast stabs, cross-body swipes, side placement, disabled controls, legacy rail and bow");
    std::puts("PASS repeated independent 22- and 45-degree flicks at four sampling phases per rate, 15 cm pivots, reordered samples, tracking corrections and reacquisition");
}
