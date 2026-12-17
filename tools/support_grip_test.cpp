#include "../mod/src/support_grip.h"
#include <cstdio>
#include "../mod/src/support_pose.h"
#include <cstdlib>
#include <limits>
#include <initializer_list>

using namespace support_grip;
static void check(bool result) { if(!result) std::abort(); }
static void testIntent() {
    // Synthesized controller packets in metres. A separate receipt supplies
    // the defense time on the same millisecond clock as the grip release.
    for(int hz=20;hz<=240;hz++)for(int side:{-1,1})for(int scene=0;scene<26;++scene){
        PullIntent motion;
        Grace grip;
        bool ended=false;
        uint64_t first=0,swing=0,defense=0,touch=0;
        const bool want=scene==0 || scene==1 || scene==9 || scene==19 || scene==20 || scene==24;
        for(int i=0;i<=hz;++i){
            const int ms=i*1000/hz;
            const uint64_t now=4000+ms;
            int64_t id=1000000000LL+ms*1000000LL;
            float head[]={float(ms)*.002f,1.65f,float(ms)*.001f};
            float left[]={head[0]+side*.14f,1.2f,head[2]-.4f};
            float right[]={head[0],1.2f,head[2]-.4f};
            const float pull=.34f*std::fmin(1.f,ms*.005f);
            if(scene==0)left[0]+=side*pull;
            if(scene==1)left[1]+=pull*1.3f;
            if(scene==2)right[0]-=side*pull;
            if(scene==3)left[0]+=side*(ms>=100?.55f:0.f);
            if(scene==4||scene==5||scene==6||scene==10)left[0]+=side*pull;
            if(scene==7){left[0]+=side*.55f*pull;right[0]-=side*.45f*pull;}
            if(scene==8){left[0]+=side*pull;right[0]+=side*pull;}
            if(scene==9){
                right[0]-=side*pull;
                if(ms>500)left[0]+=side*.12f*std::fmin(1.f,(ms-500)*.005f);
            }
            if(scene>=11 && scene<=15) {
                left[0]+=side*pull;
                if(ms>=250){
                    if(scene==11 && ms<400) { id=motion.sample; defense=now; }
                    if(scene==12 && ms<500) id=motion.sample;
                    if(scene==13 && ms<400) id-=400000000LL;
                }
            }
            if(scene==16) { left[0]+=side*.60f*pull;right[0]-=side*.40f*pull; }
            if(scene==17) { right[0]-=side*pull;left[0]+=side*(ms>500?.10f:0.f); }
            if(scene==18){
                left[0]+=side*.26f*std::fmin(1.f,ms*.005f);
                if(ms>450)right[0]-=side*.08f*std::fmin(1.f,(ms-450)*.005f);
            }
            if(ms>=250 && ms<300){
                if(scene==4)swing=now;
                if(scene==5)defense=now;
                if(scene==6)touch=now;
            }
            if(scene==19)left[0]+=side*.32f*std::fmin(1.f,ms*.0125f);
            if(scene==20)left[0]+=side*.32f*std::fmin(1.f,ms*(1.f/800.f));
            if(scene==21 || scene==22){
                // Physical left stays put, the head moves. Even when the
                // right tracks the head, keep a common LOCAL-space anchor.
                left[0]=side*.14f; right[0]=scene==22?-side*pull:0.f;
                head[0]=-side*(scene==22 ? pull : .5f*pull);
                head[2]=0.f; left[2]=right[2]=-.4f;
            }
            if(scene>=23) {
                if(ms>=100 && ms<150) swing=now;
                const float extension=.32f*std::fmin(1.f,ms*.005f)+.28f*std::fmax(0.f,std::fmin(1.f,(ms-200)/420.f));
                left[0]+=side*extension;
                if(scene==24 && ms>750)left[0]+=side*.14f*std::fmin(1.f,(ms-750)*.010f);
                if(scene==25 && ms<200)left[0]-=side*extension;
            }
            Sample s=read(true,21,1,left,21,right);
            auto why=adultReason(s,true,false,false,scene!=15||ms<250||ms>300,true,true,true);
            if(why==Reason::Pull&&!first)first=now;
            PairMotion p;p.capture(head,left,right,(scene==10 && ms>=250)?1u:0u,scene!=14||ms<250||ms>300);
            auto cause=motion.classify(why,p,s.separationCm,now,id,swing,defense,touch);
            auto d=grip.held(cause,now,300,swing,id);
            if(d.end!=Reason::None) {
                check(want && d.end==Reason::Pull && now>=first+110);
                if(scene==9)check(ms>650);
                else if(scene==24)check(ms>850);
                else check(now-first<110+(1000+hz-1)/hz);
                ended=true;break;
            }
        }
        check(ended==want);
    }
    for(const auto why:{Reason::Released,Reason::OtherItem,Reason::Stowed,Reason::Sheath,Reason::LeftPose,Reason::RightPose,Reason::Blade,Reason::Rail}) {
        PullIntent motion;
        PairMotion invalid;
        check(motion.classify(why,invalid,80.f,120,0,110,115,120)==why);
    }
    for(int speed:{8,12,15,18,22,30,40,50,60,70,80,90,100,140,175,220,250,300,350,400}) {
        for(int hz=20;hz<=240;hz++) {
            PullIntent intent; Grace grip;
            bool pass=false;
            for(int k=0;k<=hz*5;++k) {
                const int t=k*1000/hz;
                const int64_t id=1000000000LL+1000000LL*t;
                float head[]={1.f,1.8f,-2.f},left[]={1.f-.14f-std::fmin(.32f,.00001f*t*speed),1.5f,-2.f},right[]={1.f,1.5f,-2.f};
                const auto s=read(true,21,1,left,21,right);
                PairMotion p;p.capture(head,left,right,0,true);
                const auto cause=intent.classify(adultReason(s,true,false,false,true,true,true,true),p,s.separationCm,t+4000,id,0,0,0);
                const auto d=grip.held(cause,t+4000,300,0,id);
                if(d.end==Reason::Pull){pass=true;break;}
            }
            check(pass);
        }
    }
    std::puts("Support pull intent: 20-240 Hz, either side, deliberate pull, right motion, activity, prediction and recenter");
}

