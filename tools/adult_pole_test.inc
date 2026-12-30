// Synthetic rig and active gadget. The game, the XR pose stream and the
// native outcome list are fixtures. Read equipment, transform the weapon,
// select its rig, time the intercept and grade it using production code.
namespace cbt::mounted {
template<class T>static void put(u8 *p,const T& value){std::memcpy(p,&value,sizeof value);}
static void equip(u64 key,float dx=0.f,float side=0.f,float height=123.f,bool twin=false,float secondX=0,float secondZ=123.f){
    alignas(16) static float pose[654][16]{};
    alignas(8) static u8 definition[0x400]{},modes[29][0xe0]{},model[0x198]{},
        skeleton[0x20]{},rig[0x28]{};
    static u64 names[653]{};
    alignas(8) static u8 guard[0x660]{},plate[0x400]{},held[0xe0]{};
    auto *item=comps[0];
    static u8* items[]={comps[0],guard};
    auto *e=enemies[0],*c=ai[0],*current=modes[key==0xf6aebc0e00d5a4eeull?14:12];
    put(e+0x28,&model);put(e+0x278,&pose);put(e+0x280,654);
    put(e+0x180,melee::V3{200,0,0});
    put(model+0x190,&skeleton);put(skeleton+0x18,&rig);
    put(rig+0x18,653);put(rig+0x20,&names);names[648]=0x26124d93678d8full;
    put(c+0x28,e);put(c+0x40,&items);put(c+0x48,2);
    // The same two attackers also produced gear-56 SHIELD ORDER records.
    // A left shield must not discard measured right spear geometry.
    put(guard,g_base+katana_gadget::gadgetVtableRva);
    put(guard+0x28,&plate);put(guard+0x38,e);put(guard+0x5a8,c);put(guard+0x5e8,&held);
    put(guard+0xe2,u8(4));put(guard+0xf0,649);put(guard+0xf4,u8(1));
    put(plate+0x330,56);put(plate+0x350,&held);put(plate+0x358,1);
    put(held+0x50,2);put(held+0x54,1);names[649]=0x26124d93678d90ull;
    const float box[]={-1.59f,-10.41f,-16.66f,1,3.73f,10.68f,18.69f,1};
    const float guardPose[]={1,0,0,0,0,1,0,0,0,0,1,0,185,42,101,1};
    put(plate+0x290,box);put(guard+0x150,guardPose);
    put(item,g_base+katana_gadget::gadgetVtableRva);
    put(item+0x28,&definition);put(item+0x38,e);put(item+0x5a8,c);put(item+0x5e8,current);
    put(item+0xe2,u8(4));put(item+0xf0,648);put(item+0xf4,u8(1));
    put(definition+0x330,48);put(definition+0x350,&modes);put(definition+0x358,29);
    put(current,key);put(current+0x50,9);put(current+0x54,0);
    const float bounds[]={-5.63f,-6.72f,-126.48f,1.f,5.63f,6.72f,141.73f,1.f};
    const float world[]={0,1,0,0, 0,0,-1,0, -1,0,0,0, 143+dx,side,height,1};
    put(definition+0x290,bounds);put(item+0x150,world);
    auto joint=[](int n,float x,float y,float z){
        auto *p=pose[n+1];p[1]=1;p[6]=-1;p[8]=-1;p[15]=1;
        p[12]=x;p[13]=y;p[14]=z;
    };
    for(int i=0;i<4;++i){
        joint(542+i,185,42,101);joint(577+i,162,0,123);
    }
    joint(573,186,1,122);joint(648,162+dx,side,height);joint(649,185,42,101);
    if(twin){
        // Model of the paired sword combo (the plate becomes a second sword).
        // Give the mounts distinct axes unless the secondary pose is explicit.
        put(plate+0x330,9);put(definition+0x330,8);
        const float blade[]={-6.27f,-6.75f,-14.72f,1,6.27f,10.74f,71.49f,1};
        put(definition+0x290,blade);put(plate+0x290,blade);
        put(item+0x180,162+dx);
        if(secondX>0){
            const float left[]={0,1,0,0, 0,0,-1,0, -1,0,0,0, secondX,0,secondZ,1};
            put(guard+0x150,left);joint(649,secondX,0,secondZ);
        }
    }
    active=true;
    const auto shield=liveEquipment(0);
    if(twin){check(!shield.item,"no shield for dual swords");return;}
    check(shield.slot==56 && shield.item==(uintptr_t)guard,"the left shield is still returned independently");
}
static void single(u64 key,float x,float y,float z){
    equip(key,x-162.f,y,z,true);
    auto *definition=*(u8**)(comps[0]+0x28);
    const float bounds[]={-3.86f,-4.44f,-21.97f,1,3.73f,5.46f,84.79f,1};
    put(ai[0]+0x48,1);put(definition+0x330,7);put(definition+0x290,bounds);
    put(*(u8**)(comps[0]+0x5e8)+0x50,11);
    check(!liveEquipment(0).item,"no shield on a single katana");
}
}

