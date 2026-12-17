#include "../mod/src/camera_height.h"
#include "../mod/src/world_scale.h"
#include "../mod/src/locomotion_action.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
using namespace camera_height;
static void require(bool ok,const char* why) { if(!ok){std::fprintf(stderr,"FAIL: %s\n",why);std::exit(1);} }
static float runAt(int hz) {
    State s; Config c;
    s.observe(0,1,0,170,170,Motion::Standing,c);
    for(int i=1;i<=hz*3;++i) {
        s.observe(i,1,1.f/hz,140,140,Motion::Running,c);
        const float before=s.lift(140);
        for(int repeat=0;repeat<12;++repeat)s.observe(i,1,1.f/hz,190,190,Motion::Standing,c);
        require(s.lift(140)==before,"repeated camera reads changed state/reference");
        require(s.referenceCm==170,"running taught the reference its lowered height");
    }
    require(std::fabs(170-(140+s.lift(140))-10)<.001f,"30 cm run drop must become 10 cm");
    return s.lift(140);
}
static void combatPoseRegression() {
    require(stanceMatches(151,164,true) && stanceMatches(145,169,true),"upright pose refused");
    require(!stanceMatches(151,139,true) && !stanceMatches(155,151,true) &&
            !stanceMatches(151,164,false),"walk, bent or traversal pose reused for standing");
    require(!stanceMatches(100,169,true) && stanceMatches(100,103,true),"crouched hold lost");
    require(!stanceMatches(NAN,151,true) && !stanceMatches(151,NAN,true),"invalid held head accepted");

    // With a known 169 cm stand, the duel showed a 151 cm filtered head
    // and a 169 cm view despite neither mask being active. A combat stance
    // or ordinary recovery must not promote the eye to standing height.
    for(int hz:{30,36,40,45,50,60,72,80,90,100,120,144,165}) {
        Config cfg; State state; AimHeight aim; IdleLift idle;
        const float dt=1.f/hz;
        uint32_t frame=0;
        const auto sample=[&](float raw,float filtered,Motion motion,int mode){
            ++frame;
            state.observe(frame,1,dt,raw,filtered,motion,cfg);
            const float corrected=filtered+state.lift(filtered,frame,1,cfg);
            const bool standing=motion==Motion::Standing || motion==Motion::Defense;
            const float extra=idle.step(1,1+frame*1000u/hz,true,standing,mode,0,corrected);
            const float eye=aim.step(1,1,frame,100,dt,false,corrected+extra,0,0);
            require(aim.step(1,1,frame,100,dt,false,corrected+extra,0,0)==eye,"same-tick eye mismatch");
            return eye;
        };
        require(sample(169,169,Motion::Standing,1)==169,"initial stand changed");
        for(int i=0;i<hz;++i) {
            require(sample(156,152,Motion::Recovery,1)==152,"ordinary recovery raised the eye");
            require(sample(152,151,Motion::Unknown,1)==151,"combat acquired standing height");
        }
        // Mode 16 keeps the preceding combat eye through a defended dip.
        require(sample(144,142,Motion::Defense,16)==151,"defense replaced combat eye with a stand");
        require(sample(151,151,Motion::Defense,16)==151,"defense overshot on release");
        for(int i=0;i<hz*4;++i)
            require(sample(155,155,Motion::Unknown,1)==155,"low eye stuck or lifted after stow");
        require(sample(100,100,Motion::Unknown,1)==100,"combat overrode crouch");
        require(sample(169,169,Motion::Standing,1)==169,"native return overshot");
        require(state.referenceCm==169,"combat changed the standing calibration");
    }
    // Manual height is relative to the standing reference. The 18 cm
    // authored stance drop scales with the world, physical travel stays 1:1.
    for(float legacy:{80.f,97.f,100.f,115.f})for(int step=10;step<=40;++step){
        const float world=step/20.f,units=world_scale::trackingUnitsPerMetre(legacy,world);
        const float standing=169.f*legacy/units,stance=151.f*legacy/units;
        State state; Config cfg;
        state.observe(1,1,0,standing,standing,Motion::Standing,cfg);
        state.observe(2,1,1.f/90,stance,stance,Motion::Unknown,cfg);
        const float eye=stance+state.lift(stance,2,1,cfg);
        for(int h=0;h<=230;h++)for(float tracked:{0.f,-43.f}){
            const float actual=eye+playerOffsetCm(float(h),legacy/units)+tracked;
            const float expected=(h?float(h):169.f*world)-18.f*world+tracked;
            require(std::fabs(actual-expected)<.002f,"manual height or physical dip changed");
        }
    }
}
int main() {
    combatPoseRegression();
    {   // Back-pouch grab during a sprint. The log's 106 cm head stayed
        // frozen while the corrected view went from 138 to 106 on stopping.
        for(int hz:{58,72,90,120}) {
            Config cfg;cfg.runScale=.5f;
            State s;AimHeight aim;const float dt=1.f/hz;
            s.observe(0,1,0,169,169,Motion::Standing,cfg);
            int f=1;
            for(;f<=hz*2;f++){
                s.observe(f,1,dt,106,106,Motion::Running,cfg);
                const float live=106+s.lift(106);
                require(aim.step(2,1,f,100,dt,false,live,169,0)==live,"ordinary run height changed");
            }
            const float before=106+s.lift(106);
            require(std::fabs(before-137.5f)<.02f,"sprint trace did not reach pre-grab eye");
            float shown=before;
            for(int i=0;i<hz*3;i++,f++){
                const bool moving=i<hz/2 || i>=2*hz;
                s.observe(f,1,dt,moving?137.f:123.f,106,moving?Motion::Running:Motion::Unknown,cfg);
                const float base=106+s.lift(106);
                if(i==hz+hz/2)require(base<106.1f,"negative control did not reproduce the dip");
                // Simulate a late upright mask after the stop, then reverse.
                const float masked=i<hz?0.f:170.f;
                const float current=aim.step(2,1,f,100,dt,true,base,0,masked);
                require(current>=shown && current<=169.f,"changing speed dipped or overshot held view");
                if(i<hz)require(current==before,"unconfirmed torso moved the held eye");
                for(int n=0;n<6;n++)
                    require(aim.step(2,1,f,100,dt,true,base,0,masked)==current,"same frame advanced aim");
                shown=current;
            }
            require(shown>168.9f,"upright mask left sprinting eyes inside the torso");
            for(int i=0;i<hz;i++,f++){
                const float out=aim.step(2,1,f,100,dt,false,152,0,0);
                if(!i)require(out==shown,"release snapped down to the stale sprint pose");
                require(out>=152 && out<=shown,"aim release overshot ordinary height");
                shown=out;
            }
            require(shown==152,"put-back left an aim correction");
        }
        AimHeight crouch;
        crouch.step(5,1,1,100,.01f,false,100,0,0);
        for(unsigned f=2;f<200;f++)
            require(crouch.step(5,1,f,100,.01f,true,152,169,169)==100,
                    "starting to run during a crouched grab forced a stand");
        AimHeight idle;
        idle.step(7,3,1,100,.01f,false,169,0,0);
        require(idle.step(7,3,2,100,.01f,true,159,0,0)==169,"idle lift lost while aiming");
        auto reset=idle;
        require(reset.step(8,3,3,100,.01f,true,137,0,0)==137,"aim crossed rig generations");
        reset=idle;
        require(reset.step(7,4,3,100,.01f,true,122,0,0)==122,"aim crossed scene");
        reset=idle;
        require(reset.step(7,3,3,50,.01f,true,82,0,0)==82,"aim crossed world scale");
        reset=idle;
        require(reset.step(7,3,22,100,.01f,true,151,0,0)==151,"stale aim kept a discarded frame");
    }
    {   // A five-second gap in standing observations while the pose drops
        // to 151 cm. After the grace period the existing correction fades.
        IdleLift idle;
        float prior=0;
        for(uint64_t ms=10;ms<=2000;ms+=10)prior=idle.step(1,ms,true,true,1,0,165);
        require(prior>3.9f && prior<=4.f,"fresh standing lift lost");
        IdleLift stale=idle;
        float held=0;
        for(uint64_t ms=2010;ms<=7000;ms+=10) {
            held=stale.step(1,ms,true,true,1,0,151);
            const float next=idle.step(1,ms,true,false,1,0,151);
            require(next<=prior && (ms!=2010 || next>prior*.9f),"idle release rose or snapped");
            prior=next;
        }
        require(held>9.9f && prior==0,"expired stand kept lifting the combat pose");
    }
    {   // The adult wounded-idle lift must not become child avatar height.
        IdleLift idle;float adult=0;
        for(uint64_t t=1;t<4000;t+=14)adult=idle.step(1,t,true,true,1,0,158);
        require(adult>9.9f,"adult idle correction changed");
        require(idle.step(2,4000,false,true,1,0,138)==0,"adult lift leaked into child entry");
        for(uint64_t t=4014;t<8000;t+=14)
            require(idle.step(2,t,false,true,1,0,138)==0,"child standing was lifted toward adult height");
        require(idle.step(3,8000,true,true,1,0,169)==0,"child exit changed normal adult height");
        State run;Config cfg;run.observe(0,1,0,138,138,Motion::Standing,cfg);
        for(int f=1;f<200;f++)run.observe(f,1,1.f/72,120,120,Motion::Running,cfg);
        require(std::fabs(120+run.lift(120)-132)<.01f,"child run drop used an adult reference");
        run={};run.observe(201,1,0,169,169,Motion::Standing,cfg);
        require(run.referenceCm==169 && run.lift(169)==0,"adult rig retained child run policy");
    }
    {   // Recorded prologue crouch: action begins upright, then remains low
        // while stationary. It must follow the same height at rest and moving.
        Config c; State still,moving; const float dt=1.f/72;
        still.observe(0,1,0,168,168,Motion::Standing,c);
        moving.observe(0,1,0,168,168,Motion::Standing,c);
        for(int f=1;f<=360;f++) {
            const float h=f<72?168.f-68.f*f/72:100.f;
            auto motion=[&](float speed){return locomotion_action::woundedIdleDip(
                0xE4491EA6552F722Full,1,speed,h,168)?Motion::Defense:Motion::Unknown;};
            still.observe(f,1,dt,h,h,motion(0),c);
            moving.observe(f,1,dt,h,h,motion(1),c);
            require(std::fabs(still.lift(h))<.001f,"stationary prologue crouch held at standing height");
            require(std::fabs(still.lift(h)-moving.lift(h))<.001f,"crouch height depends on movement");
        }
    }
    { // Owner's half-drop setting: keep the established filter and bob policy.
        for(int hz:{58,72,90,120}) {
            State s;Config c;c.runScale=.5f;
            s.observe(0,1,0,170,170,Motion::Standing,c);
            for(int i=1;i<=hz*4;i++)s.observe(i,1,1.f/hz,140,140,Motion::Running,c);
            require(std::fabs(140+s.lift(140)-155)<.02f,"half running drop did not settle at half native descent");
        }
    }
    {
        Config cfg;State observed;Reference ref;
        ref.bind(100,100);
        observed.observe(1,7,.01f,169,169,Motion::Standing,cfg);
        ref.remember(observed.referenceCm,Motion::Standing);
        observed={}; // Actual pause path resets the animation filter.
        observed.observe(100,7,.01f,132,132,Motion::Running,cfg,ref.get());
        require(std::fabs(observed.lift(132)-(169-132)*2.f/3.f)<.001f,
                "pause/resume while running lost the independently learned reference");
        State old;old.observe(100,7,.01f,132,132,Motion::Running,cfg);
        require(old.lift(132)==0,"negative control did not reproduce full drop after pause");
        ref.remember(132,Motion::Running);
        require(ref.cm==169,"running overwrote standing calibration");
        observed.observe(130,7,.01f,132,132,Motion::Running,cfg,ref.get());
        require(observed.haveReference && observed.referenceCm==169,"pose gap erased skeleton calibration");
        require(observed.lift(132)<2,"return after stale poses snapped to full comfort lift");
        float previousLift=observed.lift(132);
        for(int f=131;f<=250;++f) {
            observed.observe(f,7,.01f,132,132,Motion::Running,cfg,ref.get());
            const float now=observed.lift(132);
            require(now>=previousLift && now-previousLift<2,"pose recovery bounced or stepped");
            previousLift=now;
        }
        require(std::fabs(previousLift-(169-132)*2.f/3.f)<.02f,"pose recovery never restored one-third drop");
        observed.observe(251,8,.01f,132,132,Motion::Running,cfg,ref.get());
        require(observed.haveReference && observed.referenceCm==169,
                "flat/stereo render epoch erased unchanged skeleton calibration");
        ref.bind(101,100);
        require(!ref.get(),"another skeleton reused standing calibration");
        ref.remember(169,Motion::Standing);ref.bind(101,50);
        require(!ref.get(),"world scale change reused standing calibration");
        ref.remember(132,Motion::Recovery);require(!ref.get(),"recovery invented standing calibration");
    }
    {
        float head[16]{}, root[16]{}; head[0]=head[5]=head[10]=head[15]=1;
        root[0]=root[5]=root[10]=root[15]=1; head[14]=169;
        float native=0;
        require(nativePoseHeight(head,root,100,native) && native==169,"fresh native height rejected");
        State policy; Config cfg;
        policy.observe(1,1,.014f,native,native,Motion::Standing,cfg);
        // A second animation job can reuse the mod's hidden-head pose. Its
        // translation now lies on the neck (144), reproducing the feedback.
        head[0]=head[5]=head[10]=0; head[14]=144;
        const float contaminated= head[14];
        State old=policy;old.observe(2,1,.014f,contaminated,contaminated,Motion::Standing,cfg);
        require(old.referenceCm<169,"negative control did not corrupt standing reference");
        if(nativePoseHeight(head,root,100,native))policy.observe(2,1,.014f,native,native,Motion::Standing,cfg);
        require(native==169 && policy.frame==1 && policy.referenceCm==169,"hidden pose fed back into camera calibration");
        head[0]=head[5]=head[10]=1;head[14]=22;root[10]=2;
        require(nativePoseHeight(head,root,100,native) && native==44,"fresh low roll pose or root scale lost");
        require(!nativePoseHeight(head,root,0,native) && native==44,"invalid units overwrote observation");
        head[0]=std::numeric_limits<float>::quiet_NaN();
        require(!nativePoseHeight(head,root,100,native),"invalid head basis accepted");
    }
    require(world_scale::legacyUnitsPerMetre(L"97") == 97
        && world_scale::legacyUnitsPerMetre(L"97.5") == 97
        && world_scale::legacyUnitsPerMetre(L"097") == 97
        && world_scale::legacyUnitsPerMetre(L"0x61") == 97
        && world_scale::legacyUnitsPerMetre(L"0o141") == 97
        && world_scale::legacyUnitsPerMetre(L"0b1100001") == 97,
        "valid legacy tracking scale changed");
    for (const wchar_t *invalid : {L"", L"0", L"-1", L"NaN", L"4294967393", L"999999999999999999999999999"}) {
        const float native = world_scale::legacyUnitsPerMetre(invalid);
        require(native == 100 && world_scale::trackingUnitsPerMetre(native, 2) == 50,
                "invalid legacy tracking scale did not fall back safely");
    }
    require(world_scale::legacyUnitsPerMetre(nullptr) == 100
        && world_scale::finiteProfileNumber(nullptr, 1) == 1
        && world_scale::finiteProfileNumber(L"1.125", 1) == 1.125f
        && world_scale::finiteProfileNumber(L"182.5", 0) == 182.5f
        && world_scale::finiteProfileNumber(L"1.25garbage", 1) == 1
        && world_scale::finiteProfileNumber(L"NaN", 0) == 0,
        "profile number fallback or precision");
    require(playerOffsetCm(0) == 0 && playerOffsetCm(169) == 0, "default and authored height must be neutral");
    require(playerOffsetCm(182.5f) == 13.5f && playerOffsetCm(155) == -14, "manual height direction or precision");
    require(playerOffsetCm(-1) == 0 && playerOffsetCm(231) == 0
        && playerOffsetCm(std::numeric_limits<float>::quiet_NaN()) == 0, "invalid manual height changed the view");
    for (float world : {0.5f, 1.0f, 2.0f}) {
        const float units = world_scale::trackingUnitsPerMetre(100, world);
        require(std::fabs(units * world - 100) < .001f, "world scale must change the tracking distance across an authored metre");
        const float manualShift = playerOffsetCm(179,world) * (units * .01f);
        const float standingPhysicalCm = (169.f + manualShift) * 100.f / units;
        require(std::fabs(standingPhysicalCm - 179.f) < .001f, "manual standing height changed with world scale");
        require(playerOffsetCm(0,world)==0, "default height must remain neutral at every world scale");
    }
    require(std::fabs(169.f*1.25f + playerOffsetCm(184,1.25f)-184.f)<.001f,
            "184cm at 1.25 scale must not become 226.25cm");
    const float a=runAt(30),b=runAt(90);
    require(std::fabs(a-b)<.001f,"rate-dependent height correction");
    {
        State transition; Config cfg;
        transition.observe(0,1,0,170,170,Motion::Standing,cfg);
        transition.observe(1,1,.011f,120,140,Motion::Running,cfg);
        require(std::fabs(140+transition.lift(140)-160)<.001f,"sprint start escaped scaling");
        float previous=160;
        for(int i=2;i<=8;++i) {
            const float filtered=140+5.f*(i-2);
            transition.observe(i,1,.011f,170,filtered,i<4?Motion::Recovery:Motion::Standing,cfg);
            const float eye=filtered+transition.lift(filtered);
            require(eye>=previous-.001f,"stop/recovery caused a second camera dip");
            previous=eye;
        }
        require(transition.amount==0,"settled standing did not release correction");
        transition.observe(9,1,.011f,140,140,Motion::Recovery,cfg);
        require(transition.lift(140)==0,"ordinary locomotion recovery enabled sprint comfort");
    }
    State s;Config c;
    s.observe(0,1,0,80,80,Motion::Unknown,c);
    require(s.lift(80)==0,"unknown/crouched initial pose established standing height");
    s.observe(1,1,.01f,170,170,Motion::Standing,c);
    for(int i=2;i<302;++i)s.observe(i,1,.01f,50,50,Motion::Rolling,c);
    require(std::fabs(50+s.lift(50)-130)<.001f,"120 cm roll drop must become 40 cm");
    require(s.referenceCm==170,"roll corrupted standing reference");
    {
        State roll; Config cfg;
        roll.observe(0,1,0,170,170,Motion::Standing,cfg);
        cfg.rollScale=1;
        roll.observe(1,1,.01f,10.5f,10.5f,Motion::Rolling,cfg);
        require(roll.lift(10.5f)==0,"disabled roll comfort must preserve the native drop");
        cfg.rollScale=1.f/3.f;
        roll.observe(2,1,.01f,10.5f,10.5f,Motion::Rolling,cfg);
        require(std::fabs(10.5f+roll.lift(10.5f)-(170.f-159.5f/3.f))<.001f,"measured roll depth must retain one third of its drop");
    }
    {
        State roll; Config cfg;
        roll.observe(0,1,0,169,169,Motion::Standing,cfg);
        roll.observe(1,1,.014f,133.392f,138.623f,Motion::Unknown,cfg);
        require(roll.lift(138.623f)==0,"ordinary dodge acquired roll lift");
        const float entry=135.056f;
        roll.observe(2,1,.014f,124.521f,entry,Motion::Rolling,cfg);
        require(std::fabs(entry+roll.lift(entry)-138.623f)<.001f,
                "roll entry reversed the preceding dodge's descent");
        const float held=roll.lift(entry);
        roll.observe(2,1,.014f,110,128,Motion::Rolling,cfg);
        require(roll.lift(entry)==held,"a repeated camera read advanced the entry correction");
        float previousEye=entry+held;
        uint32_t frame=3;
        for (float filtered : {131.0f, 120.0f, 103.0f, 85.0f, 56.0f, 22.0f}) {
            roll.observe(frame++,1,.014f,filtered,filtered,Motion::Rolling,cfg);
            const float eye=filtered+roll.lift(filtered);
            require(eye<=previousEye+.001f,"the corrected eye bounced upward during native descent");
            previousEye=eye;
        }
        require(std::fabs(previousEye-(169-(169-22)*cfg.rollScale))<.001f,
                "roll entry guard changed the steady one-third drop");

        roll.observe(frame++,1,.014f,50,50,Motion::Recovery,cfg);
        require(50+roll.lift(50)>previousEye,"roll recovery did not follow the native rise");
        roll.observe(frame,2,.014f,80,80,Motion::Rolling,cfg);
        require(roll.lift(80)==0,"roll entry state survived an epoch change");
    }
    require(s.lift(180)==0,"upward animation must not be pushed downward");
    const float before=s.lift(50);
    s.observe(302,1,.01f,50,50,Motion::Unknown,c);
    require(s.lift(50)<before && s.lift(50)>before*.9f,"exit must ease instead of snap");
    s.observe(303,2,.01f,50,50,Motion::Running,c);
    require(s.lift(50)==0,"epoch reset reused an obsolete reference");
    s.observe(304,2,.01f,170,170,Motion::Standing,c);
    c.runScale=1;
    for(int i=305;i<605;++i)s.observe(i,2,.01f,140,140,Motion::Running,c);
    require(s.lift(140)==0,"scale 1 must preserve native height");
    // World/root rise and physical HMD offsets are composed after the policy.
    // They must remain a 1:1 additive term, independent of animation scaling.
    c.runScale=1.f/3.f;
    for(int i=605;i<905;++i)s.observe(i,2,.01f,140,140,Motion::Running,c);
    const float eye=140+s.lift(140);
    require((eye+30-20)-eye==10,"root/HMD offsets were scaled");
    // Owner: one third of the MEAN running drop, with the gait bob the view already has (armed or not).
    // The policy's input is the camera's vertically smoothed height: live traces show a stride as
    // 1.0-1.5 cm peak to peak there. Scaling the whole waveform would cut it to a third: negative control.
    for (int hz : {58, 72, 90, 120}) {
        State run; Config cfg; const float dt=1.f/hz, pi=3.14159265f, bobCm=.7f;
        run.observe(0,1,0,170,170,Motion::Standing,cfg);
        float lo=1e9f,hi=-1e9f,sum=0,oldLo=1e9f,oldHi=-1e9f,minEntry=1e9f; int n=0;
        for(int i=1;i<=hz*4;++i) {
            const float t=i*dt, posture=170.f-20.f*State::unit(t/.4f);       // the descent into the run takes 0.4 s
            const float f=posture+bobCm*std::sin(2*pi*2.9f*t);
            run.observe(i,1,dt,f,f,Motion::Running,cfg);
            const float eye=f+run.lift(f,i,1,cfg);
            require(eye>=f-.001f,"the comfort lift pushed the view below the native one");
            require(eye<=170.f-(170.f-f)/3.f+.385f*cfg.gaitLimitCm*2.f/3.f+.001f,"the view rose above one third of the drop by more than the bob allowance");
            if(t<1.f) minEntry=std::fmin(minEntry,eye);
            if(t>=2.f) { lo=std::fmin(lo,eye);hi=std::fmax(hi,eye);sum+=eye;++n;
                const float old=f+std::fmax(0.f,170.f-f)*(2.f/3.f);oldLo=std::fmin(oldLo,old);oldHi=std::fmax(oldHi,old); }
        }
        require(std::fabs(sum/n-(170.f-20.f/3.f))<.35f,"the mean running drop must be one third of the native 20 cm");
        require(hi-lo>=.8f*2*bobCm && hi-lo<=1.1f*2*bobCm,"the gait bob must keep its amplitude");
        require(oldHi-oldLo<.4f*2*bobCm,"negative control: whole-waveform scaling should have flattened the bob");
        require(minEntry>=170.f-20.f/3.f-bobCm-1.5f,"sprint entry dipped below the settled run view");
        // stop: recovery then standing - no second dip, no step when the bob offset is released
        float previous=150.f+run.lift(150.f,hz*4,1,cfg); int frame=hz*4;
        for(int k=1;k<=hz;++k) { const float f=150.f+20.f*State::unit(k*dt/.5f);
            run.observe(++frame,1,dt,170,f,k*dt<.25f?Motion::Recovery:Motion::Standing,cfg);
            const float eye=f+run.lift(f,frame,1,cfg);
            require(eye>=previous-.35f,"stopping stepped the view down");previous=eye; }
        require(std::fabs(previous-170.f)<.01f && run.amount==0,"standing after the run did not return to the native height");
    }
    {   // Owner: "running feels like it RAISES my headset". armed-run-height-1.log, sword-held sprint: walking view 165,
        // the start crouch takes the head to 101 in 0.25 s, then it rises to 135 over 1.5 s and settles at 140.
        // The earlier two-stage low-pass posture lagged that rise and lifted the view to 165 (walking height) while
        // the body was still 35 cm down. The view must follow one third of the native drop at every instant.
        auto native=[](float t){ return t<0 ? 165.f : t<.25f ? 165.f-64.f*(t/.25f) : t<1.75f ? 101.f+34.f*((t-.25f)/1.5f) : t<2.5f ? 135.f+5.f*((t-1.75f)/.75f) : 140.f; };
        for (int hz : {58, 72, 90, 120}) {
            const float dt=1.f/hz; State run; Config cfg; int frame=0;
            run.observe(frame,1,0,170,170,Motion::Standing,cfg);
            for(int i=0;i<hz;++i) run.observe(++frame,1,dt,165,165,Motion::Unknown,cfg);       // a walk: no correction
            require(run.lift(165)==0,"a walk acquired the running correction");
            // the superseded posture filter, as the negative control
            float oldPosture=165,oldStage=165,oldSeconds=0,oldPeak=0,peak=0,previousEye=165,maxStep=0,previousNative=165;
            for(int i=1;i<=hz*4;++i) { const float t=i*dt, f=native(t);
                run.observe(++frame,1,dt,f,f,Motion::Running,cfg);
                const float eye=f+run.lift(f,frame,1,cfg), ideal=170.f-(170.f-f)/3.f;
                require(eye<=ideal+.385f*cfg.gaitLimitCm*2.f/3.f+.001f,"sprint: the view overshot one third of the native drop");
                require(eye>=ideal-.385f*cfg.gaitLimitCm*2.f/3.f-3.4f,"sprint: the view fell below one third of the native drop");   // 3.4: the entry guard's first ticks from a walk
                if(t>.25f && f<previousNative-.001f) require(eye<=previousEye+.05f,"the view rose while the native head descended");
                peak=std::fmax(peak,eye-ideal); maxStep=std::fmax(maxStep,std::fabs(eye-previousEye)/dt); previousEye=eye; previousNative=f;
                oldSeconds+=dt; const float open=State::unit(oldSeconds/.6f), a=State::blend(dt,.2f*open*open);
                oldStage+=(f-oldStage)*a; oldPosture+=(oldStage-oldPosture)*a; oldPeak=std::fmax(oldPeak,f+std::fmax(0.f,170.f-oldPosture)*(2.f/3.f)-ideal);
            }
            require(oldPeak>4.f,"negative control: the lagging posture filter should overshoot by centimetres");
            require(peak<=.385f*cfg.gaitLimitCm*2.f/3.f+.01f,"sprint: residual overshoot above the bob allowance");
            require(std::fabs(previousEye-160.f)<.2f,"sword-held sprint did not settle at one third of its 30 cm drop");
        }
        // entering a run at walking posture (no native descent yet): switching the correction on must ease in, not step up
        State enter; Config cfg; const float dt=1.f/72; int frame=0;
        enter.observe(frame,1,0,170,170,Motion::Standing,cfg);
        for(int i=0;i<72;++i) enter.observe(++frame,1,dt,160,160,Motion::Unknown,cfg);
        float previousEye=160;
        for(int i=0;i<72;++i) { enter.observe(++frame,1,dt,160,160,Motion::Running,cfg); const float eye=160+enter.lift(160,frame,1,cfg);
            require(eye>=previousEye-.001f && eye-previousEye<.7f,"run entry from a walk stepped the view"); previousEye=eye; }
        require(std::fabs(previousEye-(170.f-10.f/3.f))<.05f,"run entry guard did not release to one third of the drop");
        // a one-tick recovery action between two run actions (seen live: b416d7 -> 183cab -> f9e202) must not step the view
        State blip; blip.observe(0,1,0,170,170,Motion::Standing,cfg);
        for(int i=1;i<=100;++i) blip.observe(i,1,dt,140,140,Motion::Running,cfg);
        const float steady=140+blip.lift(140); blip.observe(101,1,dt,140,140,Motion::Recovery,cfg); const float mid=140+blip.lift(140);
        blip.observe(102,1,dt,140,140,Motion::Running,cfg);
        require(std::fabs(mid-steady)<.05f && std::fabs(140+blip.lift(140)-steady)<.05f,"an action change inside a run stepped the view");
    }
    {   // freshness: observations stop (node / frame mismatch) - the lift fades and ends, never stays
        State stale; Config cfg;
        stale.observe(0,1,0,170,170,Motion::Standing,cfg);
        for(int i=1;i<=200;++i)stale.observe(i,1,.0125f,140,140,Motion::Running,cfg);
        const float live=stale.lift(140,200,1,cfg);
        require(std::fabs(live-20.f)<.001f && stale.lift(140,202,1,cfg)==live,"fresh reads within the grace changed the lift");
        float last=live; for(uint32_t f=203;f<=221;++f){const float v=stale.lift(140,f,1,cfg);require(v<=last+1e-6f,"a stale lift rose");last=v;}
        require(stale.lift(140,220,1,cfg)==0 && stale.lift(140,5000,1,cfg)==0,"a stopped observer kept its lift (the audit's 20 cm case)");
        require(stale.lift(140,200,2,cfg)==0,"another epoch reused the lift");
        require(stale.lift(140,199,1,cfg)==live,"a camera read just before the tick was treated as stale");
        stale.observe(230,1,.0125f,140,140,Motion::Running,cfg);
        require(stale.lift(140,230,1,cfg)==0,"a tick gap resumed the old correction without a standing reference");
    }
    {   // Owner, 2026-11-12: "parrying some attacks caused my height to drop (following the regular game's animation) which I don't
        // want - we need to keep the height consistent when parrying". A duel: combat stance at 158 cm (no standing action, no
        // reference), the parry reaction dips the head 22 cm over 0.25 s, holds, and comes back by 0.9 s.
        using namespace camera_height; Config cfg; const float dt=.0125f;
        auto dip=[](float t){ return t<0?0.f : t<.25f?22.f*t/.25f : t<.55f?22.f : t<.9f?22.f*(1.f-(t-.55f)/.35f) : 0.f; };
        State off,on; int f=0;
        for(;f<80;++f){off.observe(f,1,f?dt:0,158,158,Motion::Unknown,cfg);on.observe(f,1,f?dt:0,158,158,Motion::Unknown,cfg);}
        require(on.lift(158)==0 && !on.haveReference,"combat stance before the parry: no lift, no reference");
        float lowOff=1e9f,lowOn=1e9f,highOn=-1e9f,prev=158; float maxStep=0;
        for(int i=0;i<160;++i,++f){ const float t=i*dt,h=158-dip(t); const bool def=defenseActive((uint64_t)(1000+t*1000),1000,10,1200);
            off.observe(f,1,dt,h,h,Motion::Unknown,cfg); on.observe(f,1,dt,h,h,def?Motion::Defense:Motion::Unknown,cfg);
            const float eOff=h+off.lift(h),eOn=h+on.lift(h); lowOff=std::fmin(lowOff,eOff);lowOn=std::fmin(lowOn,eOn);highOn=std::fmax(highOn,eOn);
            maxStep=std::fmax(maxStep,std::fabs(eOn-prev));prev=eOn; }
        require(std::fabs(lowOff-136.f)<.01f,"the fixture does not reproduce the owner's 22 cm dip");
        require(lowOn>157.99f && highOn<158.01f,"a parry reaction moved the view (wanted: the level kept)");
        require(maxStep<.01f,"the parry hold stepped the view");
        require(on.lift(158)==0 && !on.haveReference,"the hold left a lift or invented a standing reference");
        // the reaction outlasts the window (a longer animation): the view is let down gently, never at once
        State late; f=0; for(;f<80;++f)late.observe(f,1,f?dt:0,158,158,Motion::Unknown,cfg);
        for(int i=0;i<40;++i,++f)late.observe(f,1,dt,158-dip(i*dt),158-dip(i*dt),Motion::Defense,cfg);
        float e0=136+late.lift(136); require(std::fabs(e0-158.f)<.01f,"the held level drifted during the reaction");
        float worst=0,e=e0; for(int i=0;i<120;++i,++f){late.observe(f,1,dt,136,136,Motion::Unknown,cfg);const float n=136+late.lift(136);require(n<=e+1e-4f,"the release rose");worst=std::fmax(worst,e-n);e=n;}
        require(worst<1.f && e<136.5f,"the release of an unfinished reaction dropped the view at once or never finished");
        // a flurry: a second defended contact inside the first reaction keeps the SAME level (not the dipped one)
        State fl; f=0; for(;f<80;++f)fl.observe(f,1,f?dt:0,158,158,Motion::Unknown,cfg);
        for(int i=0;i<30;++i,++f)fl.observe(f,1,dt,140,140,Motion::Defense,cfg);
        for(int i=0;i<30;++i,++f)fl.observe(f,1,dt,150,150,Motion::Defense,cfg);
        require(std::fabs(150+fl.lift(150)-158.f)<.01f,"a second contact re-based the held level");
        // a head that RISES in the reaction is followed (the hold only ever lifts), and a knock-down is not hidden
        State up; f=0; for(;f<80;++f)up.observe(f,1,f?dt:0,158,158,Motion::Unknown,cfg);
        up.observe(f++,1,dt,163,163,Motion::Defense,cfg); require(up.lift(163)==0,"the hold pushed the view down");
        up.observe(f++,1,dt,60,60,Motion::Defense,cfg); require(std::fabs(up.lift(60)-cfg.defenseMaxLiftCm)<.001f,"a fall inside the window was fully hidden");
        // a parry that ends a run: the level the eyes had WITH the run's lift is kept - no step at the contact
        State run; run.observe(0,1,0,170,170,Motion::Standing,cfg); f=1; for(;f<=200;++f)run.observe(f,1,dt,140,140,Motion::Running,cfg);
        const float before=140+run.lift(140); run.observe(f++,1,dt,140,140,Motion::Defense,cfg);
        require(std::fabs(140+run.lift(140)-before)<.01f,"a parry out of a run stepped the view");
        for(int i=0;i<80;++i,++f)run.observe(f,1,dt,128,128,Motion::Defense,cfg);
        require(std::fabs(128+run.lift(128)-before)<.01f,"the run's lift faded under the parry hold");
        // setting off (scale 1): exactly the game's animation
        Config no; no.defenseScale=1; State raw; f=0; for(;f<80;++f)raw.observe(f,1,f?dt:0,158,158,Motion::Unknown,no);
        for(int i=0;i<40;++i,++f)raw.observe(f,1,dt,140,140,Motion::Defense,no); require(raw.lift(140)==0,"defenseScale 1 still lifted");
        // the windows: a block shorter, a perfect parry (slow motion) longer; nothing without a contact
        require(defenseWindowMs(9,1200)==800 && defenseWindowMs(10,1200)==1200 && defenseWindowMs(11,1200)==2400,"defense windows");
        require(!defenseActive(5000,0,10,1200) && defenseActive(5000,4000,10,1200) && !defenseActive(5200,4000,10,1200) && defenseActive(5200,4000,11,1200) && !defenseActive(3000,4000,10,1200) && !defenseActive(4100,4000,10,0),"defense window edges");
        // a new epoch (a load) inside a hold: nothing carried over
        State ep; f=0; for(;f<80;++f)ep.observe(f,1,f?dt:0,158,158,Motion::Unknown,cfg); for(int i=0;i<20;++i,++f)ep.observe(f,1,dt,140,140,Motion::Defense,cfg);
        require(ep.lift(140,f-1,2,cfg)==0,"another epoch reused the parry hold"); ep.observe(0,2,0,140,140,Motion::Unknown,cfg); require(ep.lift(140)==0,"the hold survived a new epoch");
    }
    {   // Audit 22 Nov, the owner's 14:53 run: loaded into a cutscene, then the frozen lesson, then a run - Jin was never read as standing, the
        // reference stayed 0 and the run's whole drop went into the view. The adult's authored 169 cm stands in until a real stand is seen.
        Config cfg; const float dt=1.f/90; const float seed=169;
        State none; int f=0; for(;f<90;++f)none.observe(f,1,f?dt:0,169,169,Motion::Unknown,cfg); for(int i=0;i<200;++i,++f)none.observe(f,1,dt,147,147,Motion::Running,cfg);
        require(none.lift(147)==0 && !none.haveReference,"negative control: the failing run is not reproduced (no reference, no lift)");
        State s; f=0; for(;f<90;++f)s.observe(f,1,f?dt:0,169,169,Motion::Unknown,cfg,&seed); require(s.lift(169)==0,"the stand-in lifted a still view");
        float previous=0; for(int i=0;i<200;++i,++f){ const float cm=169-22*std::fmin(1.f,i/30.f); s.observe(f,1,dt,cm,cm,Motion::Running,cfg,&seed);
            const float now=cm+s.lift(cm); if(i)require(std::fabs(now-previous)<1.5f,"the stand-in stepped the view on entering the run"); previous=now; }
        require(std::fabs(s.lift(147)-(169-147)*2.f/3.f)<.5f,"run with the stand-in reference: the drop is not one third");
        Reference ref; ref.bind(100,100); for(int i=0;i<900;++i,++f){ s.observe(f,1,dt,163,163,Motion::Standing,cfg,&seed); if(s.haveReference)ref.remember(s.referenceCm,Motion::Standing); }
        require(ref.get() && std::fabs(*ref.get()-163)<1.f,"a real stand did not replace the stand-in reference");
    }
    std::puts("PASS: aimed item height across sprint, stop and reversal, animation height ratio, repeated reads, cadence, reference ownership, roll, exit and resets; mean drop 1/3 with the bob kept at 58-120 Hz; no overshoot on the sword-held sprint trace; eased run entry; stale observations fade; the eye level kept through a block / parry reaction");
}