static void testPull() {
    testIntent();
    Sample input{true,true,true,1.f,45.f};
    auto adult=[&]{return adultReason(input,true,false,false,true,true,true,true);};
    auto trainer=[&]{return reason(input,true,false,false,true,true,true,true);};
    check(adult()==Reason::None);
    for(float cm:{45.01f,57.f,90.f,91.f,97.f,98.f,105.f}) {
        input.separationCm=cm;
        check(adult()==Reason::Pull && usable(input)==(cm<=90.f));
        check(trainer()==(cm<=90.f ? Reason::None : Reason::Far));
    }

    // The three tracked pulls used to wait 500, 500 and 515 ms. Another
    // sustained separation of 360 ms never let go. No extra reach needed.
    for(int hz=20;hz<=240;++hz) {
        for(int swing:{-1000,-251,-250,-187,-171,0,47,100,101}) {
            const bool bridge=swing>=-250 && swing<=100;
            const unsigned limit=bridge ? 420u : 110u;
            for(unsigned allowance:{0u,300u,2000u}) {
                Grace grip;
                Decision d;
                for(int i=0;i<hz;++i) {
                    const int ms=i*1000/hz;
                    const uint64_t now=2000+ms;
                    // More swings never renew the limit, and crossing 90 cm
                    // for steering cannot restart a pull already in progress.
                    input.separationCm=ms<80 ? 46.f : (ms<390 ? 97.f : 65.f);
                    const uint64_t at=(ms>=180 ? now : ms>=swing ? 2000+swing : 0);
                    d=grip.held(adult(),now,allowance,at,i+1);
                    check(d.durationMs==(unsigned)ms);
                    if(d.end!=Reason::None) break;
                    check(!grip.pullReleased && d.durationMs<limit);
                }
                check(d.end==Reason::Pull && grip.pullReleased &&
                      d.durationMs>=limit && d.durationMs<limit+(1000+hz-1)/hz);
            }
        }
    }

    // The .226 drop came 313 ms into a reach, with a real swing 47 ms
    // after crossing 90 cm. Include the approach to and from that reach.
    for(unsigned gap:{15u,31u,47u,62u,94u,313u}) {
        Grace grip;
        const bool swing=gap==313;
        const unsigned approach=swing ? 40u : 0u;
        for(unsigned ms=0;ms<=gap+2*approach;++ms) {
            input.separationCm=(ms<approach || ms>=gap+approach) ? 60.f : 97.f;
            const auto d=grip.held(adult(),3000+ms,300,swing && ms>=87 ? 3087 : 0,ms+1);
            check(d.end==Reason::None);
        }
        input.separationCm=22;
        const auto recovered=grip.held(adult(),3001+gap+2*approach,300,0,600);
        check(recovered.recovered==Reason::Pull && !grip.pullReleased);
    }

    // Replay, a frame hitch, or a lost pose is not a sustained pull.
    Grace grip;
    input.separationCm=55;
    for(int i=0;i<500;++i) check(grip.held(adult(),5000+i,300,0,1).end==Reason::None);
    check(grip.held(adult(),5500,300,0,2).durationMs==0);
    check(grip.held(adult(),5620,300,0,3).durationMs==0);
    check(grip.held(adult(),5690,300,0,4).durationMs==70);
    check(grip.held(adult(),5760,300,0,1).durationMs==0);
    input.leftTracked=false;
    check(grip.held(adult(),5810,300,0,2).durationMs==0);
    check(grip.held(adult(),6110,300,0,3).end==Reason::LeftPose);
    check(!grip.pullReleased);
    input.leftTracked=true;
    check(grip.held(adult(),6600,300,6600,4).end==Reason::None);
    check(grip.held(Reason::LeftPose,6650,300,6600,5).end==Reason::None);
    check(grip.held(adult(),6700,300,6600,6).durationMs==0);
    input.squeeze=.32f;
    input.leftTracked=false;
    check(grip.held(adult(),6701,300,6600,6).end==Reason::Released);
    check(!grip.pullReleased);
    for(auto reason:{Reason::Stowed,Reason::OtherItem,Reason::Sheath}) {
        check(grip.held(Reason::Pull,7000,300,7000,11).end==Reason::None);
        check(grip.held(reason,7001,300,7000,11).end==reason);
        check(!grip.pullReleased);
    }
    std::puts("Adult support release at 45 cm across 20-240 Hz, swing and tracking gaps independent");
}