// Reproduce the observed long blue wind-up with a mounted pole. The log
// recorded angles, gaps, and query cadence, not a full six-DOF recording.
// These synthetic poses let the real point approach and the wrong axes
// be varied independently while keeping the sampled magnitudes fixed.
namespace cbt::mounted {
enum class Beat { Into, Parallel, Thrust, Still, Away, Behind, Red, Unarmed,
                  Pull, Late, Cold, Change, Different, SameSide, Early, Sparse, Clear };
static int beat(int hz,Beat mode,float degrees,float gap,float open,int stride=1,int beforePose=0,int replay=0){
    constexpr u64 key=0xf6aebc0e00d5a4eeull;
    reset(1);
    const auto first=uptime,center=first+u64(open);
    native.eligibility=1;native.unblockable=true;native.unparryable=mode==Beat::Red;
    if(mode==Beat::Unarmed)native.support=0;
    const float a=(mode==Beat::Parallel?0:degrees)*.01745329252f;
    const float cs=cosf(a),sn=sinf(a);
    const bool sparse=mode==Beat::Sparse || mode==Beat::Clear;
    // Hold previous queries through the initial part of the approach.
    // The attack clock opens about a second before the actual crossing.
    for(int k=-hz/3;k<=0;++k){
        const int64_t ns=sparse && k<0?-47000000+llround((k+1)*1.e9/hz):llround(k*1.e9/hz);
        const float t=float(ns)*1.e-6f;
        const float before=fminf(-t,145.f);
        uptime=center+llround(t);
        if(k==-hz/3)for(u64 q=first;q<uptime;q+=200)
            queryAttack(reg[0],key,q,adultAttackOwner(reg[0],comps[0]));
        queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));
        const u64 tick=++g_simTicks;
        const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},
            tick,tick,int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
        const bool push=mode==Beat::Thrust,fixed=push||mode==Beat::Still;
        const float side=mode==Beat::Behind?60.f:0.f;
        const float x=64-38*cs-(push?.40f*before:0.f),y=side-38*sn;
        // A 47 ms separation between samples. Both paths have the same
        // unsigned gaps (39.2 and 35.3 cm). Only one crosses the shaft.
        const float z=sparse?(k?121.2f:87.7f):123+gap+(fixed?0.f:mode==Beat::Away?-.45f:.45f)*(mode==Beat::Away?fminf(32.f,before):before);
        const float back[]={-cs,-sn,0.f},datum[]={x,y,z},end[]={x+76*cs,y+76*sn,z};
        const float grip[]={x*.01f,z*.01f,-.01f*y},head[]={0.f,1.60f,0.f};
        const auto hand=atk::relativeGrip(grip,head);
        auto tip=hand;tip.x+=85.f*cs;tip.z-=85.f*sn;
        if(qpcMs()-xtAt>=8){
            auto& p=xt[xtW];p.ms=xtAt=qpcMs();
            for(int j=0;j<3;++j)p.hp[j]=p.p[j]=grip[j];
            p.p[0]+=.85f*cs;p.p[2]-=.85f*sn;
            xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        const float enemyX=(mode==Beat::Pull?-.40f:mode==Beat::SameSide?0.f:.40f)*before;
        const float enemyZ=sparse && k?(mode==Beat::Sparse?82.f:160.4f):123.f;
        // Run a native poll after the opponent advanced but while this
        // tick still holds the previous hand. It must not grant a parry
        // or erase the previous *pair* for the current pose.
        if(beforePose && (!k || beforePose==2) && mode!=Beat::Cold){
            equip(key,enemyX,side,enemyZ);
            const int early=ask(0,key);
            check(early!=10 && early!=11,"pre-pose retry cannot grant an early parry");
        }
        const auto chain=publishAdultBlade(stamp,datum,back,0.f,25.f);
        parry_replay::pairedGrip(publishAdultParryMotion,stamp,hand,tip,chain,grip);
        outcomeZoneStep(datum,end);
        if(k && (k%stride || mode==Beat::Cold))continue;
        if(!k && mode==Beat::Change)begin();
        if(!k && mode==Beat::Different)++regGen[0];
        if(!k && mode==Beat::Late)ph[0].st=3;
        if(!k && mode==Beat::Early)icpt::trk.moveStart=first;
        equip(key,enemyX,side,enemyZ);
        if(k){adultIntercept(reg[0],key,uptime);continue;}
        if(mode==Beat::Into)check(firstAttackQuery(reg[0],key,uptime)==first,"the original native query owns the long approach");
        const int result=ask(0,key);
        check(!proof(0,key).impact,"redirect cannot create impact without game receipt");

        if(replay && result==10){
            // Ordinary grade against a real mounted pole. Preserve 9.6 -> 22.9 ->
            // 27.4 cm opening at +15/+31 ms, then vary the later polls.
            for(int age:{15,31,62,93,140}){
                const bool settled=replay==2 || (replay==3 && age==93);
                const float clearance=settled?gap:age==15?22.9f:27.4f;
                while(uptime<center+age){
                    const auto ms=std::min<u64>(uptime-center+std::max(1,1000/hz),age);
                    uptime=center+ms;
                    const u64 seq=++g_simTicks;
                    const blade_contact::Stamp present{{(uintptr_t)hero,fp::rigEpoch.load(),655},
                        seq,seq,int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
                    const float dz=settled && replay==2?0.f:fminf(float(ms)*.43f,31.f);
                    const float point[]={x,y,z-dz},pEnd[]={end[0],end[1],point[2]};
                    const float actual[]={grip[0],grip[1]-dz*.01f,grip[2]};
                    const auto h=atk::relativeGrip(actual,head);
                    auto t=h;t.x+=85.f*cs;t.z-=85.f*sn;
                    const auto link=publishAdultBlade(present,point,back,0.f,25.f);
                    parry_replay::pairedGrip(publishAdultParryMotion,present,h,t,link,actual);
                    outcomeZoneStep(point,pEnd);
                    equip(key,-float(ms)*.20f,side,point[2]-clearance);
                }
                if(replay==4 && age==31)begin();
                if(replay==5 && age==31)native.unparryable=true;
                if(replay==5 && age==62)native.unparryable=false;
                const bool keep=replay==1 || (replay==3 && age<93) || (replay>=4 && age<31);
                const auto answer=ask(0,key);
                if(answer!=(keep?10:0))std::fprintf(stderr,"pole age %d, mode %d, rate %d returned %d.\n",age,replay,hz,answer);
                check(answer==(keep?10:0),"mounted delivery cannot spend a prior parry again");
                check(!proof(0,key).impact && !confirmedPerfect(reg[0],uptime) &&
                    !confirmedPlainAt(reg[0],uptime),"no reaction can be invented by a repeated pole query");
            }
            if(replay==1){
                nativeDefenseEvidence(reg[0],10,uptime,"offline");
                check(proof(0,key).plain && !proof(0,key).perfect,"the genuine pole receipt was accepted");
            }
        }
        return result;
    }
    return -1;
}
static void redirects(){
    const int before=checks,prior=errors;
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        for(int replay=1;replay<=5;++replay){
            check(beat(hz,Beat::Into,14,9.6f,1375,1,1,replay)==10,"mounted query handoff begins with a parry");
        }
        for(int polls:{1,2}){
            check(beat(hz,Beat::Into,14,9.6f,1375,1,polls)==10,"9.6 cm after pre-pose retry");
            check(beat(hz,Beat::Into,15,7.6f,1453,1,polls)==10,"7.6 cm after pre-pose retry");
            check(beat(hz,Beat::Into,10,4.f,1320,1,polls)==10,"10 degree beat after pre-pose retry");
            check(beat(hz,Beat::Sparse,14,0,1063,1,polls)==10,"sparse crossing after pre-pose retry");
            check(!beat(hz,Beat::Clear,14,0,1063,1,polls),"same-side sparse pass still a miss");
        }
        check(beat(hz,Beat::Into,14,9.6f,1375)==10,"1m32s active beat, measured 9.6 cm");
        check(beat(hz,Beat::Into,15,7.6f,1453)==10,"2m59s earlier shallow poll before the 21 degree scan");
        check(beat(hz,Beat::Into,10,4.f,1320)==10,"3m11s beat on a shallow mounted pole");
        check(beat(hz,Beat::Sparse,14,0,1063)==10,"between-poll crossing despite both distant endpoints");
        check(!beat(hz,Beat::Clear,14,0,1063),"same two absolute gaps on one side remain a miss");
        if(hz>=45)check(beat(hz,Beat::Into,14,6.f,1375,2)==10,"short skipped poll");
        for(auto mode:{Beat::Parallel,Beat::Thrust,Beat::Still,Beat::Away,Beat::Behind,Beat::Red,
                       Beat::Unarmed,Beat::Pull,Beat::Late,Beat::Cold,Beat::Change,Beat::Different,
                       Beat::SameSide,Beat::Early}){
            const int answer=beat(hz,mode,14,mode==Beat::Away?18.f:7.f,1375);
            const int retried=beat(hz,mode,14,mode==Beat::Away?18.f:7.f,1375,1,1);
            if(retried)std::fprintf(stderr,"retry mode %d at %d Hz got %d\\n",int(mode),hz,retried);
            check(!retried,"retry cannot restore stale or invalid input");
            if(answer)std::fprintf(stderr,"mode %d at %d Hz got %d\n",int(mode),hz,answer);
            check(!answer,"no static/longitudinal, absent motion, wrong target, invalid time or new swing");
        }
        check(!beat(hz,Beat::Into,14,10.2f,1375),"outside strict gap");
    }
    if(errors==prior)std::printf("PASS %d mounted redirect assertions at 16 rates (20-240 Hz)\n",checks-before);
}
}

