// Included in the native replay fixture. Generate real-time trajectories in
// LOCAL metres, independently of the game and XR clock origins. Use the real
// speed windows, guard zone, attack book, blade sweep and vrWant for each ask.
#include <type_traits>
namespace parry_replay {
// Keep the same generated takes runnable on the pre-fix publisher too.
template<class Publish>
static void pairedGrip(Publish send,const blade_contact::Stamp& stamp,atk::V3 hand,
                       atk::V3 tip,u64 chain,const float* room){
    if constexpr(std::is_invocable_v<Publish,const blade_contact::Stamp&,atk::V3,atk::V3,u64,const float*>)
        send(stamp,hand,tip,chain,room);
    else send(stamp,hand,tip,chain);
}
enum Path { Down, Late, Away, Axial, Side, Body, Slow, Reverse, Drift, NearMiss, HiltMiss, Short, Skim, Stop };
struct Clip {
    int rate;
    u64 center;
    Path path;
    int verdict=0;
    float zOffset=0;
    bool missingRoom=false;
    float sweep=.45f;
    Clip()=default;
    Clip(int hz,Path mode,bool weapon=true,int stage=2,bool firstAsk=false):rate(hz),path(mode){
        reset(stage); weaponKnown=weapon; center=uptime+400;
        for(int k=-rate/3;k<=0;++k)sample(llround(k*1.e9/rate),!firstAsk || k==0);
    }
    void sample(int64_t ns,bool askNow=true){
        const float t=float(ns)*1.e-6f;
        uptime=center+llround(t);
        if(vrin::cfg.turnSmooth){++vrin::turnSeq;vrin::turnAt=uptime;}
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        // A diagonal blade would obscure whether the test answered from
        // transverse travel, so the sword spans y across an x-directed blow.
        const float back[]={0,-1,0},q[]={0,0,0,1};
        const float ahead=fminf(fmaxf(-t,0),path==Late?95.f:170.f);
        float x=48,y=-38,z=123+ahead*(path==Slow?.12f:sweep);
        if(path==Short)z=123+fminf(ahead,50.f)*.36f;
        if(path==Reverse && t<-170)z=123+.45f*(340+t);
        if(path==Away)z=151-.45f*ahead;
        if(path==Side)y=98;
        if(path==NearMiss || path==HiltMiss){
            x=30;z=123;y=(path==NearMiss?39.f:66.f)+.45f*ahead;
        }
        if(path==Stop)z=123;
        if(path==Skim){y+=.45f*ahead;z=123;}
        if(path==Axial){x=84-.45f*ahead;z=123;}
        if(path==Body)z=123;
        if(path==Drift)z+=.18f*sinf(t*.055f);
        z+=zOffset;
        const float head[]={0,1.60f,path==Body?ahead*.0045f:0};
        const float grip[]={x*.01f,z*.01f,head[2]-y*.01f};
        const auto hand=atk::relativeGrip(grip,head),tip=atk::relativeTip(grip,q,head,85);
        if(qpcMs()-xtAt>=8){
            xtAt=qpcMs();
            auto &point=xt[xtW]; point.ms=xtAt;
            for(int i=0;i<3;++i)point.hp[i]=point.p[i]=grip[i];
            point.p[2]-=.85f;xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        const float datum[]={x,y,z},end[]={x,y+76,z};
        const u64 chain=publishAdultBlade(stamp,datum,back,0);
        pairedGrip(publishAdultParryMotion,stamp,hand,tip,chain,missingRoom?nullptr:grip);
        outcomeZoneStep(datum,end);
        if(!askNow)return;
        // Deliberately leave the legacy maximum clash speed live.
        clashAt=uptime;clashAtt=reg[0];clashSpd=7;clashAng=90;
        queryAttack(reg[0],7,uptime,adultAttackOwner(reg[0],comps[0]));
        verdict=proposal();
    }
    static int proposal(){
        int code=0;
        const int want=vrWant(reg[0],&code,7);
        return want==2?code:want==1?9:0;
    }
    void expect(int value,const char *what)const{
        if(verdict!=value)std::fprintf(stderr,"At %d Hz, expected %d, got %d. ",rate,value,verdict);
        check(verdict==value,what);
    }
};

static void gestures(int hz){
    Clip(hz,Late,true,2,true).expect(11,"late approach to steel earns perfect on first query");
    check(Clip::proposal()==11,"same input sample answers consistently");
    g_defStream.att=reg[0];g_defStream.told=false;g_defStream.got0=10;
    check(Clip::proposal()==10,"ordinary cannot become perfect on a repeated query");
    g_defStream={};
    Clip down(hz,Down,true,2,true);
    down.expect(10,"sustained approach earns ordinary on first query, even at zero contact age");
    for(int i=1;i<=hz/3;++i){
        const int64_t elapsed=llround(i*1.e9/hz);
        down.sample(elapsed);
        if(elapsed<45000000)down.expect(10,"brief stop at contact");
        if(elapsed>85000000)down.expect(9,"settled steel cannot spend a prior peak");
    }
    // Simulate the independent old hand restart while still holding the blade.
    icpt::trk.moving=true;icpt::trk.moveStart=uptime-15;
    check(Clip::proposal()==9,"a late hand restart cannot refresh stale steel motion");
    Clip(hz,Drift).expect(10,"small controller drift during genuine movement");
    Clip(hz,Reverse).expect(10,"combo direction change starts a real new stroke");
    Clip(hz,Body).expect(9,"moving head and grip together cannot parry");
    check(icpt::trk.moving,"body control actually passed raw room motion");
    Clip(hz,Slow).expect(9,"slow placement across steel is a block");
    Clip(hz,Side).expect(0,"motion away from an attack cannot spend a stale clash");
    for(bool weapon:{false,true}){
        Clip(hz,NearMiss,weapon).expect(0,"39 cm lateral miss inside the old line tolerance");
        Clip(hz,HiltMiss,weapon).expect(0,"66 cm lateral miss inside the old extended tolerance");
    }
    Clip(hz,Down,false).expect(10,"fresh ordinary crossing when weapon pose is missing");
    Clip(hz,Late,false).expect(11,"late line crossing stays perfect");
    Clip(hz,Away,false).expect(0,"a retreat cannot spend an old line crossing");
    Clip(hz,Axial,false).expect(9,"axial thrust along blow line is not a parry");
    Clip(hz,Down,false,0).expect(9,"a speculative query before wind-up cannot parry on the chest line");
    Clip(hz,Down,true,1).expect(10,"an actual interception in a long wind-up remains eligible");
    Clip(hz,Short,true,1,true).expect(10,"brief fast intercept in wind-up cannot become perfect");
    vrin::cfg.turnSmooth=1;
    Clip(hz,Down,true,1,true).expect(10,"smooth stick turn cannot erase real parry movement");
    Clip(hz,Body,true,1,true).expect(9,"turning without moving the hand cannot generate a parry");
    Clip(hz,Side,true,1,true).expect(0,"smooth turning cannot bank a side guard");
    vrin::cfg.turnSmooth=0;
    vrin::turnAt=0;
    // At most one new trajectory, even if the host or outcomes repeat.
    uptime+=90;
    check(Clip::proposal()<10,"duplicate host pose cannot extend active movement");
}
static void nativeSequence(){
    // Same timing as the 250 ms gap before the follow-up: do not keep
    // query results. The front guard still covers a passing attack.
    reset(1);ready();expect(9,"initial stationary crossing");
    for(int i=1;i<=16;++i){
        from.z=to.z=123.f+fminf(36.f,i*6.f);
        from.x=112-i*2.f;to.x=20-i*2.f;
        frame();
        expect(9,"continuous held crossing while the blow follows through");
    }
    check(!proof().impact,"following the moving enemy never confirms a block");
    frame(123,96);expect(0,"hand removed from path before actual impact");
    // Early static touch then a 188 ms gap and a strike towards a weapon
    // which has already left the guard. No fresh parry from that contact.
    reset(1);ready();expect(9,"early hold");
    from.z=to.z=209;
    for(int i=0;i<11;++i){frame();ask();}
    frame(123,16);expect(0,"the previous held crossing cannot convert to a moving parry");
    // The first three ordinary polls and a further poll 16 ms later
    // must keep the same ordinary answer without a synthetic receipt.
    reset(1);intercept();native.support&=~(1u<<11);
    for(int i=0;i<4;++i){
        expect(10,"ordinary parry remains ordinary through repeated native queries");
        native.support|=1u<<11;
        frame();
    }
    check(!proof().impact,"normal repeated query is not a reaction");
    reset(1);ready();expect(9,"same guard before the next attack");
    from.z=to.z=160;begin();frame();
    expect(0,"another attack cannot borrow a held crossing");
    reset(1);ready();from.z=to.z=158;
    expect(0,"a miss outside hold range");
    frame();from.z=to.z=150;
    expect(9,"a 27 cm gap closing at 5 m/s into an existing guard");
    reset(1);ready();from.z=to.z=150;
    expect(0,"a stationary 27 cm near miss");
    frame();expect(0,"no extrapolating a still weapon");
    from.z=to.z=123;
    expect(9,"same host pose but a changed enemy animation at impact");
    reset();ready();from.z=to.z=150;
    expect(0,"same-sample retry starts with a near miss");
    expect(0,"unchanged animation does not become a crossing");
    from.z=to.z=123;
    expect(0,"same-sample retry is bounded even on repeated polls");
    frame();expect(9,"next host pose sees the crossing normally");
}
enum class Lift { Steel, Line, Margin, HeadOnly, Rest, Reversed, Long, Other, ShortSteel, WideLine };
constexpr int firstQueryOnly=-1, skipLateQueries=-2;
// One independently polled hand sample trails the coherent pose by 16 ms.
// Measured tip rotation has already made the zone. The 40 ms grip chord
// only just reached speed at the intercept. For Line the weapon estimate
// is 33 cm away and the live crossing is on the chest line.
static void lift(int hz,Lift mode,bool late=true,int stage=1,int early=0,bool onHilt=false,float lowerCm=0.f){
    reset(stage);
    const u64 center=uptime+500;
    const bool line=mode==Lift::Line,steady=mode==Lift::Rest;
    from.z=to.z=line?90.f:mode==Lift::Margin?142.f:mode==Lift::Other?180.f:123.f;
    const auto height=[&](float t){
        if(steady)return 123.f;
        const float d=mode==Lift::Long?340.f:40.f;
        return (mode==Lift::Margin?153.f:mode==Lift::WideLine?143.f:123.f)+.21f*fminf(d,fmaxf(-t,0.f))-lowerCm;
    };
    const auto angle=[&](float t){
        if(steady)return 0.f;
        if(mode==Lift::ShortSteel)return .004f*fminf(40.f,fmaxf(-t,0.f));
        return .005f*fminf(160.f,fmaxf(-t,0.f));
    };
    for(int k=-int(hz*.38f);k<=0;++k){
        const int64_t ns=llround(k*1.e9/hz);
        const float t=float(ns)*1.e-6f;
        uptime=center+llround(t);
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        float z=height(t),a=angle(t);
        if(mode==Lift::Reversed && !k){z+=1.8f;a=.04f;}
        const float handZ=mode==Lift::HeadOnly?123.f:z;
        const float grip[]={.48f,handZ*.01f,onHilt?-.09f:.38f},head[]={0,1.6f+(handZ-z)*.01f,0};
        const float q[]={sinf(a*.5f),0,0,cosf(a*.5f)};
        const auto hand=atk::relativeGrip(grip,head),tip=atk::relativeTip(grip,q,head,85);
        const float datum[]={48,onHilt?35.5f:-38.f,z},back[]={0,-cosf(a),-sinf(a)};
        const float end[]={48,datum[1]-76*back[1],z-76*back[2]};
        const auto chain=publishAdultBlade(stamp,datum,back,onHilt?17.5f:0.f,onHilt?24.9f:0.f);
        pairedGrip(publishAdultParryMotion,stamp,hand,tip,chain,grip);
        if(qpcMs()-xtAt>=8){
            const float u=t-(late?16.f:0.f);
            const float raw[]={.48f,(mode==Lift::HeadOnly?123.f:height(u))*.01f,grip[2]};
            auto &p=xt[xtW];p.ms=xtAt=qpcMs();
            for(int j=0;j<3;++j)p.hp[j]=p.p[j]=raw[j];
            p.p[1]+=.85f*sinf(angle(u));p.p[2]-=.85f*cosf(angle(u));
            xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        outcomeZoneStep(datum,end);
        if(k<0){
            if(early>0 && k==-int(ceilf(.16f*hz))){
                from.z=to.z=z+38.f*tanf(a);
                expect(9,"a held crossing before the moving intercept");
                if(early==2)commit(9);
                from.z=to.z=123.f;
            }
            if(early==firstQueryOnly || (early==skipLateQueries && t>-135.f))continue;
            queryAttack(reg[0],7,uptime,adultAttackOwner(reg[0],comps[0]));
            adultIntercept(reg[0],7,uptime);
        }
    }
}
static void matchedTiming(){
    const int before=checks,prior=errors;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        // The same delayed room poll at a measured hilt, 18 cm behind the guard.
        const auto hilt=[&](Lift mode){lift(hz,mode,true,1,0,true);};
        hilt(Lift::Steel);
        auto h=adultIntercept(reg[0],7,uptime);
        check(h.measured && h.hilt && h.crossed, "paired timing receives the physical hilt");
        check(!icpt::trk.moving, "late raw poll at hilt");
        expect(10, "ordinary from measured hilt and paired onset");
        hilt(Lift::Steel);native.eligibility=1;expect(10,"blue physical hilt");
        hilt(Lift::Steel);native.unblockable=native.unparryable=true;expect(0,"red hilt");
        hilt(Lift::HeadOnly);expect(9,"head only on hilt");
        hilt(Lift::Rest);expect(9,"held hilt");
        hilt(Lift::Rest);native.eligibility=1;expect(0,"blue held hilt");
        hilt(Lift::Steel);uptime+=66;expect(9,"expired onset on hilt");
        for(auto path:{Lift::Steel,Lift::Line,Lift::Margin}){
            lift(hz,path);
            check(!icpt::trk.moving,"late room poll misses the movement onset");
            check(readAdultParryMotion().supports(adultGuard.hand.stamp.sample,qpcMs(),0,path==Lift::Line),
                  "the coherent guard and tip already qualify");
            const auto witness=adultIntercept(reg[0],7,uptime);
            check(path==Lift::Steel?witness.measured:path==Lift::Margin?witness.directMargin():
                  !witness.held && !witness.crossed && fabsf(witness.gapCm-33.f)<.1f,
                  "independent direct, margin and line routes exercised");
            expect(10,path==Lift::Line?"moving across the live blow line":"current moving weapon contact");
            check(!proof().impact,"timing is only a proposal");
            commit(10);
            icpt::trk.step(uptime,4.f,icpt::moveSpeed);
            expect(10,"late timer cannot promote an ordinary receipt");
        }
        for(int cadence:{firstQueryOnly,skipLateQueries}){
            lift(hz,Lift::Line,false,1,cadence);
            expect(10,"arrival on the line with an on-time room poll");
            lift(hz,Lift::Line,true,1,cadence);
            check(!icpt::trk.moving,"room timer misses this first or skipped query");
            expect(10,"same live line after skipped queries or on the first query");
            const auto sparse=adultIntercept(reg[0],7,uptime);
            check(!sparse.continuous && !sparse.held && !sparse.crossed,
                  "no prior weapon sweep or held guard supplied this candidate");
            expect(10,"same host pose cannot improve a repeated query");
            check(!proof().impact,"missed query recovery does not grant a native defense");
            lift(hz,Lift::Line,true,1,cadence);native.eligibility=-1;
            expect(0,"native veto of a first or skipped line");
            lift(hz,Lift::Line,true,1,cadence);native.support=1u<<9;
            expect(0,"line cannot become a held block on a block-only attack");
            lift(hz,Lift::Line,true,1,cadence);native.eligibility=1;
            expect(10,"a live moving line still has to pass parry-only eligibility");
            lift(hz,Lift::Line,true,1,cadence);uptime+=16;
            expect(10,"first line includes an on-time sample at its boundary");
            lift(hz,Lift::Line,true,1,cadence);uptime+=17;
            expect(0,"old pose cannot supply the current 16 ms line");
            lift(hz,Lift::Line,true,1,cadence);begin();
            expect(0,"another occurrence cannot inherit a lifted hand");
            lift(hz,Lift::Line,true,0,cadence);
            expect(0,"skipped queries before wind-up have no attack line");
            lift(hz,Lift::Line,true,1,cadence);vrin::headYawNow=150;
            expect(0,"another attack outside the view cannot spend the gesture");
            lift(hz,Lift::HeadOnly,true,1,cadence);from.z=to.z=90;
            expect(0,"head movement alone cannot supply the first line");
            lift(hz,Lift::Rest,true,1,cadence);from.z=to.z=90;
            expect(0,"a still pose cannot supply a missing crossing");
            lift(hz,Lift::WideLine,true,1,cadence);from.z=to.z=90;
            expect(0,"a missing query cannot widen the 18 cm visible blade line");
            lift(hz,Lift::Line,true,1,cadence);oz::motionStart=0;
            expect(0,"a missing active zone cannot supply a new line");
            lift(hz,Lift::Line,true,1,cadence);++g_renderEpoch;
            expect(0,"a prior scene cannot supply the first line");
        }
        lift(hz,Lift::ShortSteel);
        check(!readAdultParryMotion().blade && readAdultParryMotion().burst==qpcMs(),
              "short contact qualifies only for a burst on real steel");
        expect(10,"a brief central crossing on the paired grip can earn ordinary only");
        lift(hz,Lift::Rest);expect(9,"stationary sword still blocks");
        lift(hz,Lift::HeadOnly);expect(9,"head motion over a stationary room grip");
        lift(hz,Lift::Other);ph[0].st=0;expect(0,"no stale movement outside a live attack");
        lift(hz,Lift::Steel,true,0);expect(9,"no moving recovery before wind-up");
        lift(hz,Lift::Steel);icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;
        expect(9,"an existing too-early timer cannot be bypassed");
        lift(hz,Lift::Long);icpt::trk={};
        expect(9,"a continuous movement beyond the lead cannot restart on a timer dropout");
        lift(hz,Lift::Steel,true,1,1);expect(10,"a provisional earlier block can still become a parry");
        lift(hz,Lift::Steel,true,1,2);expect(9,"a committed earlier block cannot change");
        lift(hz,Lift::Steel);begin();expect(9,"the next blow cannot inherit this stroke");
        lift(hz,Lift::Steel);++g_renderEpoch;expect(0,"prior scene does not supply an onset");
        lift(hz,Lift::Steel);vrin::headYawNow=150;expect(0,"an attacker outside view is ineligible");
        lift(hz,Lift::Steel);native.eligibility=-1;expect(0,"native ineligibility veto");
        lift(hz,Lift::Steel);native.eligibility=1;expect(10,"parry-only attack allows a proven intercept");
        lift(hz,Lift::Steel);native.support=1u<<9;expect(9,"physical block-only fallback");
        lift(hz,Lift::Line);native.support=1u<<9;expect(0,"a line alone cannot force a block-only attack");
    }
    qpcOffset=-25000;
    lift(144,Lift::Reversed,true,1,firstQueryOnly);from.z=to.z=90;
    expect(0,"a reversal cannot spend the first attack line");
    lift(144,Lift::Reversed);
    check(readAdultParryMotion().supports(adultGuard.hand.stamp.sample,qpcMs(),0,false),
          "the previous travel on the reversed movement would otherwise qualify");
    expect(9,"the last sample reversed the earlier chord");
    lift(72,Lift::Steel);uptime+=66;expect(9,"expired pose cannot lend movement");
    lift(72,Lift::Steel);ph[0].blowStart=uptime+1;expect(9,"onset predates a new attack");
    lift(72,Lift::Steel);commit(9);expect(9,"a confirmed native block is final");
    lift(72,Lift::Steel,false);expect(11,"the original perfect timing still wins");
    lift(72,Lift::Steel);combat_style::useClassic=true;
    clashAtt=reg[0];clashAt=uptime;clashSpd=1;clashAng=90;
    expect(9,"Classic keeps its own clash and movement rules");
    combat_style::useClassic=false;
    lift(72,Lift::Steel);fp::rigKind=634;
    clashAtt=reg[0];clashAt=uptime;clashSpd=5;clashAng=90;
    expect(9,"the child lesson cannot use the adult onset");
    fp::rigKind=655;
    if(prior==errors)std::printf("PASS %d synchronized grip timing checks at 16 rates.\n",checks-before);
}
// The same physical motion on four sample phases, independently of the
// first game query. End on an identical blade and a known transverse hit.
enum class Travel { Linear, Wrist, Head, HeadWrist, Torso, Split };
static int timedPath(int rate,float phase,Travel mode,int duration,int settle,
                 int lateBlow=0,int receipt=0,int eligibility=0){
    reset(1);
    const u64 center=uptime+600;
    bool changed=false;
    const bool wrist=mode==Travel::Wrist || mode==Travel::HeadWrist;
    for(int k=-rate/2;k<=0;++k){
        const int64_t ns=k?llround((k+phase)*1.e9/rate):0;
        const float t=float(ns)*1.e-6f;
        if(lateBlow && !changed && t>=-lateBlow){
            uptime=center-lateBlow;begin(0,1);changed=true;
        }
        uptime=center+llround(t);
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const auto clamp=[](float v,float limit){return fminf(fmaxf(v,0),limit);};
        const float d=clamp(-t-settle,duration);
        const bool split=mode==Travel::Split;
        const float z=123.f+(split?.185f:.45f)*d+(split?.045f*clamp(-t,settle):0.f);
        const float tilt=split?.009f*clamp(-t,30.f):(wrist?.006f:0.f)*clamp(-t,80.f);
        const float headZ=(mode==Travel::Head?.32f:mode==Travel::HeadWrist?.20f:0.f)*clamp(-t,80.f);
        const float body=mode==Travel::Torso?.45f*d:-headZ;
        const float grip[]={.48f,z*.01f,.38f},head[]={0,1.60f+body*.01f,0};
        const float q[]={sinf(tilt*.5f),0,0,cosf(tilt*.5f)};
        const auto hand=atk::relativeGrip(grip,head),tip=atk::relativeTip(grip,q,head,85);
        const float datum[]={48,-38,z},back[]={0,-cosf(tilt),-sinf(tilt)};
        const float end[]={48,-38-76*back[1],z-76*back[2]};
        const auto chain=publishAdultBlade(stamp,datum,back,0);
        pairedGrip(publishAdultParryMotion,stamp,hand,tip,chain,grip);
        if(qpcMs()-xtAt>=8){
            auto &p=xt[xtW];p.ms=xtAt=qpcMs();
            for(int i=0;i<3;++i)p.p[i]=p.hp[i]=grip[i];
            p.p[1]+=.85f*sinf(tilt);p.p[2]-=.85f*cosf(tilt);
            xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        outcomeZoneStep(datum,end);
    }
    native.eligibility=eligibility;
    const int result=ask();
    check(!proof().impact,"the sampled pose is a proposal");
    if(receipt){
        commit(receipt);
        frame(123,75);
        expect(receipt,"guard release preserves the actual native receipt");
    }
    return result;
}
static void stoppedGuards(){
    const int prior=errors,before=checks;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        for(float offset:{0.f,.25f,.5f,.75f}){
            auto take=[&](Travel kind,int duration,int still,int next=0,int receipt=0,int eligibility=0){
                return timedPath(hz,offset,kind,duration,still,next,receipt,eligibility);
            };
            check(take(Travel::Linear,0,0)==9,"motionless grip blocks");
            check(take(Travel::Wrist,0,0)==9,"rotation around a stationary grip cannot parry");
            check(take(Travel::Torso,120,0)==9,"moving grip and head together cannot parry");
            // A previous 1.85 m/s approach followed by a 0.45 m/s drift
            // cannot lend its grip speed to a later rotation of the tip.
            check(take(Travel::Split,120,50)==9,"independent fast grip and tip cannot parry");
            check(take(Travel::Split,120,50,0,0,1)==0,"split motion cannot parry a blue attack");
            check(take(Travel::Linear,320,0)==9,"the same early motion remains outside the lead");
            check(take(Travel::Linear,170,0)==10,"deliberate ordinary parry");
            check(take(Travel::Linear,95,0)==11,"late perfect parry");
            check(take(Travel::Linear,120,45)==10,"short delivery after a live intercept");
            check(take(Travel::Linear,120,60,15)==9,"settled hand cannot parry a new wind-up");
            check(take(Travel::Linear,170,0,15)==10,"a moving intercept of that new blow remains valid");
            check(take(Travel::Linear,95,0,15)==11,"the new blow can still be perfectly parried");
            for(int still:{100,110,125,155}){
                check(take(Travel::Linear,120,still)==9,"held steel after an early approach");
                check(take(Travel::Wrist,120,still)==9,"a later wrist rotation cannot refresh a stopped grip");
                check(take(Travel::Head,120,still)==9,"a head shift over a stopped grip cannot renew movement");
                check(take(Travel::HeadWrist,120,still)==9,"lean and rotation cannot revive the earlier grip");
            }
            check(take(Travel::Head,120,100,0,0,1)==0,"held blade remains ineligible on parry-only steel");
            check(take(Travel::Linear,170,0,0,0,1)==10,"a translated parry is eligible on the same steel");
            check(take(Travel::Linear,95,0,0,0,-1)==0,"native eligibility still wins");
            for(int outcome:{9,10,11})
                check(take(Travel::Linear,95,0,0,outcome)==11,"same proposal before each native decision");
        }
    }
    qpcOffset=-25000;
    if(prior==errors)std::printf("PASS %d stopped-grip and receipt checks at 16 rates and four sample phases.\n",checks-before);
}
// One held guard at first. Move the grip and tip together at 8 m/s.
// Positive starts move away. A negative start passes through the steel.
// For the hilt the enemy is 18 cm behind the physical guard.
static int departing(int hz,int sign,float along,int duration,bool hilt,
                     int moving=0,bool blue=false,bool commitBlock=false){
    reset(1);
    const auto epoch=uptime+420;
    const int steps=int(ceilf(hz*.001f*duration));
    const int lead=hz/3;
    int last=0,peak=0;
    for(int i=-lead;i<=steps;++i){
        const auto ns=i==steps?int64_t(duration)*1000000:llround(i*1.e9/hz);
        const float elapsed=fmaxf(0.f,float(ns)*1.e-6f);
        uptime=epoch+llround(ns*1.e-6);
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(epoch+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const float z=123.f+sign*(along+.8f*elapsed);
        from.z=to.z=123.f+sign*moving*elapsed/duration;
        const float grip[]={.48f,z*.01f,hilt?-.09f:.38f},head[]={0,1.6f,0},q[]={0,0,0,1};
        const float datum[]={48,hilt?35.5f:-38.f,z},back[]={0,-1,0},tip[]={48,datum[1]+76,z};
        const auto chain=publishAdultBlade(stamp,datum,back,hilt?17.5f:0.f,hilt?24.9f:0.f);
        pairedGrip(publishAdultParryMotion,stamp,atk::relativeGrip(grip,head),atk::relativeTip(grip,q,head,85),chain,grip);
        if(qpcMs()-xtAt>=8){
            auto &p=xt[xtW];p.ms=xtAt=qpcMs();
            for(int j=0;j<3;++j)p.p[j]=p.hp[j]=grip[j];
            p.p[2]-=.85f;xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        outcomeZoneStep(datum,tip);
        if(i<0)continue;
        native.eligibility=blue?1:0;
        last=ask();
        if(i==0){
            check(last==(blue?0:9),"initial held contact cannot be a moving defense");
            const auto witness=adultIntercept(reg[0],7,uptime);
            check(witness.measured && witness.hilt==hilt,"initial contact on the specified visible segment");
            if(commitBlock)commit(9);
        }else if(last>peak)peak=last;
    }
    if(commitBlock)check(last==9,"a committed block keeps its grade through withdrawal");
    if(duration==48 && along>=0 && !commitBlock)check(last==0,"withdrawing beyond the guard releases it");
    return peak;
}
static void testDeparting(){
    const int prior=errors,before=checks;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240})
        for(int dir:{1,-1})for(bool hilt:{false,true}){
            for(int span:{16,32,48}){
                for(float gap:{0.f,3.f,7.f})
                    check(departing(hz,dir,gap,span,hilt)<=9,"pulling away cannot initiate a parry");
                check(departing(hz,dir,-7.f,span,hilt)==10,"a real pass through the opposing weapon still parries");
            }
            check(departing(hz,dir,0,16,hilt,0,true)==0,"withdrawing alone cannot parry a blue attack");
            check(departing(hz,dir,-7,16,hilt,0,true)==10,"actual crossing can parry a blue attack");
            check(departing(hz,dir,0,16,hilt,12)==10,"the enemy actively follows the new movement");
            check(departing(hz,dir,0,48,hilt,0,false,true)==9,"withdrawal respects the accepted block");
        }
    if(prior==errors)std::printf("PASS %d guard release checks on steel and hilt at 16 rates.\n",checks-before);
}
static void boundaries(){
    adult_parry::Trace trace;
    blade_contact::Stamp s{{1,1,655},1,1,9000000000LL,3,4,0};
    auto move=[&](float x,u64 now){
        ++s.tick;++s.serial;
        return trace.record(s,{x,0,0},{x,85,0},now,now+5000,1.6f,.4f,3,20,1);
    };
    move(0,500);s.sample+=60000000;
    auto m=move(24,560);
    check(m.supports(s.sample,625,65,true) && !m.supports(s.sample,626,0,false),
          "deceleration lifetime is measured in elapsed milliseconds");
    check(!m.supports(s.sample+1,560,0,true) && !m.supports(s.sample,559,0,true) &&
          !m.supports(s.sample,561,66,false),"wrong sample, clock rewind and expired crossing");
    check(!move(90,625).supports(s.sample,626,0,true),"duplicate sample cannot move the sword");
    check(!move(90,730).supports(s.sample,730,0,true),"expired duplicate does not renew tracking");
    s.sample+=10000000;
    check(!move(60,740).blade,"first fresh sample after delayed duplicates only primes the path");
    trace={};
    move(0,615);s.sample+=10000000;
    m=move(6,625);
    check(m.supports(s.sample,625,0,false) && !m.supports(s.sample,625,30,false),
          "a new stroke cannot spend a touch before its first moving interval");
    ++s.recenter;s.sample+=10000000;
    check(!move(60,635).hand,"recenter resets the path");
    ++s.origin;s.sample+=10000000;
    check(!move(20,645).blade,"LOCAL origin change resets the path");
    ++s.actor.epoch;s.sample+=10000000;
    check(!move(60,655).blade,"owner change resets the path");
    ++s.tick;s.sample+=10000000;
    check(!move(20,665).blade,"missing simulation tick breaks the path");
    s.sample-=5000000;
    check(!move(80,670).blade,"backward XR stamp breaks the path");
    s.sample+=130000000;
    check(!move(20,800).blade,"tracking gap breaks the path");
    s.sample+=10000000;
    check(!move(NAN,810).stamp.valid(),"invalid local hand cancels tracking");
    check(!move(70,815).blade,"a fresh sample after loss only primes the path");
}

// Use elapsed XR time for the movement and vary both the first outcome
// query and pose sampling independently. These are synthetic trajectories.
enum class Stroke { Vertical, Horizontal, Hilt, Thrust, Body, HeadOnly, Beside };
struct StrokeTest {
    float speed=3.6f, duration=50.f, height=123.2f, gap=0.f;
    int direction=1;
    Stroke kind=Stroke::Vertical;
    void sample(int hz,float phase,int every,bool cold=false,bool pollOutcome=false)const{
        reset(1);
        const u64 arrival=uptime+500;
        const bool horizontal=kind==Stroke::Horizontal,hilt=kind==Stroke::Hilt;
        from.z=to.z=horizontal?123.2f:height-direction*gap;
        if(horizontal)from.y=to.y=-direction*gap;
        for(int k=cold?-1:-hz/3;k<=0;++k){
            const int64_t ns=k?llround((k+phase)*1.e9/hz):0;
            const float ms=float(ns)*1.e-6f;
            uptime=arrival+llround(ms);
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
                tick,tick,int64_t(arrival+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float d=direction*.1f*speed*fminf(-ms,duration);
            const float x=64.f+(kind==Stroke::Thrust?d:0.f);
            const float y=horizontal?d:hilt?35.5f:kind==Stroke::Beside?39.f:-33.f;
            const float z=horizontal?90.f:height+(kind==Stroke::Thrust?0.f:d);
            const float grip[]={x*.01f,(kind==Stroke::HeadOnly?height:z)*.01f,hilt?-.09f:-y*.01f};
            const float head[]={0,1.6f+(kind==Stroke::Body?d:kind==Stroke::HeadOnly?-d:0)*.01f,0};
            const float q[]={horizontal?.70710678f:0.f,0,0,horizontal?.70710678f:1.f};
            const float datum[]={x,y,z},back[]={0,horizontal?0.f:-1.f,horizontal?-1.f:0.f};
            const float end[]={x,y-76*back[1],z-76*back[2]};
            const auto chain=publishAdultBlade(stamp,datum,back,hilt?17.5f:0.f,hilt?24.9f:0.f);
            pairedGrip(publishAdultParryMotion,stamp,atk::relativeGrip(grip,head),
                       atk::relativeTip(grip,q,head,85),chain,grip);
            if(qpcMs()-xtAt>=8){
                auto &p=xt[xtW];p.ms=xtAt=qpcMs();
                for(int i=0;i<3;++i)p.p[i]=p.hp[i]=grip[i];
                if(horizontal)p.p[1]+=.85f;else p.p[2]-=.85f;
                xtW=(xtW+1)%64;if(xtN<64)++xtN;
            }
            outcomeZoneStep(datum,end);
            if(k<0 && every>0 && k%every==0){
                if(pollOutcome){ask();continue;}
                queryAttack(reg[0],7,uptime,adultAttackOwner(reg[0],comps[0]));
                adultIntercept(reg[0],7,uptime);
            }
        }
    }
};

static void shortInterceptions(){
    const int prior=errors,before=checks;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        for(float phase:{0.f,.25f,.5f,.75f})for(int direction:{-1,1})for(int every:{0,1,3}){
            const auto play=[&](Stroke kind,float gap,float speed=3.6f,float duration=50.f,float z=123.2f){
                StrokeTest{speed,duration,z,gap,direction,kind}.sample(hz,phase,every);
            };
            for(auto axis:{Stroke::Vertical,Stroke::Horizontal}){
                play(axis,0);
                expect(10,"a brief intercept on steel is ordinary on every pose phase");
                play(axis,12);
                expect(10,"the same short stroke approaching the direct margin");
                expect(10,"a repeated query cannot upgrade a recovered ordinary parry");
                check(!proof().impact,"a margin proposal is not a native receipt");
                play(axis,12.5f);
                expect(9,"the same short stroke outside the margin remains a block");
                play(axis,73,4.5f);
                expect(10,"22.5 cm across a live blow line supplies an ordinary parry");
                play(axis,73);
                expect(0,"18 cm does not meet the 20 cm travel requirement for a blow line");
            }
            play(Stroke::Hilt,0);expect(10,"a short intercept also works on the physical hilt");
            play(Stroke::Body,0);expect(9,"head and hand moved together");
            play(Stroke::HeadOnly,11);expect(9,"the room grip stayed still");
            play(Stroke::Thrust,11);expect(9,"moving along the estimated weapon does not close a margin");
            play(Stroke::Thrust,73,4.5f);expect(0,"travel along the blow line is not transverse");
            play(Stroke::Beside,0);expect(0,"fast movement to the side is still a miss");
            // During the last 16 ms the blade crosses exactly from +3.2 cm
            // to -3.2 cm or vice versa. The two endpoint distances are equal.
            play(Stroke::Vertical,73,4.f,80.f,123.2f-3.2f*direction);
            const int grade=ask();
            check(every?grade==10 || grade==11:grade==10,"interior crossing survives first and repeated observations");
        }
        for(int cadence:{0,firstQueryOnly,skipLateQueries}){
            // Two centimetres beyond the line with an independent input poll
            // already 16 ms behind. A query in the middle must not erase it.
            lift(hz,Lift::Line,true,1,cadence,false,2.6f);
            expect(10,"the same paired intercept just past the center of the attack");
        }
        const auto enter=[&](){StrokeTest{4.5f,50,123.2f,73}.sample(hz,0,0);};
        enter();native.eligibility=-1;expect(0,"native refusal wins over a short crossing");
        enter();native.unblockable=native.unparryable=true;expect(0,"a short crossing cannot stop a red attack");
        enter();native.support=1u<<9;expect(0,"no stationary guard from a short blow-line approach");
        enter();native.eligibility=1;expect(10,"blue still allows a real transverse approach");
        enter();ph[0].st=0;expect(0,"no blow line for a speculative attack");
        enter();oz::zoneUntil=0;expect(0,"missing guard zone refuses a paired crossing");
        enter();uptime+=17;expect(0,"an old pose cannot supply the new 16 ms crossing");
        enter();++g_renderEpoch;expect(0,"old scene cannot supply a short crossing");
        enter();vrin::headYawNow=150;expect(0,"offscreen attacker cannot spend a short motion");
        enter();icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;
        expect(0,"the short stroke cannot bypass a rejected lead timer");
    }
    qpcOffset=-25000;
    // Full hContact polls during the approach must not allow an early
    // ordinary proposal to displace a later perfect interception.
    StrokeTest{3.6f,80,123.2f,12}.sample(100,.75f,1,false,true);
    expect(11,"approaching the steel cannot lock an early ordinary parry");
    StrokeTest{3.6f,95,123.2f,73}.sample(45,.25f,1,false,true);
    expect(11,"approaching the blow line cannot lock an early ordinary parry");
    StrokeTest{3.6f,95,123.2f,73}.sample(30,0,1,false,true);
    expect(11,"sparse full queries preserve the late perfect interception");
    // On a new tracking chain a tiny change over two close samples
    // must not be enough for a perfect parry. Keep a real fast intercept.
    for(int cadence:{0,1})for(int sign:{-1,1}){
        const auto cold=[&](int rate,float speed){
            StrokeTest{speed,50,135,0,sign}.sample(rate,0,cadence,true);
        };
        cold(125,4);expect(9,"3.2 cm after reacquisition can block but cannot parry");
        cold(125,4);native.eligibility=1;expect(0,"a tiny first step cannot parry a blue attack");
        cold(100,8);expect(11,"8 cm after reacquisition remains a real late intercept");
    }
    if(prior==errors)std::printf("PASS %d brief parry and attack-line checks with three query cadences, four pose phases and 16 rates.\n",checks-before);
}

// An early weapon query may be provisional, repeated, or followed by a real
// receipt. A settled grip should not be able to reuse an earlier high speed.
enum class Settle { Still, Tremor, Drift, Turn, Lean, Walk, Nudge };
static int settled(int hz,Settle kind,int delay,int polls,bool perfect,bool newAttack=false,
                   int receipt=0,int eligibility=0,float incoming=0,float height=123.f){
    reset(1);
    const u64 center=uptime+450;
    const int onset=perfect?95:170;
    const int last=int(ceilf(delay*.001f*hz));
    int answer=0;
    bool changed=false;
    for(int k=-hz/3;k<=last;++k){
        const int64_t ns=k==last?int64_t(delay)*1000000:llround(k*1.e9/hz);
        const float t=float(ns)*1.e-6f;
        if(newAttack && !changed && t>=delay-15){
            uptime=center+delay-15;begin(0,1);changed=true;
        }
        uptime=center+llround(t);
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const float age=fmaxf(t,0.f);
        const float jitter=.3f*sinf(age*.21f);
        const float later=fminf(30.f,fmaxf(0.f,age-40.f));
        const float tilt=kind==Settle::Turn?.006f*later:0.f;
        const float headStep=kind==Settle::Lean?-.35f*later:kind==Settle::Walk?.35f*later:0.f;
        const float small=kind==Settle::Tremor || kind==Settle::Turn?jitter:
                          kind==Settle::Nudge && k==last?.5f:kind==Settle::Drift?-.06f*age:0.f;
        const float z=height+.45f*fminf(float(onset),fmaxf(-t,0.f))+small;
        const float grip[]={.48f,(z+(kind==Settle::Walk?headStep:0))*.01f,.38f};
        const float head[]={0,1.6f+headStep*.01f,0},q[]={sinf(tilt*.5f),0,0,cosf(tilt*.5f)};
        const float datum[]={48,-38,z},back[]={0,-cosf(tilt),-sinf(tilt)};
        const float end[]={48,-38-76*back[1],z-76*back[2]};
        const auto chain=publishAdultBlade(stamp,datum,back,0);
        pairedGrip(publishAdultParryMotion,stamp,atk::relativeGrip(grip,head),
                   atk::relativeTip(grip,q,head,85),chain,grip);
        if(qpcMs()-xtAt>=8){
            auto &p=xt[xtW];p.ms=xtAt=qpcMs();
            for(int j=0;j<3;++j)p.p[j]=p.hp[j]=grip[j];
            p.p[1]+=.85f*sinf(tilt);p.p[2]-=.85f*cosf(tilt);
            xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        outcomeZoneStep(datum,end);
        from.z=to.z=height-std::clamp(incoming*(float(delay)-t),-70.f,70.f);
        if(k<0){if(polls==3)ask();continue;}
        if(k==0 && polls){
            const int early=ask();
            if(!incoming)check(early==(perfect?11:10),"earlier movement had a real parry proposal");
            else if(height>150)check(early<10,"no parry before the incoming weapon reaches the high guard");
            else check(early>=10,"actual earlier line crossing established a parry");
            if(receipt)commit(receipt);
        }else if(k==last){
            native.eligibility=eligibility;
            answer=ask();
            check(ask()==answer,"repeated outcome checks respect settled grip");
            if(!receipt)check(!proof().impact,"proposal and repeated polls cannot confirm impact");
        }else if(polls>1)ask();
    }
    return answer;
}

// An incoming cut passed a guard that had just stopped lifting. The last
// query missed the visible blade by 24.3 cm, then steel touched the grip
// at 2.7 cm. Replay the timing and distances, not an assumed exact pose.
// Also put the same threat across the cutting edge rather than the grip.
static int meetGuard(bool hilt,bool cut,bool early,int mode,int delay,int dir,float speed){
    reset(1);
    const u64 center=uptime+450;
    const int onset=early?150:68;
    const float high=162.f;
    const float y=hilt?35.5f:-38.f;
    const float miss=hilt?sqrtf(24.3f*24.3f-18.f*18.f):24.3f;
    int verdict=-1,prior=0;
    for(int k=-18;k<=1;k++){
        const int ms=k==1?delay:k*16;
        uptime=center+ms;
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(center+7000+ms)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const float z=high-dir*(ms>0 ? float(ms)*(cut?.45f:speed):.45f*fmaxf(-float(onset),float(ms)));
        const float grip[]={.48f,z*.01f,hilt?-.09f:.38f},head[]={0,1.6f,0},q[]={0,0,0,1};
        const float datum[]={48,y,z},back[]={0,-1,0},end[]={48,y+76,z};
        const auto chain=publishAdultBlade(stamp,datum,back,hilt?17.5f:0.f,hilt?24.9f:0.f);
        pairedGrip(publishAdultParryMotion,stamp,atk::relativeGrip(grip,head),
                   atk::relativeTip(grip,q,head,85),chain,grip);
        auto& p=xt[xtW];p.ms=xtAt=qpcMs();
        for(int j=0;j<3;++j)p.p[j]=p.hp[j]=grip[j];
        p.p[2]-=.85f;xtW=(xtW+1)%64;if(xtN<64)++xtN;
        outcomeZoneStep(datum,end);
        from.z=to.z=k==1?z-dir*2.7f:high-dir*fminf(135.f,miss-float(ms)*.45f);
        if(k>=-13){
            if(k==1){native.eligibility=mode==1;native.unblockable=native.unparryable=mode==2;}
            if(k>=0 && delay==22)uptime+=k?4:7;
            verdict=ask();
            if(k==0){
                prior=verdict;
                const auto w=adultIntercept(reg[0],7,uptime);
                check(!w.crossed && !w.held && fabsf(w.gapCm-24.3f)<.1f,"known miss before arrival");
            }
            if(k==1){
                const auto w=adultIntercept(reg[0],7,uptime);
                check(w.held && w.crossed && w.hilt==hilt && fabsf(w.gapCm-2.7f)<.1f,
                      "accurate hilt or steel contact remains available for a block");
                if(!cut && !early && dir==1 && delay==22 && speed==.06f){
                    const auto m=readAdultParryMotion();
                    check(m.drive+26==qpcMs() && m.blade+4==qpcMs(),"grip and tip ages match the reported encounter");
                }
                check(ask()==verdict,"repeated physical poll keeps the same answer");
            }
        }
    }
    check(prior==(hilt && dir==-1?10:0),"only the upward hilt drive earned an earlier moving intercept");
    return verdict;
}
static void lateArrivalCases(){
    const int before=checks,prior=errors;
    for(bool hilt:{true,false})for(bool early:{true,false})for(bool cut:{false,true})
    for(int dir:{-1,1})for(int dt:{9,12,16,19,22,25,30})for(float speed:{.0f,.06f,.13f}){
        const int v=meetGuard(hilt,cut,early,0,dt,dir,speed);
        // In the upward grip case the hand and enemy already crossed
        // the predicted attack line. Preserve a proposal earned there.
        const int wanted=hilt && dir==-1?10:cut?(early?10:11):9;
        if(v!=wanted)std::fprintf(stderr,"Guard hilt %d early %d moving %d direction %+d dt %d drift %.2f grade %d\n",
                                  hilt,early,cut,dir,dt,speed,v);
        check(v==wanted,"an arrival requires a deliberate intercept to earn a new parry");
        if(!hilt || dir==1){
            check(meetGuard(hilt,cut,early,1,dt,dir,speed)==(cut?(early?10:11):0),"blue requires an intentional parry");
            check(!meetGuard(hilt,cut,early,2,dt,dir,speed),"native unblockable and unparryable rules remain in force");
        }
    }
    if(prior==errors)std::printf("PASS %d late weapon arrival checks, including held and moving grip contacts.\n",checks-before);
}

static void settledGuards(){
    const int prior=errors,before=checks;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        for(bool perfect:{false,true}){
            for(auto kind:{Settle::Still,Settle::Tremor,Settle::Drift,Settle::Turn,Settle::Lean,Settle::Walk,Settle::Nudge}){
                for(int polls:{0,1,2}){
                    check(settled(hz,kind,45,polls,perfect)>9,"same-blow deceleration remains eligible");
                    check(settled(hz,kind,80,polls,perfect)==9,"a stationary or settling guard only blocks");
                }
                check(settled(hz,kind,60,2,perfect,true)==9,"a new windup cannot spend a settled grip");
                check(settled(hz,kind,60,2,perfect,true,0,1)==0,"a new blue attack needs new movement");
            }
            for(int receipt:{9,10,11})
                check(settled(hz,Settle::Tremor,95,2,perfect,false,receipt)==receipt,
                      "a committed native decision survives a settling hand");
            // High guard, no earlier line crossing. At the last deliberate
            // grip pose the enemy was still 40-57 cm from the katana. The
            // enemy arrives after the arm stops. Only a block is earned.
            for(int polls:{1,2})for(float dir:{-.88f,.88f}){
                for(auto kind:{Settle::Still,Settle::Tremor,Settle::Drift}){
                    check(settled(hz,kind,45,polls,perfect,false,0,0,dir,162)==9,
                          "late weapon arrival alone cannot upgrade a high guard");
                    check(settled(hz,kind,65,polls,perfect,false,0,1,dir,162)==0,
                          "late weapon arrival alone cannot parry a blue attack");
                }
                check(settled(hz,Settle::Still,16,polls,perfect,false,0,0,dir,162)>9,
                      "close follow-through is still eligible");
                check(settled(hz,Settle::Still,45,polls,perfect,false,0,0,dir)>9,
                      "an earlier real line crossing survives physical delivery");
            }
            // The query can precede discovery of this attack's wind-up.
            // Keep its instance constant so it is the movement, rather than
            // an attacker or instance change, that must reject a stale offer.
            Clip clip(hz,perfect?Late:Down,true,1,true);
            observedAttacks={};ph[0]={};ph[0].own=reg[0];
            const auto id=*(u32*)(comps[0]+0x650);
            check(ask()==(perfect?11:10),"intercept before the reported wind-up");
            uptime+=5;begin(0,1);*(u32*)(comps[0]+0x650)=id;
            for(int i=1;i<=int(ceilf(hz*.05f));++i)
                clip.sample(i*20<hz?llround(i*1.e9/hz):50000000,false);
            expect(9,"a pre-windup provisional grade cannot outlive the stopped movement");
        }
    }
    qpcOffset=-25000;
    // An early approach from above, followed by a clear miss, then
    // arrival at an already raised guard. The expired early contact must
    // not hide that miss when queries spanned the whole approach.
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        check(settled(hz,Settle::Still,45,3,false,false,0,0,-.88f,162)==9,
              "old contact cannot conceal a later miss before a stationary block");
    }
    if(prior==errors)std::printf("PASS %d grip settling, delayed wind-up and repeated native checks at 16 rates.\n",checks-before);
}

// Scenarios from the two opening 5aaff71d1cecac23 misses. These reproduce
// interval, motion and separation, not a recording of the full 3-D poses.
static void runningInterceptions(){
    const int prior=errors,before=checks;
    enum Mode { Grip, Delayed, FirstStep, Oblique, Stationary, Retreat, Along, Reversed, Tip, Beyond, Behind, Reused, Walk,
                Lost, NoGrip, NoHero, Stale, SlowGrip, Slide, Frozen, Expired, Early, Red, NoParry, ProjectAway,
                BlueGrip, BlueHeld, BlueLate, BlueFar, BlueTooEarly, BlueNoRoom, BlueNoParry,
                Through, Far, Wide, Near, Previous };
    const auto play=[](int hz,Mode mode,float sign){
        reset(1); const u64 center=uptime+1250;
        const bool line=mode>=Through;
        const bool blue=mode>=BlueGrip && mode<=BlueNoParry;

        const int count=hz/4;
        for(int k=-count;k<=0;++k){
            const int64_t ns=llround(k*1.e9/hz);
            const float t=float(ns)*1.e-6f;
            uptime=center+llround(t);
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp pose{{(uintptr_t)hero,fp::rigEpoch.load(),655},
                 tick,tick,int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float elapsed=fminf(-t,fmaxf(22.f,1000.f/hz));
            const float shift=mode==Stationary || mode==BlueHeld?0.f:(mode==SlowGrip?.12f:.19f)*elapsed;
            const float lean=mode==Reversed && k==0?2.5f:0.f;
            const float h=mode==Along?0.f:shift+lean;
            const float travel=mode==Along?shift:0.f;
            const float y=sign*(line?(mode==Near?32.f:-17.5f)+fminf(-t,80.f)*.57f:
                                (mode==Behind?90.f:0.f)+h);
            const float x=mode==Beyond?38.f:48.f+travel;
            const float z=line?95.f:141.f;
            const float grip[]={x*.01f,z*.01f,-.01f*y};
            const float head[]={0,1.60f,mode==Walk?grip[2]:0};
            const float a=line?0.f:.004f*elapsed;
            const float q[]={sinf(.78539816f-a*.5f),0.f,0.f,cosf(.78539816f-a*.5f)};
            auto hand=atk::relativeGrip(grip,head),tip=atk::relativeTip(grip,q,head,85);
            if(!line){tip=hand;tip.z+=85;tip.y+=sign*.025f*elapsed;}
            const float origin[]={x,y,z},back[]={0,0,-1},end[]={x,y,z+76};
            const auto chain=publishAdultBlade(pose,origin,back,0,mode==NoGrip?0.f:24.9f);
            pairedGrip(publishAdultParryMotion,pose,hand,tip,chain,mode==Lost || mode==BlueNoRoom?nullptr:grip);
            if(!line && qpcMs()-xtAt>=8){
                auto &p=xt[xtW];p.ms=xtAt=qpcMs();
                for(int i=0;i<3;++i)p.p[i]=p.hp[i]=grip[i];
                p.p[1]+=.85f;xtW=(xtW+1)%64;if(xtN<64)++xtN;
            }
            outcomeZoneStep(origin,end);
            // 1:04 came within 11 cm of the hilt during a parry-only
            // attack. A matched early drive can precede a full speed sample.
            const float tx=mode==Delayed || mode==BlueFar?-16.f:mode==FirstStep || blue?-11.f:mode==ProjectAway?11.f:-6.8f;
            const float incoming=(mode==Retreat || mode==Reused?0.f:fminf(-t,60.f)*.48f);
            const float offset=mode==Retreat?-fminf(-t,9.f)*.20f:incoming;
            const float enemyY=sign*(tx+(mode==ProjectAway?offset:-offset));
            const float enemyZ=mode==Tip?222.f:mode==Beyond?108.f:117.f;
            from={128.f+incoming,enemyY,enemyZ};to={20.f+incoming,enemyY,enemyZ};
            if(mode==Oblique){
                to={48.f+incoming,enemyY,124.1f};
                from={to.x+49.5f,enemyY,to.z-86.87f};
            }
            if(line){
                const float side=mode==Wide?62.f:0.f;
                from={178.f+incoming,side,124};to={48.f+(mode==Far?65.f:25.5f)+incoming,side,124};
            }
            if(mode==Slide){from={48.f,enemyY,158};to={48.f,enemyY,110};}
            if(k && (!line || (t<=-32.f && t>=-65.f)) && !(mode==Stale && t>-76.f)){
                queryAttack(reg[0],7,uptime,adultAttackOwner(reg[0],comps[0]));
                adultIntercept(reg[0],7,uptime);
            }
        }
        if(mode==Frozen)g_freezeNow=1;
        if(mode==NoHero)ph[0].st=0;
        if(mode==Expired)uptime+=70;
        if(mode==Early){icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;}
        if(mode==Red)native.unblockable=native.unparryable=true;
        if(mode==NoParry)native.eligibility=-1;
        if(mode==Previous)begin(0,1);
        if(blue){native.eligibility=1;native.unblockable=true;}
        if(mode==BlueLate)uptime+=17;
        if(mode==BlueTooEarly){icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;}
        if(mode==BlueNoParry)native.unparryable=true;
        return ask();
    };
    for(int hz:{20,24,30,36,45,55,60,63,67,72,80,90,100,120,144,165,240}){
        for(float sign:{-1.f,1.f}){
            for(int i=Grip;i<=Previous;++i){
                const auto mode=Mode(i);const int got=play(hz,mode,sign);
                if(mode==Grip || mode==Delayed || mode==Through || mode==Oblique || mode==FirstStep || mode==BlueGrip){
                    if(got!=10)std::fprintf(stderr,"Miss %d Hz mode %d side %.0f, candidate %d. ",hz,i,sign,got);
                    check(got==10,"active finite incoming parry");
                }
                else if(mode>=BlueHeld && mode<=BlueNoParry)check(!got,"no ordinary block or speculative blue parry");
                else {
                    if(got>=10)std::fprintf(stderr,"False parry %d Hz mode %d side %.0f. ",hz,i,sign);
                    check(got<10,"miss or unrelated motion cannot parry");
                }
            }
        }
    }
    if(prior==errors)std::printf("PASS %d run-in grip and cross-body checks.\n",checks-before);
}

// General, fourth cut, 1:28.812. The log records 11 degrees, 6.8 cm and a
// driving grip and tip. Position histories are synthetic. Use the same
// angles and gaps in both directions so proximity alone can never pass.
enum class Beat { Clean, Held, Sliding, Lean, Weak, Side, Outbound, Fixed, Unverified,
                  First, Interrupted, Dead, Late, Red, Blue, Unsupported, Declined, Retreat, Receding,
                  TooEarly, Stale, NoView, NoRole, PerfectOnly, Classic, Lesson, Rest, Release, Repeat,
                  Transverse, NoRoom, NoViewAfter, OtherTarget, OtherActor, BlockChoice, Changed,
                  RejectedAfter, RedAfter, Proxy, UnknownGrip, NewGrade, Dropped, Delayed, Declines };
static int blow(int hz,Beat take,float degrees=11.f,float gap=6.8f,int stage=2){
    reset(stage);
    Clip clip{};
    clip.rate=hz;clip.center=uptime+422;clip.missingRoom=take==Beat::NoRoom;
    clip.path=take==Beat::Held?Stop:take==Beat::Sliding?Skim:take==Beat::Lean?Body:
              take==Beat::Weak?Slow:take==Beat::Side?Side:take==Beat::Late?Late:Down;
    const float radians=degrees*.01745329252f;
    const float dx=46*sinf(radians),dy=46*cosf(radians);
    const float side=take==Beat::Side?136.f:0.f;
    const float speed=take==Beat::Outbound?-.08f:take==Beat::Fixed?0:.08f;
    const u64 key=0x5aaff71d1cecac26ull;
    for(int k=-int(hz*.39f);k<=0;++k){
        const auto ns=llround(k*1.e9/hz);
        const float ms=-float(ns)*1.e-6f;
        const float x=48.f+speed*ms;
        const float z=take==Beat::Receding?123.f+gap:123.f-gap+
                      (take==Beat::Retreat?.45f*fminf(ms,170.f):0.f);
        from={x+dx,side-dy,z};
        to={x-dx,side+dy,z};
        clip.sample(ns,false);
        if(k && take!=Beat::First){
            queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));
            adultIntercept(reg[0],key,uptime);
        }
    }
    if(take==Beat::Interrupted)++*(u32*)(comps[0]+0x650);
    if(take==Beat::TooEarly){icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;}
    if(take==Beat::Stale)uptime+=17;
    if(take==Beat::NoView)vrin::headYawNow=140;
    if(take==Beat::NoRole)native.eligibility=-1;
    if(take==Beat::PerfectOnly)native.support=1u<<11;
    if(take==Beat::Classic)combat_style::useClassic=true;
    if(take==Beat::Lesson)fp::rigKind=634;
    if(take==Beat::Dead)ph[0].st=0;
    if(take==Beat::Unverified)rolePending=true;
    if(take==Beat::Red){native.unparryable=true;native.unblockable=true;}
    if(take==Beat::Blue)native.eligibility=1;
    if(take==Beat::Unsupported)native.support=1u<<9;
    if(take==Beat::Declined)native.choice=4;
    const int code=ask(0,key);
    rolePending=false;combat_style::useClassic=false;fp::rigKind=655;
    const auto w=adultIntercept(reg[0],key,uptime);
    if(take==Beat::Clean){
        check(w.glanced && !w.crossed && !w.held,"a shallow redirect never creates a stationary guard");
        check(fabsf(w.gapCm-gap)<.1f,"general's measured clearance reproduced");
        check(!proof(0,key).impact,"redirect is a proposal, never an invented reaction");
        if(code==10){
            check(ask(0,key)==10,"a repeated native query keeps the same ordinary answer");
            // Same contact first, opening to the reported 47.6 and 84.2 cm.
            // Early repeated queries are offers, never counter evidence.
            for(int age:{15,31,62,93,140}){
                while(uptime<clip.center+age){
                    const auto ms=std::min<u64>(uptime-clip.center+std::max(1,1000/hz),age);
                    clip.zOffset=-fminf(38.f,ms*1.15f);
                    from.z=to.z=123.f+clip.zOffset+(age==15?47.6f:84.2f);
                    clip.sample(ms*1000000,false);
                }
                expect(10,"the verified redirect survives separated steel",0,key);
                check(!proof(0,key).impact && !confirmedPlainAt(reg[0],uptime) &&
                      !confirmedPerfect(reg[0],uptime) && !perfectGuardAllowed(reg[0],uptime) &&
                      perfectDamageMultiplier(reg[0],uptime)==1.f,"redirect is never a counter before a receipt");
            }
            nativeDefenseEvidence(reg[0],10,uptime,"offline");
            check(proof(0,key).plain && !proof(0,key).perfect,"only a native receipt commits the redirect");
            begin();expect(0,"a new attack cannot borrow a redirect",0,key+1);
        }
    }
    if(take>=Beat::Rest && take!=Beat::NoRoom){
        const auto next=[&](int age,float gap){
            while(uptime<clip.center+age){
                const auto ms=std::min<u64>(uptime-clip.center+std::max(1,1000/hz),age);
                from.z=to.z=123.f-gap;
                clip.sample(ms*1000000,false);
            }
        };
        next(take==Beat::Delayed?82:16,take==Beat::Rest?6.8f:47.6f);
        if(take==Beat::OtherTarget){vrin::headYawNow=34;g_lastSwingAt=uptime;ph[0].strikeAt=uptime-15;}
        if(take==Beat::NoViewAfter)vrin::headYawNow=141;
        if(take==Beat::RedAfter)native.unparryable=native.unblockable=true;
        if(take==Beat::Changed)++ph[0].blowStart;
        if(take==Beat::RejectedAfter)native.eligibility=-1;
        if(take==Beat::BlockChoice)native.support=1u<<9;
        if(take==Beat::Proxy)weaponKnown=false;
        if(take==Beat::UnknownGrip)rolePending=true;
        if(take==Beat::NewGrade)native.support=1u<<11;
        if(take==Beat::Declines)native.choice=4;
        if(take==Beat::Dropped){++g_renderEpoch;next(31,47.6f);}
        const bool accepted=take==Beat::Repeat || take==Beat::Transverse ||
                            take==Beat::Release || take==Beat::Declines;
        if(take==Beat::OtherActor)check(ask(1,key)<10,"another actor cannot borrow a parry");
        else expect(accepted?10:0,"the offered answer must be for this active blow only",0,key);
        check(!proof(0,key).impact,"a repeated native poll supplies no receipt");
        if(take==Beat::Changed)--ph[0].blowStart;
        native={};rolePending=false;weaponKnown=true;vrin::headYawNow=0;g_lastSwingAt=0;
        if(take==Beat::Transverse || take==Beat::Repeat || take==Beat::Rest){
            if(take==Beat::Transverse){from.x=112;to.x=20;from.y=to.y=0;}
            next(80,take==Beat::Transverse?0:6.8f);
            expect(take==Beat::Transverse?9:0,"a second stationary contact cannot use a prior parry",0,key);
        }
        if(take!=Beat::OtherActor && take!=Beat::Transverse){
            next(130,45.f);
            expect(take==Beat::Release?10:0,"only an uninterrupted owner retains the first redirect",0,key);
        }
    }
    if(take==Beat::Declined)
        check(!ctRec(reg[0]) && !proof(0,key).impact,"native refusal grants no parry");
    return code;
}
// The 12.2 cm / 42.1 degree second contact in the 5aaff71d1cecac23-25
// sequence earned a broad guard with an active grip. The log doesn't store
// world trajectories. Compare synthetic opposing approaches and near-identical
// negative controls at that separation, through native outcomes and receipts.
static void advancingWeapon(){
    const int prior=errors,before=checks;
    enum Mode { Moving, Held, Early, Weak, Stale, Away, First, Retreat, Fixed, Lean,
                BadOwner, TooWide, Dead, Repeated, Refused, NoRoom, Ineligible, Red, LateTimer, Blue };
    const auto play=[](int hz,Mode mode,float phase,int sign){
        reset(1);
        const u64 key=0x5aaff71d1cecac24ull;
        Clip clip{};
        clip.rate=hz;clip.center=uptime+440;
        clip.path=mode==Held?Stop:mode==Weak?Slow:mode==Lean?Body:Late;
        clip.missingRoom=mode==NoRoom;
        clip.sweep=sign*(mode==Away?-.45f:.45f);
        clip.zOffset=sign>0?52.f:-57.f;
        const float rad=42.1f*.01745329252f;
        const float dx=46*sinf(rad),dy=46*cosf(rad);
        const float gap=mode==TooWide?18.f:12.2f;
        for(int k=-int(hz*.35f);k<=0;++k){
            const auto ns=k?llround((k+phase)*1.e9/hz):0ll;
            const float t=fminf(-float(ns)*1.e-6f,90.f);
            const float x=48+(mode==Fixed?0.f:.40f*t);
            const float z=123+clip.zOffset-sign*(gap+t*(mode==Fixed?0.f:mode==Retreat?-.48f:.48f));
            from={x+dx,-dy,z};to={x-dx,dy,z};
            clip.sample(ns,false);
            if(k && mode!=First){
                queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));
                adultIntercept(reg[0],key,uptime);
            }
        }
        if(mode==Early){icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;}
        if(mode==Stale)uptime+=17;
        if(mode==LateTimer)icpt::trk={};
        if(mode==BadOwner)++*(u32*)(comps[0]+0x650);
        if(mode==Dead)ph[0].st=0;
        if(mode==Refused)native.choice=4;
        if(mode==Red)native.unblockable=native.unparryable=true;
        if(mode==Ineligible)native.eligibility=-1;
        if(mode==Blue)native.eligibility=1;
        const auto code=ask(0,key);
        if(mode==Moving){
            auto w=adultIntercept(reg[0],key,uptime);
            check(w.crossed && w.held && !w.measured && !w.directMargin() &&
                  fabsf(w.gapCm-gap)<.1f,"central broad guard recreated without widening direct contact");
            check(!proof(0,key).impact,"new answer is a proposal only");
            nativeDefenseEvidence(reg[0],10,uptime,"offline");
            const auto receipt=proof(0,key);
            check(receipt.impact==uptime && receipt.plain && !receipt.perfect,"ordinary parry only after the matched receipt");
            expect(10,"after a native parry the same contact cannot become perfect",0,key);
        }
        if(mode==Repeated)check(ask(0,key)==code,"a repeated query keeps its grade");
        if(mode==Refused)check(!proof(0,key).impact,"a declined ordinary proposal grants no parry");
        return code;
    };
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240})
        for(int sign:{-1,1})for(float f:{0.f,.25f,.5f,.75f})
            for(int m=Moving;m<=Blue;++m){
                const auto mode=Mode(m);const int code=play(hz,mode,f,sign);
                const bool active=mode==Moving || mode==Repeated || mode==Refused || mode==LateTimer;
                const bool ok=active?code==10:mode==Ineligible || mode==Red || mode==Blue?code==0:code==9;
                if(!ok && errors<prior+8)std::fprintf(stderr,"advance %d Hz side %+d phase %.2f mode %d answer %d. ",hz,sign,f,m,code);
                check(ok,"timed, inward blade approach only");
            }
    if(prior==errors)std::printf("PASS %d paired weapon approach checks at 16 rates and four phases.\n",checks-before);
}

