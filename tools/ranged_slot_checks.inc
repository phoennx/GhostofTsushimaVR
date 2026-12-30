// Test the real mapper and game-thread observation in an offline DLL. A
// dummy hero owns slot 13 and a replaceable hand attachment as in the report.
static bool stRangedSlot(){
    using namespace vrin;
    static GvShared fake;
    static u64 tm;
    tm=7200000;
    const auto oldShared=S;const auto oldClock=nowMs;const auto oldCfg=cfg;
    const auto oldBase=g_base;const bool oldXf=thrk::xfOk;
    const int wasMode=g_jinMode.exchange(1),wasGame=g_gameCamView.exchange(0);
    const int activity=g_activityMode.exchange(0),wasUi=ui::mode.exchange(ui::M_HUD);
    const bool wasFlat=g_playFlat,render=g_flatRender.exchange(false),menu=ui::flatNow.exchange(false);
    g_playFlat=false;g_base=nullptr;thrk::xfOk=false;
    memset(&fake,0,sizeof fake); S=&fake; nowMs=[]()->u64{return tm;}; cfg=Cfg{};
    for(int c=0;c<C_N;++c)cfg.out[c]=parseOut(kCtl[c].def);
    fake.poseValid=1; fake.head.q[3]=1; fake.head.p[1]=1.6f; fake.inSamples=371000;
    for(auto &h:fake.hand){h.poseValid=21;h.grip.q[3]=1;h.grip.p[1]=.9f;h.grip.p[2]=-.35f;}
    fake.inActive=1;
    bowOn=thrOn=gwOn=1;bowAllowed=bowUnlocked=thrAllowed=thrLeftFree=thrKatanaFree=1;
    bowSys={};thrSys={};bowHeld=bowLong=blowgunOn=0;gwHeldKind=0;thrHeld[0]=thrHeld[1]=0;
    loadBowAt=loadBowLazy=gwAt=0;gwGameSel=0;gwL2Until=0;gwSel=0;gwSelBusy=0;
    forceMask=0;forceUntil=0;blockMask=0;gwThrowSel=false;gwAimHold=1;
    for(int k=0;k<ammo::N_ITEMS;++k){invCnt[k]=0;invCap[k]=0;}
    invCap[13]=invCnt[13]=2;bowArrows=3;
    for(auto &p:thrPr)p={};
    alignas(16) u8 hero[0x800]{},gear[0x600]{},def[0x380]{},marker[0x600]{},other[0x380]{};
    auto own=[&](u8 *e,u8 *d,int slot,int j){
        *(u64*)e=gwr::VT_GADGET;*(u8**)(e+0x28)=d;*(u8**)(e+0x38)=hero;
        *(int*)(d+0x330)=slot;*(int*)(e+0xF0)=j;
    };
    own(marker,other,13,5);own(gear,def,12,639);
    *(u8**)(hero+0x2C8)=marker;
    auto &link=*(u8**)(marker+0x40);
    link=gear;
    bool ok=true;
    auto check=[&](bool test,const char *name){
        if(!test)logf("RANGED CHECK FAIL: %s",name);
        ok&=test;
    };
    // LOCAL y=0 maps to eye height. Feed an old zero-range release
    // through the real bridge as well as the preview/native exemptions.
    {
        const float u=g_cfg.unitsPerM;
        const float o[3]={100,300,1.69f*u},x[3]={100+u,300,o[2]},
                    y[3]={100,300,o[2]+u},z[3]={100,300+u,o[2]};
        wmap::set(o,x,y,z);
        const float root[3]={100,300,0},hand[3]={100,300,1.5f*u};
        const float dir[3]={0,-.96f,-.28f};
        float point[3]={};
        GwRelease release{};
        release.speed=9.1f;
        for (int k : {GW_POWDER,GW_FIRE,GW_CHIME}) {
            release.kind=k;
            check(bowaim::manualLanding(release,hand,root,dir,point) &&
                  fabsf(point[2])<.001f && point[1]<300-2*u && fabsf(point[0]-100)<.001f,
                  "manual toss cannot aim above a below-eye hand");
        }
        release.preview=true;release.land[2]=-6;
        check(bowaim::manualLanding(release,hand,root,dir,point) &&
              fabsf(point[1]-(300-6*u))<.01f && fabsf(point[2]-o[2])<.01f,
              "preview point stays exact");
        release.assisted=true;
        check(!bowaim::manualLanding(release,hand,root,dir,point),"game arc stays native");
    }
    // Reconstruct the live world-point solver, including its use of
    // 3D range rather than ground range, and check the launch vector.
    // Only checking the target lets a nose dive pass as a high lob.
    {
        const float u=g_cfg.unitsPerM;
        const float hand[]={30*u,-70*u,2.11f*u,1.f};
        const float native=18.5f*u;
        for (int kind : {GW_POWDER,GW_CHIME,GW_FIRE}) {
            for (float up : {-.9f,-.42f,-.1f,0.f,.21f,.83f,1.f}) {
                thr::Out o{};o.kind=thr::GADGET;o.threw=true;o.speed=9.2f;
                o.from[1]=-.2f;
                o.dir[0]=0; o.dir[1]=up; o.dir[2]=-sqrtf(1-up*up);
                thr::Cfg c{};c.floorY=-2.31f;
                preparePouch(o,c,12.6f,kind,false);
                check(fabsf(thr::len3(o.dir)-1)<.0001f && o.dir[0]==0,"loft keeps speed and bearing");
                if (up<=-.42f || up>=.6f) check(o.dir[1]==up,"deliberate high and down unchanged");
                if (up>=-.1f && up<=.21f) check(o.dir[1]>.1f,"forward toss retains lift");
                const float dir[]={o.dir[0],o.dir[2],o.dir[1]};
                for(float g:{9.81f,12.6f,16.f}) {
                    alignas(16) u8 point[0x180]{};
                    *(int*)(point+0x30)=2; *(int*)(point+0x154)=-1;
                    *(float*)(point+0x5c)=1.f;
                    GwRelease r{}; r.speed=o.speed; r.kind=kind;
                    bowaim::ThrowScope p{};p.target=point;
                    p.physical=bowaim::planPouch(p,r,dir,0);
                    check(p.physical,"free pouch owns trajectory");
                    check(bowaim::pouchSolveSpeed(p,native,-g*u,hand,point)==native,"unverified origin exempt");
                    p.placed=true;
                    const float rate=bowaim::pouchSolveSpeed(p,native,-g*u,hand,point);
                    const auto to=(const float*)(point+0x50);
                    const float t=thr::dist3(to,hand)/rate;
                    check(t>0.f && fabsf(t-p.seconds)<.0001f && to[3]==1.f &&
                          to[2]==0 && *(int*)(point+0x154)==-1,"target and solve time");
                    for(int k=0;k<3;++k){
                        const float v=(to[k]-hand[k])/t/u + (k==2 ? .5f*g*t : 0.f);
                        check(fabsf(v-dir[k]*o.speed)<.002f,"launch follows controller");
                    }
                    if(up==.83f)check(t>1.f,"recorded high throw stays airborne");
                    check(bowaim::pouchSolveSpeed(p,native,0,hand,point)==native,"no gravity fallback");
                    *(int*)(point+0x154)=0;
                    check(bowaim::pouchSolveSpeed(p,native,-g*u,hand,point)==native,"timed target exempt");
                    r.preview=true;
                    check(!bowaim::planPouch(p,r,dir,0),"mod preview exempt");
                    r.preview=false;r.assisted=true;
                    check(!bowaim::planPouch(p,r,dir,0),"native arc exempt");
                }
            }
        }
        for (int k : {GW_NONE,GW_STICKY,GW_SMOKE,GW_POWDER,GW_CHIME,GW_FIRE}) {
            for(int guide=0;guide<3;++guide) {
                thr::Out o{};o.kind=thr::GADGET;o.threw=true;o.speed=7.f;
                o.usedArc=guide==1;o.targetId=guide==2?1:-1;
                preparePouch(o,thr::Cfg{},12.6f,k,guide==0);
                check(o.dir[1]==0 && o.dir[2]==-1.f,"guided and explicit target aim preserved");
            }
            if(k<GW_POWDER) {
                thr::Out o{};o.kind=thr::GADGET;o.threw=true;o.speed=7.f;
                preparePouch(o,thr::Cfg{},12.6f,k,false);
                check(o.dir[1]==0 && o.dir[2]==-1.f,"quick items exempt");
            }
        }
        logf("RANGED CHECK: free throw launch velocity and guided exclusions: %s",ok?"PASS":"FAIL");
    }
    auto read=[&](){return gwr::inspectRanged(hero,12);};
    check(read().seen==ranged_slot::Seen::ThrowHand && read().item==gear,"slot 12 plus marker 13");
    *(u8**)(gear+0x38)=marker;
    check(read().item==nullptr,"foreign owner");
    *(u8**)(gear+0x38)=hero;*(u8**)(gear+0x40)=marker;
    check(!read().item,"bad list");*(u8**)(gear+0x40)=nullptr;
    // A normal hero can have many more children than equipped gadgets.
    // A match at either end must survive the complete ownership scan.
    alignas(16) static u8 nodes[362][0x48]{};
    for(unsigned i=0;i<362;++i)*(u8**)(nodes[i]+0x40)=i<361?nodes[i+1]:gear;
    link=nodes[0];
    check(read().item==gear && read().children==364,"long list late match");
    *(u8**)(nodes[361]+0x40)=nullptr;
    link=gear;*(u8**)(gear+0x40)=nodes[0];
    check(read().item==gear && read().children==364,"long list early match");
    *(u8**)(nodes[361]+0x40)=nodes[191];
    check(!read().item,"corrupt tail after match");
    *(u8**)(gear+0x40)=nullptr;*(u8**)(nodes[361]+0x40)=gear;
    link=nodes[0];
    gwr::AimAnchor arc;
    const u64 gripId=arc.key(2,0,GW_POWDER);
    arc.placed(gear,gripId,55);arc.placed(gear,gripId,55);
    check(!arc.ready.load(),"fresh aim waits for simulation not another eye");
    arc.placed(gear,gripId,56);
    check(arc.ready.load()==gripId && arc.ready.load()!=arc.key(3,0,GW_POWDER)
        && arc.ready.load()!=arc.key(2,1,GW_POWDER) && arc.ready.load()!=arc.key(2,0,GW_CHIME),
        "preview belongs to this grip, hand, item");
    arc.placed(marker,gripId,57);check(!arc.ready.load(),"new entity needs new anchor");
    arc.placed(marker,gripId,58);arc.clear();
    check(!arc.ready.load(),"hand tracking loss retires aim");
    auto poll=[&](bool grip){
        tm+=16;
        gvWriteBegin(&fake.inSeq);
        fake.hand[0].squeeze=grip?1.f:0.f;
        ++fake.inSamples;fake.displayTime=fake.inTime=(int64_t)tm*1000000;
        gvWriteEnd(&fake.inSeq);invAt=tm;
        XINPUT_GAMEPAD g{};build(g,false);
        gwr::heldTick(hero);
        return g;
    };
    auto &l=fake.hand[0].grip.p;
    l[0]=-.17f;l[1]=1.52f;l[2]=.10f;
    for(int t=0;t<8;t++)poll(false);
    for(int take=0;take<8;++take){
        own(gear,def,12,639);gwGameSel=0;
        bool down=false,valid=true;
        int n=0,target=1+take%3;
        for(int i=0;i<155;++i){
            auto g=poll(true);
            bool now=(g.wButtons&XB_UP)!=0;
            if(now&&!down && ++n==target)own(gear,def,10,639);
            if(now)valid &= g.bLeftTrigger==255 && !g.bRightTrigger && !(g.wButtons&(XB_DOWN|XB_RIGHT|XB_LEFT));
            down=now;
        }
        if(n!=target || !bowHeld.load() || !valid || gwGameSel)
            logf("RANGED TEST: grip %d, held %d, presses %d/%d, valid %d cache %d",take,bowHeld.load(),n,target,valid,gwGameSel);
        check(n==target && bowHeld.load() && valid && gwGameSel==0,"restore after unsolicited scene switch");
        for(int i=0;i<10;i++)poll(false);
        check(!bowHeld.load() && !rangedChannel.active(tm),"release");
    }
    for(int i=0;i<40;++i)check((poll(true).wButtons&15)==0,"native bow stays equipped");
    for(int i=0;i<8;++i)poll(false);
    loadBowLazy=1; own(gear,def,11,639);
    for(int i=0;i<5;++i)poll(true);
    for(int i=0;i<10;++i)poll(false);
    check(rangedLoadPending,"short grip cannot lose restore-on-load");
    int selected=0;bool selecting=false;
    for(int i=0;i<70;++i){
        auto g=poll(true);const bool now=(g.wButtons&XB_UP)!=0;
        if(now&&!selecting){++selected;own(gear,def,10,639);}
        selecting=now;
    }
    check(selected==1 && !rangedLoadPending,"saved subtype restored exactly once");
    for(int i=0;i<10;++i)poll(false);
    // Exercise the delivered XInput state, including writers after the bow block.
    // The game treats RT going up with LT held as a shot. Count that edge
    // independently of the mod's reported shots and ammo payment requests.
    {
        // Exercise both tip lengths and both sides of a new player's rig.
        // The same material point on the string must follow the moving tip.
        for(float s:{.1f,1.f,1.6f})for(float z:{-73.4f,73.4f,117.f}){
            const float pivot[3]={.6f*s,0,z<0?-8.f*s:8.f*s};
            float tip[16]{},mid[16]{},newTip[16]{},str[16]{};
            for(float *m:{tip,mid}){m[0]=m[5]=m[10]=m[15]=1;m[12]=-22.3f*s;}
            tip[14]=z*s;
            bool fitted=true;
            for(int i=0;i<=70;++i){
                const float n[3]={(-22.3f-i*.8f)*s,.04f*i*s,.05f*i*s};
                float end[3],rot[9];
                fitted &= fp::bstr::liveTip(pivot,tip+12,mid+12,n,end,rot) &&
                    fp::bstr::bendTo(mid,end,n,str,tip+12) &&
                    fp::bstr::rigidWith(tip,mid,str,newTip) &&
                    bowprop::d3(newTip+12,end)<.001f*s &&
                    bowprop::d3(str+12,n)<.001f*s &&
                    fabsf(bowprop::d3(newTip+12,str+12)-fabsf(z*s))<.001f*s;
            }
            check(fitted,"uncalibrated draw carries both string endpoints without stretch or a wedge");
        }
        {
            alignas(16) u8 arrow[0x660]{},data[0x360]{},point[4]{};
            *(u8**)(arrow+0x28)=data; *(u8**)(arrow+0x5a0)=hero;
            *(float*)(data+0x348)=13000.f;
            auto &speed=*(float*)(arrow+0x650);
            bowaim::ArrowSolve solve{arrow,hero,point};
            for(float x:{5000.f,5400.f,7600.f,13000.f,15500.f}) {
                speed=x;
                check(solve.base(x,point)==fmaxf(13000.f,x) && solve.base(x,other)==x &&
                      solve.base(x+7.f,point)==x+7.f && speed==x,"translate only the requested native speed of this released arrow");
            }
            speed=5400.f;*(u8**)(arrow+0x5a0)=gear;
            check(solve.base(speed,point)==speed,"other archer unchanged");
        }
        const bool wasReady=releaseSolveReady.exchange(true);
        const auto oldBow=bowCfg;
        const auto oldLearn=arrowL;
        const auto oldPad=vrin::last;
        const auto oldPacket=vrin::packet;
        const int oldVis=bowVisOk.exchange(0),oldLimb=bowLimbOk.exchange(0);
        const bool oldRelative=g_gripRelative;
        const auto oldFist=cfg.fistOff;
        g_gripRelative=false;cfg.fistOff=0;
        bowCfg=bow::Cfg{};arrowL.forget();
        bowShotAt=bowGameShotAt=gameArrowAwayAt=gameArrowRestAt=0;
        auto shots=nBowShots.load();
        auto &right=fake.hand[1];
        auto &r=right.grip.p;
        for(auto &h:fake.hand){h.poseValid=31;h.aim.q[3]=1;}
        bool lastRT=false,connected=true;
        int releases=0;
        auto packet=[&](bool fresh=true){
            tm+=fresh?16:4;
            if(fresh){
                gvWriteBegin(&fake.inSeq);
                for(auto &h:fake.hand)memcpy(h.aim.p,h.grip.p,sizeof h.grip.p);
                ++fake.inSamples;
                fake.displayTime=fake.inTime+=16000000;
                gvWriteEnd(&fake.inSeq);invAt=tm;
            }
            XS p{};
            connected &= padImpl(0,(u8*)&p,false);
            gwr::heldTick(hero);
            const bool rt=p.g.bRightTrigger>=128;
            if(lastRT && !rt && p.g.bLeftTrigger>=128)++releases;
            lastRT=rt;
            return p;
        };
        auto takeArrow=[&](bool reloading=false){
            r[0]=.17f;r[1]=1.52f;r[2]=.10f;
            right.squeeze=0;packet();
            // Separate attempts so an unintended release cannot mask the
            // next failure by forcing its draw to wait for a simulated reload.
            if(!reloading){
                check(!releases && nBowShots.load()==shots,"opening an empty hand never fires");
                releases=0;shots=nBowShots.load();arrowL.forget();bowShotAt=0;
            }
            right.squeeze=1;packet();
            check(bowArrowSt.load()==bow::A_HAND,"arrow taken on a fresh shoulder grip");
            r[0]=0;r[1]=l[1];r[2]=l[2]+.20f;
            const auto p=packet();
            const auto pose=readBowPose();
            check(pose.arrowState==bow::A_NOCKED && pose.nockedAt && pose.nockedAt==bowNockedAt.load() &&
                  p.g.bLeftTrigger==255 && !p.g.bRightTrigger,"nock keeps aim alone");
        };
        auto pull=[&](float fraction,int frames=1){
            r[2]=l[2]+.20f+fraction*bowCfg.drawM;
            XS p{};
            for(int i=0;i<frames;++i)p=packet();
            return p;
        };
        auto relax=[&](XS p,bool redraw=false){
            const u64 start=bowNockedAt.load();
            bool clean=!bowCancelAt.load();
            // Watch every sample, including the original two cancel phases
            // and the 250 ms window in which re-draws used to be lost.
            for(int i=0;i<25;++i){
                if(i)p=redraw?pull(.36f):packet();
                clean &= bowHeld.load() && readBowPose().nockedAt==start && !readBowPose().cancelAt &&
                         p.g.bLeftTrigger==255 && !p.g.bRightTrigger &&
                         !bowPress.active && !bowCancel.phase &&
                         drawnInput==(redraw && bowSys.latched?ArmedRange::Ready:ArmedRange::None);
            }
            check(clean && !releases && nBowShots.load()==shots && !bowShotAt.load() &&
                  !arrowL.shotAt,"relax and re-draw never lower aim, arm native RT or spend the arrow");
            return p;
        };
        fake.hand[0].squeeze=1;packet();
        l[0]=0;l[1]=1.6f;l[2]=-.68f;
        for(int i=0;i<12;++i)packet();
        // Only passing back through the quiver with a free arrow returns it.
        // Unseating under the same grip must not manufacture another pickup.
        takeArrow();
        const auto pickup=bowArrowTakenAt.load();
        r[0]=.24f;
        for(int i=0;i<10;++i)packet();
        const auto carried=readBowPose();
        check(carried.arrowState==bow::A_HAND && bowArrowTakenAt.load()==pickup &&
              !carried.nockedAt && !lastRT && !releases,"pull-off keeps the original arrow in hand");
        r[0]=.17f;r[1]=1.52f;r[2]=.10f;packet();
        for(int i=0;i<45;++i)packet(false);
        check(bowArrowSt.load()==bow::A_HAND,"duplicate reads cannot return an arrow to the quiver");
        for(int i=0;i<18;++i)packet();
        check(bowArrowSt.load()==bow::A_NONE && bowHeld.load() && !lastRT && !releases &&
              !arrowL.shotAt,"deliberate quiver return does not reacquire or fire");
        takeArrow();
        auto p=pull(.52f);
        const float firstDraw=bowDraw.load();
        bool stable=firstDraw>0 && firstDraw<bowCfg.fireMin && !p.g.bRightTrigger;
        for(int i=0;i<16;++i){
            const auto repeat=packet(false);
            stable &= repeat.packet==p.packet && bowDraw.load()==firstDraw && !repeat.g.bRightTrigger;
        }
        check(stable,"duplicate reads cannot tension the string or start a native draw");
        p=pull(.52f,20);
        check(p.g.bLeftTrigger==255 && !p.g.bRightTrigger && drawnInput==ArmedRange::Ready,
              "tracked string tension keeps native aim alone until a real release");
        // An inactive squeeze action or untracked grip can report zero even
        // with the hand closed. Keep the same arrow through reacquisition.
        for(unsigned missing:{16u,4u}){
            const float held=bowDraw.load();
            const auto taken=bowArrowTakenAt.load();
            bool uninterrupted=true;
            for(int i=0;i<4;++i){
                right.poseValid=i<3?(31u & ~missing):31u;
                right.squeeze=i<3?0.f:1.f;
                p=packet();
                uninterrupted &= p.g.bLeftTrigger==255 && !p.g.bRightTrigger &&
                                 drawnInput==ArmedRange::Ready && bowDraw.load()==held;
            }
            check(uninterrupted && !releases && nBowShots.load()==shots && !arrowL.shotAt &&
                  readBowPose().arrowState==bow::A_NOCKED && bowArrowTakenAt.load()==taken,
                  "temporary loss of squeeze or grip tracking and a re-grip never release the arrow");
        }
        fake.hand[0].buttons=GV_BTN_SECONDARY;
        p=pull(.39f);fake.hand[0].buttons=0;
        check(!bowLong.load() && !(p.g.wButtons&15) && drawnInput==ArmedRange::Ready && !p.g.bRightTrigger,
              "no bow switch or drop of the draw while nocked");
        p=pull(.09f);
        for(int i=0;i<16;++i)p=packet(false);
        check(p.g.bLeftTrigger==255 && !p.g.bRightTrigger && drawnInput==ArmedRange::Ready && !bowCancelAt.load(),
              "a repeated soft sample cannot satisfy the let-down dwell");
        pull(.06f);pull(.07f);
        // Physical trigger buttons cannot override let-down.
        fake.hand[0].trigger=right.trigger=1;
        relax(pull(.052f));
        check(bowArrowSt.load()==bow::A_NOCKED,"controlled let-down keeps the same arrow");
        right.squeeze=0;p=packet();
        check(!releases && !arrowL.shotAt && !bowShotAt.load() && bowArrowSt.load()==bow::A_NONE,
              "opening at five percent after easing cannot loose a weak arrow");
        takeArrow();
        pull(.36f,18);
        right.squeeze=0;
        relax(pull(.052f)); // The release and return to near brace arrive together.
        check(bowArrowSt.load()==bow::A_NONE,"soft release drops the arrow without a shot");
        fake.hand[0].trigger=right.trigger=0;
        // Against the .285 input sequence the bow and arrow disappear in
        // precisely these troughs. Include the active draw -> carry -> reseat.
        takeArrow();
        const auto nockTime=bowNockedAt.load();
        bool continuous=true;
        for(float d:{.05f,.07f,.07f,.05f,.13f,.35f,.03f,0.f,0.f,0.f,.25f,.49f,.40f,.05f,0.f,0.f,0.f}) {
            for(int i=0;i<16;++i){
                p=pull(d);
                continuous &= p.g.bLeftTrigger==255 && !p.g.bRightTrigger && !bowCancel.phase &&
                    readBowPose().arrowState==bow::A_NOCKED && readBowPose().nockedAt==nockTime;
            }
        }
        check(continuous && !releases,"recorded repeated draw and let-down has no single-frame holster");
        r[0]=.29f;
        for(int i=0;i<22;++i) {p=packet();continuous &= p.g.bLeftTrigger==255 && !p.g.bRightTrigger;}
        check(continuous && bowArrowSt.load()==bow::A_HAND,"arrow stays with hand while being pulled free");
        r[0]=0;p=pull(0,3);
        check(bowArrowSt.load()==bow::A_NOCKED,"re-seat with the same grip after easing off");
        for(int i=0;i<410;++i){
            p=pull(.91f);
            continuous &= p.g.bLeftTrigger==255 && !p.g.bRightTrigger;
        }
        check(continuous && !releases && drawnInput==ArmedRange::Ready,"extended draw never arms a native timeout shot");
        pull(.04f,6);r[0]=.29f;
        for(int i=0;i<16;++i) {p=packet();continuous &= p.g.bLeftTrigger==255 && !p.g.bRightTrigger;}
        check(continuous && !releases && bowArrowSt.load()==bow::A_HAND,"long draw lets down and peels without firing");
        // A freshly observed replacement on joint 639 used to clear RT
        // inside restoreShoulder even when the game was still aiming.
        takeArrow();
        p=pull(.52f,20);
        check(!p.g.bRightTrigger && drawnInput==ArmedRange::Ready,"armed before a late item switch");
        own(gear,def,12,639);packet(); // The pose observer publishes THROW after this poll.
        bool ordered=true;
        for(int i=0;i<8;++i){
            p=packet();
            ordered &= !p.g.bRightTrigger && !bowPress.active && !bowCancel.phase &&
                       drawnInput==ArmedRange::None;
        }
        own(gear,def,10,639);right.squeeze=0;
        for(int i=0;i<20;++i)p=packet();
        check(ordered && !releases && bowHeld.load() && p.g.bLeftTrigger==255 && !p.g.bRightTrigger &&
              nBowShots.load()==shots && !arrowL.shotAt,"slot replacement cancels before selecting and consumes no shot");
        takeArrow();
        pull(.36f,18);
        const auto nock=bowNockedAt.load();
        p=relax(pull(.04f,4),true);
        const float power=bowDraw.load();
        check(!p.g.bRightTrigger && power>.35f && power<.37f && readBowPose().nockedAt==nock,
              "same arrow ready after a let-down and immediate re-draw");
        const float heldX=l[0];
        float savedDirection[3];
        for(int k=0;k<3;++k)savedDirection[k]=bowAim[k].load();
        right.squeeze=0;right.trigger=1;p=packet();
        check(p.g.bLeftTrigger==255 && p.g.bRightTrigger==255 && bowPress.active &&
              !releases && !arrowL.shotAt && nBowShots.load()==shots,"only a deliberate release presses native RT");
        l[0]+=.20f;
        const bool sameRead=packet(false).g.bRightTrigger==255;
        for(int i=0;i<3;++i)p=packet();
        bool kept=sameRead && bowReleaseHand[0].load()==heldX;
        for(int k=0;k<3;++k)kept &= bowShotDir[k].load()==savedDirection[k];
        check(kept && bowReleaseAt.load()==tm,"shot uses the original aimed ray, unrelated hand motion cannot move it");
        l[0]=heldX;
        check(p.g.bLeftTrigger==255 && !p.g.bRightTrigger && releases==1 &&
              nBowShots.load()==shots+1 && bowShotAt.load()==tm && arrowL.shotAt==tm &&
              bowShotDraw.load()==power && bowArrowSt.load()==bow::A_NONE,
              "valid release owns RT even with the controller trigger down and preserves draw power");
        right.trigger=0;takeArrow(true);
        p=pull(.70f,25);
        check(!p.g.bRightTrigger && drawnInput==ArmedRange::None && releases==1,
              "a fast second draw waits for the game's arrow");
        gameArrowAwayAt=tm;packet();gameArrowRestAt=tm;p=packet();
        check(p.g.bLeftTrigger==255 && !p.g.bRightTrigger && drawnInput==ArmedRange::Ready,
              "the same draw resumes once the native arrow returns");
        right.squeeze=0;p=packet();packet(false);
        for(int i=0;i<3;++i)p=packet();
        check(connected && p.g.bLeftTrigger==255 && !p.g.bRightTrigger &&
              releases==2 && nBowShots.load()==shots+2,"one native release per shot across reload");
        fake.hand[0].squeeze=0;packet();
        check(!bowHeld.load() && !readBowPose().cancelAt,"putting the bow away retires the cancel pose");
        // Owner, .289: a direction stuck on letting go of the BOW ITSELF, after
        // holding it or after shooting. The stick passed to the game must be
        // the present stick in that very sample, whatever the bow was doing.
        {
            auto &stick=fake.hand[0].stick;
            enum {JustHeld,StringBack,Shot,StringOnly,BowCases};
            for(int how=0;how<BowCases;++how)for(int after=0;after<3;++after){
                stick[0]=stick[1]=0;right.squeeze=0;fake.hand[0].squeeze=0;
                l[0]=-.17f;l[1]=1.52f;l[2]=.10f;r[0]=.3f;r[1]=1.f;r[2]=-.3f;
                for(int i=0;i<70;++i)packet();
                releases=0;shots=nBowShots.load();arrowL.forget();
                bowShotAt=bowGameShotAt=gameArrowAwayAt=gameArrowRestAt=0;
                fake.hand[0].squeeze=1;packet();
                l[0]=0;l[1]=1.6f;l[2]=-.68f;
                stick[0]=.35f;stick[1]=.85f;
                for(int i=0;i<12;++i)p=packet();
                check(bowHeld.load() && (p.g.sThumbLX || p.g.sThumbLY),"walking with the bow up");
                if(how!=JustHeld){takeArrow(true);p=pull(.60f,20);check(drawnInput==ArmedRange::Ready,"string back before letting go");}
                if(how==Shot || how==StringOnly){right.squeeze=0;for(int i=0;i<6;++i)p=packet();check(releases==1,"shot before letting go");}
                const int x=p.g.sThumbLX,y=p.g.sThumbLY;
                // after 0: the stick released with the bow; 1: held through; 2: reversed
                if(after==0)stick[0]=stick[1]=0;else if(after==2){stick[0]=-.35f;stick[1]=-.85f;}
                if(how!=StringOnly)fake.hand[0].squeeze=0;
                bool right_way=true,trigger=false;
                for(int i=0;i<90;++i){
                    p=packet(i%4!=3);
                    const int wx=after==0?0:after==1?x:-x,wy=after==0?0:after==1?y:-y;
                    right_way&=abs(p.g.sThumbLX-wx)<=2 && abs(p.g.sThumbLY-wy)<=2 &&
                        abs(padOutLX.load()-wx)<=2 && abs(padOutLY.load()-wy)<=2 && (after==0?stickMag.load()==0:stickMag.load()>.5f);
                    trigger=p.g.bLeftTrigger!=0;
                }
                check(right_way,"letting go of the bow passes the present stick, never the old one");
                check(how==StringOnly?(bowHeld.load() && trigger):(!bowHeld.load() && !trigger),"only the bow hand lets go of the aim");
            }
            // The controllers lost with the stick pushed: the game gets no
            // stick, so nothing in the mod may still read it as held.
            stick[0]=.35f;stick[1]=.85f;packet();check(stickMag.load()>.5f && padOutLY.load(),"pushed before the loss");
            fake.inActive=0;tm+=16;{XINPUT_GAMEPAD lost{};build(lost,false);
            check(!lost.sThumbLX && !lost.sThumbLY && stickMag.load()==0 && !padOutLX.load() && !padOutLY.load(),"lost controllers leave no held stick");}
            fake.inActive=1;stick[0]=stick[1]=0;right.squeeze=0;fake.hand[0].squeeze=0;for(int i=0;i<70;++i)packet();
        }
        releaseSolveReady=wasReady;bowPress={};bowReleaseAt=0;
        bowCfg=oldBow;arrowL=oldLearn;bowVisOk=oldVis;bowLimbOk=oldLimb;g_gripRelative=oldRelative;cfg.fistOff=oldFist;
        vrin::last=oldPad;vrin::packet=oldPacket;
        bowShotAt=gameArrowAwayAt=gameArrowRestAt=0;
        for(auto &h:fake.hand)h.poseValid=21;
        r[0]=0;r[1]=.9f;r[2]=-.35f;
        logf("RANGED CHECK: native bow edges, duplicate samples, let-down and reload: %s",ok?"PASS":"FAIL");
    }
    l[0]=0;l[1]=1.0f;l[2]=.26f;link=nullptr;
    for(int i=0;i<6;++i)poll(false);
    bool left=false,b=false;
    for(int i=0;i<43;++i){
        auto g=poll(true);
        left|=(g.wButtons&XB_LEFT)!=0;
        b|=(g.wButtons&XB_B)!=0;
    }
    check(left && b && gwHeldKind==GW_POWDER && !gwr::heldE,"real pouch selection");
    own(gear,def,12,10);link=nodes[0];
    for(int i=0;i<10;++i)poll(true);
    check(gwr::heldE==gear && !rangedChannel.active(tm),"late real pouch model");
    own(marker,other,12,639);
    for(int i=0;i<9;++i)poll(true);
    check(gwr::heldE==marker,"new hand model wins over still-owned stowed copy");
    own(gear,def,10,639);own(marker,other,13,5);
    poll(true);check(!gwr::heldE,"model reused for bow");
    for(int i=0;i<9;++i)poll(false);
    check(!gwThrowSel && !gwSelPend && !gwL2Until,"idle after putting away");
    l[0]=-.17f;l[1]=1.52f;l[2]=.10f;
    for(int i=0;i<6;++i)poll(false);
    own(gear,def,12,639);
    gwAt=tm;GwRelease pending{};pending.at=tm;pending.seq=7819;pending.kind=GW_POWDER;
    rememberThrow(pending);bool blocked=true;
    for(int i=0;i<32;++i){auto g=poll(true);blocked&=!(g.wButtons&15) && !rangedChannel.active(tm);}
    check(blocked,"no restoration while releasing a real throw");
    finishThrow(0,pending.seq);bool resumed=false;
    for(int i=0;i<24;++i)resumed|=(poll(true).wButtons&XB_UP)!=0;
    check(resumed,"resume only when free");
    poll(false);gwAt=0;
    for(bool cycle:{false,true})for(int elapsed:{133,290,445,700}){
        for(auto& p:thrPr)p={};
        const u64 start=tm+2000;
        gwGameSel=GW_POWDER;gwAimHold=1;gwThrowSel=true;gwSelBusy=start+470;
        const int last=cycle?GW_POWDER+1:GW_POWDER;
        gwSelPend=cycle?last:0;
        thrPress(XB_LEFT,start+120,120);thrPress(XB_B,start+320,120);
        finishAimedSelection(start+elapsed,last);
        const u64 ready=start+(elapsed<470?470:elapsed)+(cycle?170:0);
        check(!gwSelPend&&gwGameSel==last&&gwL2Until==ready+600,"aimed selection order");
        for(u64 t=start;t<ready+320;t+=7){
            const auto mask=thrMask(t);
            check(bool(mask&OX_RT)==(t>=ready && t<ready+150),"only one release after selection");
            if(cycle && t>=ready-170 && t<ready-50)check(mask&gwInfo[last].face,"latest item selected");
        }
    }
    for(auto& p:thrPr)p={};
    gwSelBusy=gwL2Until=0;gwGameSel=0;
    S=oldShared;nowMs=oldClock;cfg=oldCfg;g_base=oldBase;thrk::xfOk=oldXf;
    g_jinMode=wasMode;g_gameCamView=wasGame;g_activityMode=activity;ui::mode=wasUi;
    g_playFlat=wasFlat;g_flatRender=render;ui::flatNow=menu;
    logf("RANGED CHECK: eight grips, attachment identity, late pouch, release: %s",ok?"PASS":"FAIL");
    return ok;
}