static void testSeat() {
    using namespace support_pose;
    const auto dist=[](V a,V b){return length(sub(a,b));};
    fbik::Arm arm{};arm.clav=0;arm.sh=1;arm.el=2;arm.hand=3;
    arm.frame=true;arm.fl[0]=arm.tl[1]=1.f;arm.upper=30;arm.lower=27;
    for(int s=0;s<4;++s)for(int j=s;j<=4;++j)arm.sub[s][arm.nSub[s]++]=j;
    unsigned checked=0;
    float worst=0;
    for(int hz : {20,24,30,36,40,45,60,72,80,90,100,120,144,165,240}){
        for(int i=0;i<=hz;++i)for(float units : {.8f,1.f,1.25f}) {
            const float roll=float(i)*6.2831853f/hz;
            const float axis[]={.6f,.8f,0};
            auto R=fbik::axisAngle(axis,roll);
            fing::Aff model{};std::memcpy(model.R,R.m,sizeof R.m);
            model.t[0]=40.f;model.t[1]=5.f;model.t[2]=-7.f;
            const V a=point(model,contact_items::adultGripStart),b=point(model,contact_items::adultGripEnd);
            const V right=add(a,mul(sub(b,a),.24f));
            Seat seat;
            check(seat.set(model,right,14.f,units));
            check(dist(seat.center,add(right,mul(seat.axis,14.f*units)))<.0001f);
            // Actual reported offsets. Also exercise the opposite side and
            // targets that have already consumed the ordinary reach limit.
            const V side{R.m[0],R.m[3],R.m[6]};
            const V displaced=add(add(right,mul(seat.axis,i%2?25.8f:10.6f)),mul(side,i%2?6.1f:-9.2f));
            const float cross=i%3==1?54.f:0;
            float pose[6*16]{};
            for(int j=0;j<6;++j){
                pose[j*16]=pose[j*16+5]=pose[j*16+10]=pose[j*16+15]=1;
                pose[j*16+12]=(j==2?30.f:(j>=3?57.f:0.f))-cross;
            }
            pose[4*16+12]+=4;pose[4*16+13]+=1;
            fbik::Target target{};
            for(int k=0;k<3;k++){
                target.pos[k]=displaced[k]-(k==0?4.f:k==1?1.f:0.f);
                target.fing[k]=(k==0);target.thumb[k]=(k==1);
            }
            target.orient=true;
            fbik::Params params;params.stretch=.6f;
            fbik::solveArm(pose,arm,0,target,1.f,params);
            float fist[3],channel[3];std::memcpy(fist,fbik::P(pose,4),sizeof fist);
            std::memcpy(channel,pose+3*16,sizeof channel);
            float second[6*16],f2[3],d2[3];
            std::memcpy(second,pose,sizeof pose);std::memcpy(f2,fist,12);std::memcpy(d2,channel,12);
            check(!seatArm(pose,6,arm,seat,fist,channel,0,0));
            check(std::memcmp(pose,second,sizeof pose)==0);
            check(seatArm(pose,6,arm,seat,fist,channel,0,1));
            check(seatArm(second,6,arm,seat,f2,d2,0,1));
            check(std::memcmp(pose,second,sizeof pose)==0);
            check(pose[5*16+12]==57.f-cross && pose[0*16+12]==-cross);
            check(dist(vec(fist),vec(fbik::P(pose,4)))<.001f);
            check(std::fabs(dot(vec(channel),seat.axis))>.9999f);
            float error=dist(vec(fist),seat.center);
            worst=std::max(worst,error);
            if(!(error<.08f)) {
                std::fprintf(stderr,"grip error %.4f at %d Hz i=%d units %.3f\n",error,hz,i,units);std::abort();
            }
            ++checked;
        }
    }
    std::printf("Left grip on final model: %u paired poses at 20-240 Hz, worst %.4f cm\n",checked,worst);
}
static void testReturningHand() {
    using namespace support_pose;
    const auto dist=[](V a,V b){return length(sub(a,b));};
    fbik::Arm arm{};arm.clav=0;arm.sh=1;arm.el=2;arm.hand=3;
    arm.frame=true;arm.fl[0]=arm.tl[1]=1.f;arm.upper=29;arm.lower=24;
    for(int s=0;s<4;++s)for(int j=s;j<=4;++j)arm.sub[s][arm.nSub[s]++]=j;

    // .229 entries (degrees, distance out, time on rail). The 4.218 s
    // return was pulled free again. Pose paths between events are synthetic.
    struct Entry { float degrees,out; int ms; bool pulled; };
    const Entry entries[]={{13,53,4218,true},{25,57,1516,false},{13,46,3734,false},{34,65,250,false}};
    const V span=sub(contact_items::adultGripEnd,contact_items::adultGripStart);
    const V local=mul(span,1.f/length(span));
    const float from[]={local.x,local.y,local.z};
    unsigned checked=0;
    float before=0,worst=0;
    for(int hz:{20,24,30,36,40,45,60,72,80,90,100,120,144,165,240})
    for(auto entry:entries)for(bool carried:{false,true}){
        const int frames=(hz*entry.ms+999)/1000;
        for(int i=0;i<frames;++i){
            const float t=float(i)/frames;
            const float out=entry.out*(1.f-(entry.pulled?.1f:1.f)*t);
            const float k=std::max(0.f,1.f-(entry.out-out)/20.f);
            const float angle=(entry.degrees<=25?entry.degrees:0.f)*.01745329252f*k*k*(3.f-2.f*k);
            const float to[]={std::cos(angle),std::sin(angle),0.f};
            const auto rot=fbik::arc(from,to);
            fing::Aff model{};std::memcpy(model.R,rot.m,sizeof rot.m);
            const V desired{39.f-15.f*t,21.f-5.f*t,-27.f+7.f*t};
            const V a=point(model,contact_items::adultGripStart);
            const V axis=vec(to);
            const float along=dot(sub(point(model,contact_items::adultSteelGuard),a),axis)+9.f;
            const V offset=add(a,mul(axis,along));
            for(int n=0;n<3;++n)model.t[n]=desired[n]-offset[n];
            const auto unchanged=model;
            Seat seat;
            check(seat.primary(model,26.5f-17.5f,1.f));
            check(dist(seat.center,desired)<.0002f);

            // Hip snap followed the straight rail. Carry already followed
            // the pivot, but both wrists missed the final 180 ms blend.
            const float r=carried?0.f:out+26.5f;
            const float ease=std::max(0.f,1.f-i/(.18f*hz));
            const V old=add(desired,V{(1.f-to[0])*r,-to[1]*r,4.f*ease});
            float pose[6*16]{};
            for(int j=0;j<6;++j){
                pose[j*16]=pose[j*16+5]=pose[j*16+10]=pose[j*16+15]=1;
                pose[j*16+12]=j==2?29.f:(j>=3?53.f:0.f);
            }
            pose[4*16+12]+=4;pose[4*16+13]+=1;
            fbik::Target target{};target.orient=true;
            for(int n=0;n<3;++n){
                target.pos[n]=old[n]-(n==0?4.f:n==1?1.f:0.f);
                target.fing[n]=(n==0);target.thumb[n]=(n==1);
            }
            fbik::Params params;params.stretch=.6f;
            fbik::solveArm(pose,arm,1,target,1.f,params);
            float fist[3],channel[3],second[6*16],f2[3],d2[3];
            std::memcpy(fist,fbik::P(pose,4),12);std::memcpy(channel,pose+3*16,12);
            std::memcpy(second,pose,sizeof pose);std::memcpy(f2,fist,12);std::memcpy(d2,channel,12);
            before=std::max(before,dist(vec(fist),desired));
            fbik::lastStretchCm[0]=3.25f;
            if(!carried && i==0 && entry.degrees==25){
                // Only the returning right wrist may travel this far.
                check(!seatArm(pose,6,arm,seat,fist,channel,.3f,1.f,0));
                check(std::memcmp(pose,second,sizeof pose)==0);
            }
            seatArm(pose,6,arm,seat,fist,channel,.3f,1.f,1);
            seatArm(second,6,arm,seat,f2,d2,.3f,1.f,1);
            check(std::memcmp(pose,second,sizeof pose)==0 && std::memcmp(&model,&unchanged,sizeof model)==0);
            check(fbik::lastStretchCm[0]==3.25f && pose[5*16+12]==53.f && pose[0*16+12]==0.f);
            check(dist(vec(fist),vec(fbik::P(pose,4)))<.001f && std::fabs(dot(vec(channel),axis))>.9999f);
            const float error=dist(vec(fist),desired);
            if(!(error<.08f)){
                std::fprintf(stderr,"return error %.4f at %d Hz entry %.0f i=%d carry=%d\n",error,hz,entry.degrees,i,int(carried));
                std::abort();
            }
            worst=std::max(worst,error);++checked;
        }
    }
    Seat invalid;fing::Aff zero{};
    check(!invalid.primary(zero,9.f,1.f));
    check(before>36.f);
    std::printf("Right grip on returning model: %u paired poses, worst %.3f -> %.4f cm\n",checked,before,worst);
}
int main() {
    testPull();
    testSeat();
    testReturningHand();
    float left[3]={0,1.1f,0},right[3]={.1f,1.1f,0};
    auto readHands=[&](unsigned lf=21u,float squeeze=1.f,unsigned rf=21u) {
        return read(true,lf,squeeze,left,rf,right);
    };
    auto cause=[](const Sample &s){return reason(s,true,false,false,true,true,true,true);};
    Grace g;
    check(cause(readHands())==Reason::None);
    // Valid, tracked pose while the squeeze action stops contributing.
    auto inactive=readHands(5,0);check(cause(inactive)==Reason::NoAction);
    check(g.update(cause(inactive),100,300).end==Reason::None);
    check(g.update(cause(readHands()),111,300).recovered==Reason::NoAction);
    // Grip opened deliberately while the left position is unavailable.
    check(g.update(cause(readHands(16,.1f)),112,300).end==Reason::Released);
    // Full squeeze, fast stroke, one over-threshold sample and back to the handle.
    right[0]=.96f;check(cause(readHands())==Reason::Far);
    check(g.update(cause(readHands()),139,300).end==Reason::None);
    right[0]=.13f;check(g.update(cause(readHands()),161,300).recovered==Reason::Far);
    // Missing positions cannot manufacture a large separation.
    right[0]=15.f;check(cause(readHands(21,1,17))==Reason::RightPose);
    right[0]=std::numeric_limits<float>::quiet_NaN();check(cause(readHands())==Reason::RightPose);
    right[0]=.91f;check(g.update(cause(readHands()),200,300).end==Reason::None);
    check(g.update(cause(readHands()),499,300).end==Reason::None);
    check(g.update(cause(readHands()),500,300).end==Reason::Far);
    check(g.update(cause(readHands()),550,0).end==Reason::Far);
    // A timeout remains bounded if different parts of the input disappear successively.
    check(g.update(Reason::Rail,600,300).end==Reason::None);
    check(g.update(Reason::RightPose,865,300).end==Reason::None);
    check(g.update(Reason::NoAction,900,300).end==Reason::NoAction);
    const auto absent=read(false,21,0,left,21,right);
    check(cause(absent)==Reason::NoAction);
    check(g.update(reason(absent,false,false,false,false,false,false,false),1,300).end==Reason::Stowed);
    check(g.update(reason(absent,true,true,false,false,false,false,false),2,300).end==Reason::Sheath);
    check(g.update(reason(absent,true,false,true,false,false,false,false),3,300).end==Reason::OtherItem);
    // Only distances matter, including at a different tracking origin.
    left[0]=70.f;right[0]=70.12f;check(std::fabs(readHands().separationCm-12.f)<.005f);
    check(cause(readHands(21,.35f))==Reason::None);check(cause(readHands(21,.349f))==Reason::Released);
    check(reason(readHands(),true,false,false,true,true,false,true)==Reason::Blade);
    check(reason(readHands(),true,false,false,true,true,true,false)==Reason::Rail);
    // Actual bridged intervals in the intro report. The primary controller
    // stays live through each gap, including a right-handed quarter turn.
    for(int gap : {16,47,110}) {
        Steering pose;
        float owner[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        float target[]={.6f,.8f,0};
        pose.step(owner,true,.016f,target);
        check(target[0]==.6f && target[1]==.8f);
        owner[0]=0;owner[1]=1;owner[4]=-1;owner[5]=0;owner[12]=9;
        for(int ms=0;ms<gap;ms+=16){
            float neutral[]={-1,0,0};
            pose.step(owner,false,.016f,neutral);
            check(neutral[0]<-.79f && neutral[1]>0 && neutral[1]<.6f);
        }
        for(int i=0;i<7;++i){
            float live[]={-.8f,-.6f,0};
            pose.step(owner,true,.016f,live);
            if(!i)check(live[1]>-.35f);
            if(i==6)check(std::fabs(live[1]+.6f)<1e-5f);
        }
    }
    Sample reach{true,true,true,1,90};check(usable(reach));
    reach.separationCm=90.1f;check(!usable(reach));
    check(!usable(inactive) && !usable(absent));
    std::puts("PASS: two-hand support across a fast reach, inactive squeeze, missing poses, deliberate releases and separate native owners");
}