static void runMountedPoleCases(){
    using namespace parry_replay;
    const int before=checks,prior=errors;
    const auto attack=[&](int hz,u64 key,int phase,Lift path,bool red=false){
        mounted::active=false;
        if(path==Lift::Long)Clip(hz,Down,true,phase,true);
        else if(path==Lift::ShortSteel)Clip(hz,Late,true,phase,true);
        else lift(hz,path,true,phase,firstQueryOnly);
        native.eligibility=1;native.unblockable=true;native.unparryable=red;
        mounted::equip(key);
        const int result=ask(0,key);
        const auto w=adultIntercept(reg[0],key,uptime);
        check(w.weaponKnown && fabsf(w.opposing.guard.x-162)<.01f && fabsf(w.opposing.tip.x-1.27f)<.02f,
              "first native poll sees the mounted spear with the second hand off the shaft");
        if(phase==1 || phase==2)
            check(w.measured && w.crossed && w.gapCm<1.f,"current grip-to-point crossing at impact");
        check(!proof(0,key).impact,"a pole query does not mint an impact");
        return result;
    };
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        qpcOffset=hz%3==0?7226:hz%3==1?5087:-25000;
        for(const u64 key:{0xf6aebc0e00d5a4eeull,0xf6aebc2dfcb7f457ull}){
            for(int phase:{1,2}){
                check(attack(hz,key,phase,Lift::Steel)==10,"deliberate moving intercept on a blue spear");
                check(attack(hz,key,phase,Lift::Long)==10,"ordinary sustained blue contact");
                ph[0].st=5;expect(0,"withdrawal clears an uncommitted spear parry",0,key);
                check(attack(hz,key,phase,Lift::ShortSteel)==11,"perfect entering blue contact");
                check(attack(hz,key,phase,Lift::Rest)==0,"a held blade cannot parry blue");
                check(attack(hz,key,phase,Lift::HeadOnly)==0,"head movement alone cannot parry a spear");
                check(attack(hz,key,phase,Lift::Steel,true)==0,"a red spear cannot be parried");
            }
            for(int phase:{0,3,5})
            {
                check(attack(hz,key,phase,Lift::Steel)==0,"aligned pole outside the attack cannot parry");
                check(attack(hz,key,phase,Lift::Long)==0,"large motion outside the attack cannot parry");
                check(attack(hz,key,phase,Lift::ShortSteel)==0,"fast motion outside the attack cannot parry");
            }
        }
    }
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        for(u64 key:{0x5aaff71d1cecac23ull,0x5aaff71d1cecac24ull,0x5aaff71d1cecac25ull}){
            for(auto path:{Lift::Steel,Lift::Rest,Lift::HeadOnly}){
                mounted::active=false;
                lift(hz,path,true,1,firstQueryOnly);
                native.eligibility=1;native.unblockable=true;native.unparryable=false;
                mounted::equip(key,-50.f,0.f,123.f,true);
                const int result=ask(0,key);
                const auto w=adultIntercept(reg[0],key,uptime);
                check(w.weaponKnown && fabsf(w.opposing.guard.x-112)<.01f &&
                      fabsf(w.opposing.tip.x-40.51f)<.02f,"paired sword with mounted right-hand blade");
                check(path==Lift::Steel ? result==10 : result==0,
                    "paired sword only accepts active parry, never head-only or parked guard");
                for(int wrong=0;wrong<=2;wrong++){
                    melee::V3 a{},b{};int role=-2;
                    uintptr_t second=0;melee::V3 pair[2]{};
                    mounted::enemyBlade(reg[0],a,b,true,&role,wrong==1?comps[1]:comps[0],wrong==2?key+1:key,pair,&second);
                    check(bool(second)==(!wrong) && (wrong || fabsf(pair[0].x-185.f)<.01f),
                          "paired pose is available only for this owner");
                    check((role==3)==(!wrong),"matching owner and combo attack required");
                }
            }
        }
    }
    for(int hz:{20,24,30,36,45,60,63,67,72,80,90,100,120,144,165,240}){
        const u64 key=0x5aaff71d1cecac25ull;
        for(auto path:{Lift::Steel,Lift::Rest,Lift::HeadOnly})for(bool inbound:{false,true}){
            mounted::active=false;
            // Move beyond the ordinary torso intercept line. Only contact with
            // the second weapon can grant a parry on the high crossing.
            lift(hz,path==Lift::Steel?Lift::WideLine:path,true,1,firstQueryOnly);
            const float contactZ=path==Lift::Steel?143.f:123.f;
            native.eligibility=1;native.unblockable=true;native.unparryable=false;
            const auto end=uptime,dt=u64(llround(1000./hz));
            const auto pose=adultGuard.hand;
            const auto tick=g_simTicks.load();
            uptime-=dt;--g_simTicks;
            adultGuard.hand=adultGuard.trail[(adultGuard.cursor+9)%10];
            queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));
            mounted::equip(key,32.f,55.f,123.f,true,119.49f+(inbound?.42f*dt:0),contactZ);
            const auto w=adultIntercept(reg[0],key,uptime);
            check(!w.held,"parked offhand is not a guard");
            uptime=end;g_simTicks=tick;adultGuard.hand=pose;
            mounted::equip(key,32.f,55.f,123.f,true,119.49f,contactZ);
            const int result=ask(0,key);
            const auto witness=adultIntercept(reg[0],key,uptime);
            check(witness.held==inbound,"proven offhand crossing on successive polls only");
            if (result!=((path==Lift::Steel && inbound)?10:0))
                std::fprintf(stderr,"Hz %d path %d inbound %d got %d measured %d held %d gap %.2f\n",
                    hz,(int)path,(int)inbound,result,int(witness.measured),int(witness.held),witness.gapCm);
            check(result==((path==Lift::Steel && inbound)?10:0),
                "real secondary sword, no static parry, no activation on head-only movement");
        }
    }
    mounted::active=false;
    mounted::redirects();
    mounted::active=false;
    std::memset(enemies[0],0,sizeof enemies[0]);
    std::memset(ai[0],0,sizeof ai[0]);std::memset(comps[0],0,sizeof comps[0]);install();
    qpcOffset=-25000;
    if(errors==prior)std::printf("PASS %d mounted spear and paired sword checks at 16 rates (20-240 Hz)\n",checks-before);
}