static void generalRedirect(){
    const int prior=errors,before=checks;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        for(int stage:{1,2}){
            for(Beat action:{Beat::Clean,Beat::Late,Beat::Blue,Beat::Declined}){
                const int result=blow(hz,action,11,6.8f,stage);
                if(result!=10)std::fprintf(stderr,"At %d Hz, stage %d beat %d, expected 10 got %d. ",hz,stage,int(action),result);
                check(result==10,"a timed moving intercept of incoming steel can earn ordinary only");
            }
            for(Beat action:{Beat::Held,Beat::Sliding,Beat::Lean,Beat::Weak,Beat::Side,Beat::Outbound,Beat::Fixed,
                             Beat::Unverified,Beat::First,Beat::Interrupted,Beat::Dead,Beat::Red,Beat::Unsupported,Beat::Retreat,
                             Beat::TooEarly,Beat::Stale,Beat::NoView,Beat::NoRole,Beat::PerfectOnly}){
                const int result=blow(hz,action,11,6.8f,stage);
                if(result!=0)std::fprintf(stderr,"At %d Hz, stage %d beat %d, expected 0 got %d. ",hz,stage,int(action),result);
                check(!result,"a slide, miss or ineligible query must not become a parry");
            }
            for(int i=int(Beat::Rest);i<=int(Beat::Declines);++i){
                const auto action=Beat(i);const int before=errors;
                check(blow(hz,action,11,6.8f,stage)==(action==Beat::NoRoom?0:10),
                      "only a matching room and relative grip can arm delivery");
                if(errors!=before)std::fprintf(stderr,"at %d Hz, stage %d, post mode %d\n",hz,stage,i-int(Beat::Rest));
            }
            if(hz>=80)check(!blow(hz,Beat::Receding,11,6.8f,stage),"withdrawal from near contact is not an intercept");
            check(!blow(hz,Beat::Late,3,6.8f,stage),"nearly parallel blades slide");
            check(blow(hz,Beat::Classic,11,6.8f,stage)!=10,"Classic retains independent timing");
            check(blow(hz,Beat::Lesson,11,6.8f,stage)!=10,"training retains independent timing");
            check(!blow(hz,Beat::Late,11,11,stage),"broad margin is not an earned redirect");
        }
    }
    if(prior==errors)std::printf("PASS %d general moving-contact and native-callback checks at 16 rates.\n",checks-before);
}

