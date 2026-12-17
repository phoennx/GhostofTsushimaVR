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
