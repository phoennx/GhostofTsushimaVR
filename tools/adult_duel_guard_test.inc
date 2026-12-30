// These are reconstructed paths, not a claim that a headset recorded
// complete transforms. Exercise the supplementary path through HitProc.
static void validateLegBindings() {
    using namespace guard_leg_view;
    using V=melee::V3;
    alignas(16) unsigned char model[0x300]{},def[0x200]{},sk[0x40]{},rig[0x40]{};
    alignas(16) static float world[656][16]{};
    Hash names[655]{};
    const Memory reader{[](void *d,const void *s,size_t n){std::memcpy(d,s,n);return true;},nullptr};
    auto ref=[](unsigned char *dst,const void *p){auto a=uintptr_t(p);std::memcpy(dst,&a,sizeof(a));};
    int n=655,m=n+1;
    ref(model+0x278,world);std::memcpy(model+0x280,&m,4);
    ref(def+0x190,sk);ref(sk+0x18,rig);
    std::memcpy(rig+0x18,&n,4);ref(rig+0x20,names);
    const auto sample=[&](Table& t){return t.sample(reader,(Address)def,(Address)model,{1040,0,0},100.f);};
    const int layouts[][2]={{593,604},{602,617},{570,585}};
    for(auto& layout:layouts){
        Table t{};
        std::memset(names,0,sizeof(names));
        for(int side=0;side<2;side++)for(int joint=0;joint<4;joint++){
            const int j=layout[side]+joint;
            names[j]=Table::chain[side][joint];
            const float z[]={97,56,13,8};
            const V p{joint==3?1027.f:1040.f,side?-12.f:12.f,z[joint]};
            std::memcpy(world[j+1]+12,&p,12);
        }
        for(int pass=0;pass<2;pass++){
            auto p=sample(t);
            check(p.model==(Address)model && p.layout==(Address)names && p.leg[0].hip.y==12 &&
                  p.leg[1].knee.y==-12 && p.leg[0].ankle.z==13 &&
                  p.leg[1].toe.x==1027,"guard tracks distinct legs on authored rig and cached lookup");
        }
        auto& j=names[layout[0]+2];const auto original=j;
        j=names[layout[1]+2];check(!sample(t).model,"reused name table rejected");
        check(!sample(t).model,"incorrect and duplicate joint refused on rediscovery");
        j=original;
        auto& z=world[layout[0]+3][14];z=156.f;
        check(!sample(t).model,"invalid shin length rejected");
        z=13.f;check(sample(t).model!=0,"valid replacement accepted");
        ref(model+0x278,nullptr);check(!sample(t).model,"missing world pose dropped");
        ref(model+0x278,world);
        ref(rig+0x20,nullptr);check(!sample(t).model,"missing joint names dropped");
        ref(rig+0x20,names);
    }
}
static void duelSupplement(int hz) {
    static bool rigChecked=false;
    if(!rigChecked){validateLegBindings();rigChecked=true;}
    using M=melee::V3;
    const float saved=pcEnhHoldCm;pcEnhHoldCm=20;
    const int dt=int(llround(1.e3/hz));
    const auto pose=[&](u64 when,float x,float y,float z,float sign,float hilt=28.907f){
        uptime=when;
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
            int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const float datum[]={x,y,z},back[]={0,-sign,0},tip[]={x,y+76.f*sign,z};
        const auto chain=publishAdultBlade(stamp,datum,back,0,hilt);
        publishAdultParryMotion(stamp,{x,y,z-160},{x,y+sign*76,z-160},chain);
        outcomeZoneStep(datum,tip);
    };
    const auto savedRoot=melee::V3{positions[0][0],positions[0][1],positions[0][2]};
    positions[0][0]=142;positions[0][1]=positions[0][2]=0;
    for(float sign:{1.f,-1.f}){
        enum {High,Fast,SameSample,TooFar,Lowered,Aside,PastPommel,MissingHilt,
              Stale,Untracked,Turn,Upward,Parked,Unverified,Blue,Red,Reduced,Flail,NewActor};
        for(int mode=High;mode<=NewActor;++mode){
            reset();extraRole=mode==Unverified?0:3;
            const u64 start=uptime+400;
            const float height=mode==Lowered?80.f:152.f;
            const float gap=mode==TooFar?22.f:mode==Fast?19.9f:19.4f;
            const float side=mode==Aside?64.f:mode==PastPommel?-19.f:0.f;
            const float hilt=mode==MissingHilt?0:28.907f;
            if(mode==Blue)native.eligibility=1;
            if(mode==Red)native.unblockable=native.unparryable=true;
            pcEnhHoldCm=mode==Reduced?12.f:20.f;
            const auto arm=[&](float z){
                from={93,side*sign,z};to={23,side*sign,z};
            };
            for(int k=-hz/4;k<0;++k)pose(start+int(llround(k*1.e3/hz)),58,(side+18)*sign,height,sign,hilt);
            pose(start,58,(mode==PastPommel?18.f:side+18)*sign,height,sign,hilt);
            arm(height+gap+(mode==Parked?0:mode==Upward?-.15f:1)*dt*.74f);
            ask();
            pose(start+dt,58,(mode==PastPommel?18.f:side+18)*sign,height,sign,hilt);
            arm(height+gap);
            const int code=ask();
            if(mode<=SameSample)check(code!=10 && code!=11,"high grip not a parry");
            if(mode!=SameSample)pose(start+2*dt,58,(mode==PastPommel?18.f:side+18)*sign,height,sign,hilt);
            else uptime+=dt;
            arm(height+(mode==Fast?-31.1f:mode==Upward?gap+dt*.70f:mode==Parked?gap:gap-dt*.35f));
            // Keep negatives beyond the old 12 cm grip contact. At
            // low rates a 0.35 cm/ms cut would itself be a direct hit.
            if(mode>SameSample && mode!=Upward)arm(height+gap);
            if(mode==Stale)uptime+=90;
            if(mode==Untracked)g_vrKatanaDrawn=0;
            if(mode==Turn)++vrin::turnSeq;
            if(mode==NewActor)++regGen[0];
            if(mode==Flail)combat_style::oscillationAt=qpcMs();
            receive(mode<=SameSample,hz,1400+mode,dt);
            if(mode==NewActor)--regGen[0];
            combat_style::oscillationAt=0;
            extraRole=0;
        }
        pcEnhHoldCm=20;
        enum {Front,Low,SameTick,NoRig,StaticFoot,Stride,ToSide,WrongSide,NewLink,LegBlue,LegRed,NoHand,WrongLayout,
              Walking,Retreat,LostView,ChangedBody,StaleBoot,TooLow,Wiggle,PullBack,WrongFoot};
        for(int mode=Front;mode<=WrongFoot;++mode){
            reset();extraRole=3;
            const u64 start=uptime+490;
            const float z=mode==Stride?17.f:mode==Low?46.f:mode==TooLow?45.f:98.f;
            const float y=mode==ToSide?71.f:0.f;
            const float zKatana=mode==Stride?55.f:mode==TooLow?145.f:z;
            const int foot=sign<0;
            const auto leg=[&](float x){
                testLegs={11,17};
                testLegs.leg[foot]={{140,y,100},{104,y,z+12},{x,y,z},{x-13,y,z}};
                testLegs.leg[1-foot]={{144,10,93},{142,10,52},{144,10,9},{130,10,6}};
            };
            from={157,85,120};to={102,86,170}; // sword misses, foot hits
            if(mode==LegBlue)native.eligibility=1;
            if(mode==LegRed)native.unblockable=native.unparryable=true;
            const float x=mode==WrongSide?-31.f:52.f;
            for(int k=-hz/4;k<0;++k)pose(start+int(llround(k*1.e3/hz)),x,-27*sign,zKatana,sign);
            pose(start,x,-27*sign,zKatana,sign);
            const float move=mode==StaticFoot?0.f:mode==Retreat?-.25f*dt:.58f*dt;
            if(mode==Walking)positions[0][0]=142+move;
            leg(65.f+move);
            ask();
            if(mode==NewLink)begin(0,2);
            positions[0][0]=142;
            pose(start+dt,x,-27*sign,zKatana,sign);
            leg(65.f);
            if(mode==NoRig)testLegs={};
            if(mode==WrongLayout)++testLegs.layout;
            if(mode==ChangedBody)++testLegs.model;
            if(mode==WrongFoot)std::swap(testLegs.leg[0],testLegs.leg[1]);
            if(mode==Wiggle)combat_style::oscillationAt=qpcMs();
            if(mode==NoHand)g_vrKatanaDrawn=0;
            if(mode==LostView)++vrin::turnSeq;
            if(mode==StaleBoot)uptime+=150;
            if(mode==SameTick || mode==PullBack){
                const int code=ask();check(!code,"foot never supplies a parry candidate");
                if(mode==PullBack)pose(start+2*dt,x-30.f,-27*sign,zKatana,sign);
            }
            receive(mode<=SameTick,hz,1500+mode,dt);
            combat_style::oscillationAt=0;
            testLegs={};extraRole=0;
        }
    }
    pcEnhHoldCm=saved;
    positions[0][0]=savedRoot.x;positions[0][1]=savedRoot.y;positions[0][2]=savedRoot.z;
}