// E004.2, 2:09. Two native 11s at 10.6 and 4 cm. The next sample
// resets the weighted hilt, and the game asks again before resolving
// this same blow. Logged gaps and timing with synthetic trajectories.
enum class Transfer { Exact, Ordinary, NoMotion, OrdinaryOnly, Lost, NewTurn,
                      Zone, MissingTick, BigJump, Foreign, Instance, Scene, Generation,
                      Origin, NewAttack, End, Different, NoWeapon, Body, Refused,
                      Red, Unsupported, BlockOnly, Rejected, Expired, NewGrade, Hold, MissedRoom, ExpiredEarly, NewMove, Wrong,
                      BlockReceipt, PlainReceipt, Replaced, Revoked, Reentered, NoLongerTracked };
static void bomber(int hz,Transfer mode){
    const u64 key=0x106e482002d3befcull;
    reset(1);
    Clip c{};c.zOffset=35.f;c.rate=hz;c.missingRoom=mode==Transfer::MissedRoom;c.path=mode==Transfer::NoMotion?Stop:mode==Transfer::Ordinary?Down:Late;
    c.center=uptime+422;
    for(int k=-int(hz*.38f);k<0;++k){
        const int64_t ns=llround(k*1.e9/hz);
        if(ns>=-16000000)break;
        c.sample(ns,false);
        queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));
    }
    if(mode==Transfer::OrdinaryOnly)native.support&=~(1u<<11);
    if(mode==Transfer::NoWeapon)weaponKnown=false;
    if(mode==Transfer::Rejected)native.choice=4;
    from.z=to.z=154.6f;
    c.sample(-16000000,false);
    const int initial=ask(0,key);
    const auto clearance=adultIntercept(reg[0],key,uptime);
    if(mode==Transfer::Exact)
        check(initial==11 && clearance.directMargin() && fabsf(clearance.gapCm-10.6f)<.1f,
              "first native query accepted an actual near-steel perfect motion");
    from.z=to.z=mode==Transfer::Body?135.f:154.f;
    from.x=110;to.x=18;
    c.sample(0,false);
    const int grade=ask(0,key);
    check(!proof(0,key).impact,"game proposal only before receipt");
    if(mode==Transfer::NoMotion)check(grade==9,"motionless grip may only guard");
    else if(mode!=Transfer::NoWeapon && mode!=Transfer::Body)
        check(grade==(mode==Transfer::OrdinaryOnly || mode==Transfer::Ordinary?10:11),
              "measured parry before hilt reset");
    if(mode==Transfer::Exact){
        const auto w=adultIntercept(reg[0],key,uptime);
        check(w.held && w.measured && w.crossed && fabsf(w.gapCm-4)<.1f,
              "second game poll sees precise steel crossing");
    }
    native.choice=-1;
    const auto perfectAt=ppFirst.load();
    if(mode==Transfer::NewMove)++ph[0].blowStart;
    if(mode==Transfer::Wrong){g_lastSwingAt=uptime;vrin::headYawNow=34;}
    if(mode==Transfer::Revoked)native.choice=4;
    if(mode==Transfer::Replaced)rolePending=true;
    if(mode==Transfer::NoLongerTracked)weaponKnown=false;
    if(mode==Transfer::NewTurn)++vrin::turnSeq;
    if(mode==Transfer::MissingTick)++g_simTicks;
    if(mode==Transfer::Zone)++ctx.theaterRecenter;
    if(mode==Transfer::Origin)++g_consumedLocalOrigin;
    if(mode==Transfer::NewAttack)begin(0,1);
    if(mode==Transfer::Instance)++*(u32*)(comps[0]+0x650);
    if(mode==Transfer::Scene)++g_renderEpoch;
    if(mode==Transfer::Generation)++regGen[0];
    if(mode==Transfer::Lost)publishAdultBlade({},nullptr,nullptr,0);
    if(mode==Transfer::End)ph[0].st=0;
    if(mode==Transfer::Refused)native.eligibility=-1;
    if(mode==Transfer::Unsupported)native.support=0;
    if(mode==Transfer::BlockOnly)native.support=1u<<9;
    if(mode==Transfer::Red)native.unparryable=native.unblockable=true;
    if(mode==Transfer::NewGrade)native.support&=~(1u<<11);
    from.z=to.z=174.5f;
    if(mode==Transfer::ExpiredEarly)uptime+=52;
    if(mode==Transfer::Hold){
        from.z=to.z=112;frame(112);
        expect(9,"a newly held blade cannot re-arm the initial intercept",0,key);
        return;
    }
    frame(mode==Transfer::BigJump?50:112);
    const int follow=ask(mode==Transfer::Foreign?1:0,mode==Transfer::Different?key+1:key);
    rolePending=false;weaponKnown=true;vrin::headYawNow=0;g_lastSwingAt=0;
    if(mode==Transfer::Revoked){
        check(follow==11,"the original candidate was proposed");
        native.choice=-1;frame(112);expect(0,"native refusal closes delivery",0,key);
        return;
    }
    if(mode==Transfer::Reentered){
        check(follow==11,"initial delivery");
        frame(112);from.z=to.z=112;expect(9,"contact again is a held block",0,key);
        frame(112);from.z=to.z=199;expect(0,"fresh guard consumes previous handoff",0,key);
        return;
    }
    if(mode==Transfer::BlockReceipt || mode==Transfer::PlainReceipt ||
       mode==Transfer::Exact || mode==Transfer::Ordinary || mode==Transfer::OrdinaryOnly ||
       mode==Transfer::NewGrade || mode==Transfer::Expired){
        const int expected=mode==Transfer::NewGrade?10:grade;
        check(follow==expected,"an earned parry survives the next hilt-only reset at +16 ms");
        for(int dt:{31,78,140,219}){
            if(mode==Transfer::NewGrade)native.support|=1u<<11;
            while(uptime<c.center+dt){
                const auto ms=std::min<u64>(uptime-c.center+std::max(1,1000/hz),dt);
                uptime=c.center+ms-16;frame(dt==78?65.6f:112);
                from.z=to.z=dt==31?198.f:dt==78?206.9f:dt==140?185.f:138.2f;
            }
            check(ask(0,key)==expected,"native grade survives separated steel through delivery");
            check(!proof(0,key).impact && !confirmedPerfect(reg[0],uptime) &&
                  !perfectGuardAllowed(reg[0],uptime) && perfectDamageMultiplier(reg[0],uptime)==1.f &&
                  !confirmedPlainAt(reg[0],uptime),"delivery alone grants no counter");
            if(expected==11){
                check(ppFirst.load()==perfectAt && ppAt.load()==perfectAt && perfectAt==c.center-16,
                      "the first accepted 11 owns the counter clock throughout retries");
            }
        }
        if(mode==Transfer::Expired){
            uptime=perfectAt+241-16;frame(112);
            expect(0,"earlier answers cannot refresh delivery",0,key);
        }else{
            const int receipt=mode==Transfer::BlockReceipt?9:mode==Transfer::PlainReceipt?10:expected;
            nativeDefenseEvidence(reg[0],receipt,uptime,"offline");
            const auto p=proof(0,key);
            check(confirmedPerfect(reg[0],uptime)==(receipt==11) && perfectGuardAllowed(reg[0],uptime)==(receipt==11) &&
                  perfectDamageMultiplier(reg[0],uptime)==(receipt==11?ppMult:1.f),
                  "only a committed perfect reaction can earn a perfect counter");
            check(p.impact==uptime && p.perfect==(receipt==11) && bool(p.plain)==(receipt==10),
                  "only the actual receipt grants the counter");
        }
    }else check(!follow,"unverified, declined, ineligible or discontinuous motion cannot borrow delivery");
}
static void bomberHandoff(){
    const int before=checks,prior=errors;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        for(int i=0;i<=int(Transfer::NoLongerTracked);++i){
            const int saved=errors;
            bomber(hz,Transfer(i));
            if(errors!=saved)std::fprintf(stderr,"at %d Hz, transfer %d\n",hz,i);
        }
    }
    qpcOffset=-25000;
    if(prior==errors)std::printf("PASS %d separated-steel delivery checks at 16 rates.\n",checks-before);
}
} // parry_replay

static void runAdultParryCases(){
    const int prior=errors,before=checks;
    check(icpt::selfTest(),"existing lead, stroke restart and combo controls");
    for(int hz:{20,22,23,24,25,27,29,30,32,36,37,40,41,42,45,48,50,55,59,60,67,71,72,75,80,85,89,90,95,96,100,110,117,120,128,130,144,150,165,180,195,200,216,220,240})parry_replay::gestures(hz);
    parry_replay::boundaries();
    parry_replay::nativeSequence();
    parry_replay::matchedTiming();
    parry_replay::stoppedGuards();
    parry_replay::testDeparting();
    parry_replay::shortInterceptions();
    parry_replay::settledGuards();
    parry_replay::lateArrivalCases();
    parry_replay::generalRedirect();
    parry_replay::advancingWeapon();
    parry_replay::bomberHandoff();
    parry_replay::runningInterceptions();
    if(prior==errors)std::printf("PASS %d direct parry checks from 20 to 240 Hz with relative tracking, live steel, transverse movement and settling.\n",checks-before);
}
