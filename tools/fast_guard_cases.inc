// A fast hand on uneven controller samples, through the production publish ->
// Contact -> Outcomes -> vrWant path. The .289 headset run ticked at 48 Hz on a
// 72 Hz headset, so controller samples were 13.9 and 27.8 ms apart. The logged
// controller itself moved 41 to 56 cm in the long ones. Trajectories here are
// synthetic. They use those rates and speeds, not a recording of that run.
namespace fast_guard {
enum Kind { Parry, Blue, Red, BodySnap, Recenter, StickTurn, Leap, Lost, MissedTick, OtherEye,
            Beside, OffView, Parallel, OtherSwing, TooFast, Dodge, EnemyJump, Kinds };
static const char *label(int kind){
    static const char *names[]={"parry","blue parry","red","body snap","recenter","stick turn","teleport",
        "lost tracking","missed tick","second eye","beside","off view","parallel","new swing","beyond a hand",
        "dodge","enemy jump"};
    return names[kind];
}
static unsigned fastSteps=0,positives=0,stopped=0,landed=0;

struct Take {
    float period,interval,phase;
    u64 center;
    // Newest controller sample available at this game tick, in ms from the
    // moment the blade meets the incoming weapon.
    float sampleAt(float ms)const{return floorf((ms+phase)/period+.0005f)*period-phase;}
    void publish(float ms,float height,float handHeight,float side,bool publishPose=true){
        uptime=center+llround(ms);
        const float t=sampleAt(ms);
        const u64 tick=++g_simTicks;
        if(!publishPose)return;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
            int64_t(center+7000)*1000000+llround(t*1.e6),g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const float y=side-38.f;
        const float datum[]={48,y,height},back[]={0,-1,0},end[]={48,y+76,height};
        const float head[]={0,1.60f,0},grip[]={.48f,handHeight*.01f,.38f},q[]={0,0,0,1};
        const u64 chain=publishAdultBlade(stamp,datum,back,0);
        publishAdultParryMotion(stamp,atk::relativeGrip(grip,head),atk::relativeTip(grip,q,head,85),chain,grip);
        if(qpcMs()-xtAt>=8){
            auto &p=xt[xtW];p.ms=xtAt=qpcMs();
            for(int i=0;i<3;++i)p.hp[i]=p.p[i]=grip[i];
            p.p[2]-=.85f;xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        outcomeZoneStep(datum,end);
    }
};

// Height above the incoming steel. Still, one stroke through it, still again.
static float stroke(float t,float speed){return fmaxf(-55.f,fminf(75.f,-speed*t));}
static adult_intercept::Witness steelNow(u64 key){return adultIntercept(reg[0],key,uptime);}

// role: the enemy's grip as published by the game. up: -1 strikes from below.
// chained: a second blow of the same enemy straight after a parried first one.
static void sweep(float hz,float tickHz,float speed,float phase,int polls,int kind,
                  int role=0,int up=1,bool chained=false){
    reset();
    extraRole=role;
    u64 key=7;
    Take take{1000.f/hz,1000.f/tickHz,phase,uptime+420};
    if(chained){
        const int start=-int(ceilf(400.f/take.interval));
        int first=0;
        for(int k=start;k*take.interval<=52.f;++k){
            const float ms=k*take.interval,h=123+up*stroke(take.sampleAt(ms),.5f);
            take.publish(ms,h,h,0);
            const int code=ask(0,key);first=code>first?code:first;
        }
        check(first>=10,"the first blow is parried at an ordinary speed");
        take.center+=420+u64(ceilf(52.f));
        begin();++key;
    }
    if(kind==Blue)native.eligibility=1;
    if(kind==Red)native.unblockable=native.unparryable=true;
    if(kind==OffView)vrin::headYawNow=60;
    if(kind==Parallel){from={48,60,123};to={48,-32,123};}
    if(kind==TooFast)speed=3.4f;
    int crossing=-1,early=0,late=0,last=0;float step=0,before=75,longest=0;bool swept=false;
    const int start=-int(ceilf((chained?380.f:400.f)/take.interval));
    for(int k=start;k*take.interval<=48.f;++k){
        const float ms=k*take.interval,t=take.sampleAt(ms);
        const bool through=t>0 && crossing<0;
        float height=stroke(t,speed);
        if(kind==Leap)height=t>0?-55.f:75.f;
        if(t<=0 || through)longest=fmaxf(longest,before-height);
        if(through)step=before-height;
        const bool lastBefore=t<=0 && take.sampleAt((k+1)*take.interval)>0;
        if(kind==Lost && lastBefore){uptime=take.center+llround(ms);publishAdultBlade({},nullptr,nullptr,0);++g_simTicks;continue;}
        // Two unpublished ticks: a hand seen on neither side of the gap.
        if(kind==MissedTick && lastBefore){take.publish(ms,0,0,0,false);continue;}
        if(kind==Recenter && through)++g_consumedLocalOrigin;
        if(kind==StickTurn && through)++vrin::turnSeq;
        if(kind==OtherSwing && through)begin();
        // The other eye's view of a tick never supplies a hand sample.
        if(kind==OtherEye && through)g_zPhase=1;
        if(kind==Dodge && through)heroAt[1]=30;
        if(kind==EnemyJump && through)positions[0][1]=95;
        // A snap of Jin's body moves the world sword, never the controller.
        const float seen=123+up*height;
        take.publish(ms,seen,kind==BodySnap?198.f:seen,(kind==Beside?80.f:0.f)+heroAt[1]);
        before=height;
        if(!through && (k-start)%polls)continue;
        const int code=ask(0,key);
        if(t<=0){early=code>early?code:early;continue;}
        if(through){
            crossing=code;
            // Steel that ended this sample out of reach was only crossed if
            // the pair of samples was joined.
            const auto w=steelNow(key);
            swept=w.crossed && w.gapCm>23.f;
        }else late=code>late?code:late;
        last=code;
    }
    const bool wanted=kind<=Blue;
    if(wanted){++positives;fastSteps+=longest>40.f;}
    // A chain broken at one sample can also cost the next one its motion.
    // The game may already have accepted the last pose before the crossing.
    // The attack-line estimate may still grade a real, continuous stroke in the
    // last kinds. There the pair of samples itself must stay unjoined.
    const bool sweepOnly=kind>=Parallel;
    const bool got=wanted?crossing>=10 || early>=10:sweepOnly?swept && step>40.f:crossing>=10 || late>=10;
    if(got!=wanted || (wanted && last<10))
        std::fprintf(stderr,"Fast %s %.0f Hz tick %.0f speed %.0f m/s phase %.1f polls %d role %d up %d chained %d step %.1f longest %.1f cm: early %d crossing %d later %d last %d swept %d. ",
            label(kind),hz,tickHz,speed*10,phase,polls,role,up,int(chained),step,longest,early,crossing,late,last,int(swept));
    check(got==wanted,wanted?"a fast intercept between controller samples is a parry":
        "a break or a miss cannot borrow the fast sweep");
    if(wanted)check(last>=10,"the accepted fast parry lasts to the blow 47 ms later");
    check(!proof(0,key).impact,"a fast proposal is not a native receipt");
    if(kind==Parry && last>=10){
        // The game can still send this blow's damage record. Counted only:
        // that handoff belongs to HitProc and has its own tests.
        alignas(8) u8 r[0x120]{};
        *(u8**)(r+0x48)=hero;*(u8**)(r+0x58)=reg[0];
        *(u64*)(r+0x80)=u64(positives)+(1ull<<40);*(float*)(r+0x98)=120;*(float*)(r+0xe0)=109.f;
        bladeHistAt=qpcMs();hybKind=0;
        ++(parryTry(r)?stopped:landed);hybKind=0;
    }
    positions[0][1]=0;heroAt[1]=0;g_zPhase=0;extraRole=0;
}

// Pull a settled guard off the weapon as fast as the parries above. The blade
// starts in contact, or as a wide guard just beside it. Leaving is no intercept.
static void withdraw(float hz,float speed,float phase,int direction,float offset,int role=0){
    reset();
    extraRole=role;
    Take take{1000.f/hz,1000.f/48.f,phase,uptime+420};
    int best=0,held=0;float first=0;
    for(int k=-20;k*take.interval<=52.f;++k){
        const float ms=k*take.interval,t=take.sampleAt(ms);
        const float height=123+direction*(offset+speed*fminf(50.f,fmaxf(0.f,t)));
        if(t>0 && !first)first=speed*t;
        take.publish(ms,height,height,0);
        const int code=ask();
        if(t<=0)held=code;
        else best=code>best?code:best;
    }
    extraRole=0;
    // .289 already answers some shorter steps away from the wide guard with an
    // ordinary parry. Joining a longer step must not add to those.
    if(offset>0 && first<=40.f){check(held==9,"a wide guard blocks before it leaves");return;}
    if(held!=9 || best>=10)std::fprintf(stderr,"Withdraw %.0f Hz speed %.0f phase %.1f direction %d offset %.0f role %d: held %d best %d. ",
        hz,speed*10,phase,direction,offset,role,held,best);
    check(held==9 && best<10,"pulling a held guard away is not a parry");
}
}

static void runFastGuardCases(){
    using namespace fast_guard;
    const int before=checks,prior=errors;
    for(float hz:{60.f,72.f,80.f,90.f,120.f,144.f})for(float speed:{1.7f,2.f})
    for(int n=0;n<8;++n){
        const float phase=n*1000.f/hz/8;
        for(int kind=Parry;kind<Kinds;++kind)sweep(hz,48.f,speed,phase,1,kind);
        for(int direction:{-1,1})for(float offset:{0.f,14.f})withdraw(hz,speed,phase,direction,offset);
        // Rig, single sword, pole and mounted main sword, from above and below.
        for(int role:{1,2,3})for(int up:{1,-1}){
            for(int kind:{Parry,Blue,Red,Leap,Lost})sweep(hz,48.f,speed,phase,1,kind,role,up);
            withdraw(hz,speed,phase,up,14.f,role);
        }
        for(int kind:{Parry,Blue,Red,Lost})sweep(hz,48.f,speed,phase,1,kind,0,1,true);
    }
    // One poll in two is dropped. Only one of those two steps is a long one.
    for(int n=0;n<8;++n)for(int kind=Parry;kind<Kinds;++kind)
        sweep(72.f,48.f,1.7f,n*1000.f/72/8,2,kind);
    check(fastSteps>0,"positive cases include steps beyond the old 40 cm limit");
    std::printf("Fast hand: %u damage records after an accepted parry stopped in HitProc, %u left to the game's own answer\n",stopped,landed);
    if(errors==prior)std::printf("PASS %d fast hand checks, %u of %u intercepts with a step beyond 40 cm in one sample\n",checks-before,fastSteps,positives);
    else std::fprintf(stderr,"%d fast hand failures in %d checks, %u of %u intercepts beyond 40 cm\n",errors-prior,checks-before,fastSteps,positives);
}
