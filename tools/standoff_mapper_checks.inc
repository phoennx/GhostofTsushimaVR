// Runs in a dedicated offline QuickTest process. No headset or game session is started.
static bool stQuestStandoffInput() {
    namespace mth = swd::mth;
    static GvShared shared; S=&shared;
    static u64 time=100000; vrin::nowMs=[]()->u64{return time;};
    vrin::cfg=vrin::Cfg{};
    for(int i=0;i<vrin::C_N;++i)vrin::cfg.out[i]=vrin::parseOut(vrin::kCtl[i].def);
    strcpy(shared.inProfile[0],"/interaction_profiles/oculus/touch_controller");
    strcpy(shared.inProfile[1],shared.inProfile[0]);
    shared.inActive=shared.poseValid=1;shared.head.p[1]=1.6f;shared.head.q[3]=1;
    for(auto &hand:shared.hand){hand.poseValid=7;hand.grip.p[1]=.85f;hand.grip.q[3]=1;}
    vrin::kickFirst=false;vrin::bowOn=0;g_jinMode=1;g_playFlat=false;g_flatRender=0;
    alignas(16) u8 device[0x140]{};
    using namespace native_touch_pad;
    const Native native{reinterpret_cast<Native::Advance>(g_base+advanceRva()),
                        reinterpret_cast<Native::Button>(g_base+buttonRva()),
                        reinterpret_cast<Native::Axis>(g_base+axisRva())};
    u32 packet=0; int failures=0;
    auto check=[&](bool ok,const char *name){logf("STANDOFF CHECK %s: %s",name,ok?"PASS":"FAIL");failures+=!ok;};
    auto poll=[&](u64 dt,float trigger,bool gameReads=true,bool flat=false) {
        time+=dt;++shared.inSamples;shared.hand[0].trigger=trigger;
        XINPUT_GAMEPAD pad{};vrin::build(pad,flat);
        if(gameReads)native_touch_pad::deliver(device,native,++packet,pad,false);
        return pad.wButtons;
    };
    auto up=[&](){return native_touch_pad::read<u32>(device+stateOffset);};
    const u32 blocked=vrin::XB_X|vrin::XB_Y|vrin::OX_RT|vrin::OX_LT|vrin::XB_BACK|vrin::XB_UP;
    poll(10,0);poll(20,1,false);
    const auto shortTap=poll(20,0);
    check((shortTap&vrin::XB_UP) && (up()&2) && !(shortTap&vrin::XB_BACK),"brief tap reaches the native game reader after a secondary poll");
    check(!(poll(130,0)&vrin::XB_UP) && (up()&1),"native challenge releases once");
    check((poll(20,0)&vrin::XB_BACK)!=0,"short-tap Focus follows challenge");
    poll(300,0);
    vrin::blockByKatana=1;
#ifdef GOTVR_STANDOFF_BASELINE
    vrin::blockMask=blocked;
#else
    vrin::blockMask=blocked|vrin::standoffAtSheathedHilt;
#endif
    shared.hand[1].squeeze=1;shared.hand[1].trigger=1;
    const auto rightHilt=poll(20,1);
    check((rightHilt&vrin::XB_UP) && (up()&2) && !(rightHilt&vrin::XB_Y),"left trigger with sheathed hilt held in right hand");
    check(!(poll(240,1)&(vrin::XB_UP|vrin::XB_BACK)),"held hilt keeps native attack and Focus masks");
    poll(20,0);shared.hand[1].squeeze=shared.hand[1].trigger=0;
    vrin::blockMask=blocked;
    check(!(poll(30,1)&vrin::XB_UP),"drawn adult katana retains input ownership");
    poll(20,0);vrin::blockByKatana=0;
    check(!(poll(30,1)&vrin::XB_UP),"wooden training sword retains input ownership");
    poll(20,0);vrin::blockMask=0;g_onSheathNow=1;
    check(!(poll(30,1)&vrin::XB_UP),"left hand holding sheath cannot challenge");
    poll(20,0);g_onSheathNow=0;vrin::thrHeld[0]=1;
    check(!(poll(30,1)&vrin::XB_UP),"left hand holding a throwable cannot challenge");
    poll(20,0);vrin::thrHeld[0]=0;vrin::bowHeld=1;
    check(!(poll(30,1)&vrin::XB_UP),"left hand holding bow cannot challenge");
    poll(20,0);vrin::bowHeld=0;shared.hand[0].grip.p[1]=1.6f;
    check(!(poll(30,1)&vrin::XB_UP),"head gesture keeps its trigger");
    poll(20,0);shared.hand[0].grip.p[1]=.85f;poll(500,0);
    check((poll(30,1)&vrin::XB_UP)!=0,"fresh empty-hand trigger can challenge");
    g_jinMode=21;
    check(!(poll(20,0)&(vrin::XB_UP|vrin::XB_BACK)),"native acceptance consumes pending Focus and challenge");
    g_jinMode=1;poll(450,0);
    poll(20,1);poll(20,1,true,true);
    check(!(poll(25,1)&vrin::XB_UP),"menu-owned held trigger requires release");
    poll(300,0);
    // Keep the simulated actor transform inside the readable page, like a game heap actor.
    alignas(4096) static u8 hero[0x5000]{};fp::heroPtr=[]()->u8*{return hero;};
    cbt::gtr::jinMode=1;cbt::gtr::jinModeAt=time; const float triggers[2]{};
    auto swordTick=[&](bool hilt){mth::tick(sword::S_SHEATHED,sword::S_SHEATHED,hilt,0,triggers,time);};
    vrin::soTryAt=time;swordTick(false);
    check(!mth::soState,"a trigger alone cannot start a standoff");
    time+=7500;cbt::gtr::jinMode=21;cbt::gtr::jinModeAt=time;swordTick(true);
    check(mth::soState==1 && mth::soHolding,"delayed native standoff accepts physical hilt");
    const auto accepted=mth::nSo;swordTick(true);
    check(mth::nSo==accepted,"one native entry starts once");
    cbt::gtr::jinMode=16;cbt::gtr::jinModeAt=++time;swordTick(true);
    mth::tick(sword::S_DRAWN,sword::S_DRAWING,true,35,triggers,++time);
    check(mth::soReleased && !mth::soHolding,"native duel judges the physical draw");
    cbt::gtr::jinMode=1;cbt::gtr::jinModeAt=++time;swordTick(false);
    vrin::soTryAt=0;time+=10000;cbt::gtr::jinMode=21;cbt::gtr::jinModeAt=time;swordTick(false);
    check(mth::soState==1,"story standoff without trigger routes to the hilt");
    return failures==0;
}
