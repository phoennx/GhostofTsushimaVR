// Loaded only in the two offline test DLLs.
static bool stScoutMapper() {
    static GvShared fake;
    memset(&fake,0,sizeof fake);
    const auto shared=S; const auto cfg=vrin::cfg; const auto clock=vrin::nowMs;
    static u64 tNow; tNow=1200000;
    S=&fake; vrin::nowMs=[]()->u64{return tNow;}; vrin::cfg=vrin::Cfg{};
    for(int c=0;c<vrin::C_N;++c)vrin::cfg.out[c]=vrin::parseOut(vrin::kCtl[c].def);
    fake.poseValid=1; fake.head.q[3]=1; fake.head.p[1]=1.6f; fake.inSamples=24000;
    for(auto &h:fake.hand){h.poseValid=5; h.grip.q[3]=1; h.grip.p[1]=.9f;}
    auto push=[&](auto f){gvWriteBegin(&fake.inSeq); f(); fake.inActive=1; ++fake.inSamples; gvWriteEnd(&fake.inSeq);};
    // Full marker -> controller -> gamepad path. A synthetic live UI
    // object remains at (0,0), where the piece builder skips it.
    const int oldMode=g_jinMode.exchange(7), act=g_activityMode.exchange(0);
    const int oldUi=ui::mode.exchange(ui::M_HUD), gc=g_gameCamView.exchange(0);
    const bool flat=g_flatRender.exchange(false), menu=ui::flatNow.exchange(false);
    const bool wasFlat=g_playFlat; g_playFlat=false;
    const int wasOn=wui::wOn; wui::wOn=0;
    const int wasLook=vrin::cfg.lookSteer; vrin::cfg.lookSteer=1;
    const u64 oldMarker=wui::assn::vtUiMarker, oldUse=vrin::lookUse.load(),
        oldSeen=vrin::observedScout.load(), oldSeq=vrin::lookConfirmSeq.load();
    const u64 oldKick=vrin::kickAt; const auto saveLast=vrin::last; const auto savePacket=vrin::packet;
    alignas(16) u8 marker[0x900]{}, target[0x200]{}, klass[0x30]{}, code[]={0xB8,14,0,0,0,0xC3};
    u64 identity=0;
    wui::assn::vtUiMarker=(u64)&identity; *(u64*)marker=wui::assn::vtUiMarker;
    *(u64*)(marker+0x7f8)=(u64)target; *(u64*)target=(u64)klass; *(u64*)(klass+0x20)=(u64)code;
    vrin::resetScoutUse(); wui::note(marker);
    bool pass=!vrin::scoutUse();
    // A generic use or invalid marker must keep the normal headset coverage.
    const float eye[4]={-.98f,.98f,.99f,-.99f};
    const float lens=1.f;
    const float coverage=render_policy::coverageFov(lens,eye,eye,1.f,6.f);
    pass &= coverage>2.f && scoutCameraFov(lens,coverage,false)==coverage;
    code[1]=6;code[2]=1; // CInvestigateTarget = 262
    g_jinMode=1; wui::note(marker);g_jinMode=7;pass &= !vrin::scoutUse();
    // Reproduce the sequence with the first objective 47 ms after entry.
    // A prompt alone previously left the 15 s challenge timer in control.
    const auto jm=cbt::gtr::jinMode.exchange(7); const auto jt=cbt::gtr::jinModeAt.exchange(tNow);
    const auto id=g_jinActId.exchange(0), at=g_jinActAt.exchange(0), stop=g_jinActStopAt.exchange(0);
    const auto anim=g_jinAct.exchange(nullptr);
    const auto mask=vrin::forceMask.load(); const auto until=vrin::forceUntil.load();
    const auto req=swd::resetReq.load(); const auto so=g_mythStandoff.load();
    const auto hd=g_mythHoldDraw.load(); const auto nh=g_mythNoHits.load();
    using namespace swd::mth;
    const int os=soState; const auto since=soSince, held=soHoldAt, rel=soRelAt, move=moveUntil;
    const bool oh=soHolding,orr=soReleased,ol=soLost,ost=soStruck,oseen=soSeen16;
    auto challenge=[&](bool paired,u32 input){
        soState=1; soSeen16=paired; soSince=tNow-1390; soHolding=true;
        vrin::forceMask=input; vrin::forceUntil=tNow+8000; moveUntil=0;
        g_mythStandoff=1; g_mythHoldDraw=1; g_mythNoHits=1; swd::resetReq=1;
    };
    challenge(false,vrin::XB_Y);
    scoutHandoff(tNow);
    pass &= !vrin::scoutUse() && soState==1 && g_mythStandoff.load() && swd::resetReq.load();
    tNow+=47; wui::note(marker); scoutHandoff(tNow);
    pass &= vrin::scoutUse() && !soState && !soSince && !g_mythStandoff.load() &&
            !swd::resetReq.load() && !g_mythHoldDraw.load() && !g_mythNoHits.load() &&
            vrin::forceUntil.load()==tNow;
    vrin::headYawOk=1; vrin::gameYawOk=1; vrin::gameYaw=0;vrin::gamePitch=0;
    vrin::headYawNow=31; vrin::headPitchNow=-9; vrin::kickAt=tNow+50;
    auto poll=[&](bool press) {
        tNow+=120;push([&]{fake.hand[0].stick[1]=1;fake.hand[1].buttons=press?GV_BTN_PRIMARY:0;});
        vrin::XS out{}; pass &= vrin::padImpl(0,(u8*)&out,false);
        return out.g;
    };
    auto one=poll(false);
    const bool first=!one.sThumbLY && one.sThumbRX<0 && one.sThumbRY<0 && !(one.wButtons&vrin::XB_A);
    auto confirm=poll(true);
    pass &= first && (confirm.wButtons&vrin::XB_A) && vrin::lookConfirmSeq.load()==oldSeq+1;
    // The engine approaches each requested angle. The state-3 return from
    // a confirmed point has no timeout, so sending stick input alone is
    // insufficient. Do not fake convergence or hold the pre-zoom value.
    const auto nearLens=[](float live,float request){return std::fabs(live-request)<.1f;};
    pass &= !nearLens(coverage,lens) && !nearLens(scoutCameraFov(.5f,coverage,false),lens);
    for(const float native:{.95f,.7f,.5f,.7f,.95f,lens})
        pass &= scoutCameraFov(native,coverage,false)==native;
    pass &= nearLens(scoutCameraFov(.5f,coverage,false),.5f) &&
            nearLens(scoutCameraFov(lens,coverage,false),lens) &&
            scoutCameraFov(lens,coverage,true)==coverage;
    for(const int activity:{scripted_activity::Cutscene,scripted_activity::Bamboo,
                            scripted_activity::Haiku,scripted_activity::Clash}){
        g_activityMode=activity;pass &= scoutCameraFov(lens,coverage,false)==coverage;
    }
    g_activityMode=scripted_activity::None;
    g_gameCamView=1;pass &= scoutCameraFov(lens,coverage,false)==coverage;g_gameCamView=0;
    // No further drawings for this use, look the other way without pausing.
    tNow+=8000; vrin::headYawNow=-40;vrin::headPitchNow=12;
    auto two=poll(false);const bool second=two.sThumbRX>0 && two.sThumbRY>0 && !(two.wButtons&vrin::XB_A);
    pass &= second && (poll(true).wButtons&vrin::XB_A) && vrin::lookConfirmSeq.load()==oldSeq+2;
    poll(false);vrin::resetScoutUse();pass &= !vrin::scoutUse() && !vrin::lookTgtAt.load();
    vrin::noteScout("stale marker",vrin::lookUse.load()-1);pass &= !vrin::scoutUse();
    pass &= scoutCameraFov(lens,coverage,false)==coverage;
    // Even with a marker for the same use, keep an actual paired challenge.
    challenge(true,vrin::XB_Y);wui::note(marker);scoutHandoff(tNow);
    pass &= soState==1 && g_mythStandoff.load() && vrin::forceUntil.load()>tNow &&
            scoutCameraFov(lens,coverage,false)==coverage;
    vrin::resetScoutUse(); challenge(false,vrin::XB_X); moveUntil=tNow+500;
    cbt::gtr::jinModeAt=tNow; g_jinAct=marker; g_jinActAt=tNow;
    g_jinActId=0xe4e5e370cbbcaedcull; scoutHandoff(tNow); pass &= !vrin::scoutUse(); // generic idle
    for(u64 action:{0xaa51eff468040da6ull,0x01afb3cd49346db7ull}){
        g_jinActId=action; g_jinActAt=tNow-101; scoutHandoff(tNow); pass &= !vrin::scoutUse();
        g_jinActAt=tNow;g_jinActStopAt=tNow; scoutHandoff(tNow);pass &= !vrin::scoutUse();
        g_jinActStopAt=0; g_jinMode=1;scoutHandoff(tNow); g_jinMode=7;pass &= !vrin::scoutUse();
        scoutHandoff(tNow);pass &= vrin::scoutUse() && !soState && !g_mythStandoff.load() &&
            g_mythHoldDraw.load() && g_mythNoHits.load() && vrin::forceUntil.load()>tNow;
        vrin::resetScoutUse();
    }
    soState=os;soSince=since;soHoldAt=held;soRelAt=rel;moveUntil=move;
    soHolding=oh;soReleased=orr;soLost=ol;soStruck=ost;soSeen16=oseen;
    g_mythStandoff=so;g_mythHoldDraw=hd;g_mythNoHits=nh;swd::resetReq=req;
    vrin::forceMask=mask;vrin::forceUntil=until;
    cbt::gtr::jinMode=jm;cbt::gtr::jinModeAt=jt;
    g_jinActId=id;g_jinActAt=at;g_jinActStopAt=stop;g_jinAct=anim;
    vrin::cfg.lookSteer=wasLook;g_jinMode=oldMode;g_activityMode=act;g_gameCamView=gc;
    g_flatRender=flat;ui::mode=oldUi;ui::flatNow=menu;g_playFlat=wasFlat;
    vrin::lookUse=oldUse;vrin::observedScout=oldSeen;vrin::lookConfirmSeq=oldSeq;
    vrin::kickAt=oldKick;vrin::last=saveLast;vrin::packet=savePacket;
    wui::assn::vtUiMarker=oldMarker;wui::wOn=wasOn;
    logf("Scouting input: mode 21 handoff, paired protection, animation, class 262 to right stick with HUD off, turn, A, native zoom and return, scan, A, exit %s (%d %d, stick %d %d -> %d %d)",
         pass?"PASS":"FAIL",first,second,one.sThumbRX,one.sThumbRY,two.sThumbRX,two.sThumbRY);
    vrin::cfg=cfg;vrin::nowMs=clock;S=shared;
    return pass;
}
static bool stLookDownMotion() {
    float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; const float U[3] = {0, 0, 1}, F[3] = {1, 0, 0};
    const bool sro = fp::refOk, sho = fp::headOk; const int sbf = g_fp.bodyFollow, sbh = g_fp.bodyHead, ssd = g_fp.bodyStillDown; const auto oldAim=fp::torsoAim.exchange(movement_policy::TorsoAim{}); const float sdown=g_fp.headDeadDownDeg; g_fp.headDeadDownDeg=30.f; const float sby = fp::bodyYawCur, sdd = g_fp.headDeadDeg, sbts = g_fp.bodyTurnS, spt = fp::headPitchDeg.load(); const int sln = fp::nLone;
    bool dn = true; const int savedMoveHead=vrin::cfg.moveHead;
    for (int pass = 0; pass < 8; pass++) {
        vrin::cfg.moveHead = pass!=7;
        g_fp.bodyFollow = 1; g_fp.bodyHead = 1; fp::bodyAlignUntil = 0; /* 0.22.227 not inside a load-in alignment */ g_fp.bodyStillDown = 1; g_fp.headDeadDeg = 20.0f; g_fp.bodyTurnS = 0.35f; fp::refOk = true; fp::headOk = true; fp::refF[0] = 1; fp::refF[1] = 0; fp::nLone = 0; fp::bodyYawCur = 0; fp::headTurning = false; fp::lastRootOk = false;
        fp::headPitchDeg = 0.0f; fp::headF[0] = 1; fp::headF[1] = 0; for (int i = 0; i < 20; i++) { fp::bodyLastMs = GetTickCount64() - 50; fp::bodyStep(root, U, F, true); }
        const float b0 = fp::bodyYawCur, a = (pass<4 ? 25.f : pass%2 ? -70.f : 50.f) / 57.2957795f; fp::headPitchDeg = -60.0f; fp::headF[0] = cosf(a); fp::headF[1] = sinf(a);
        if (pass<6) for (int i = 0; i < 40; i++) { fp::bodyLastMs = GetTickCount64() - 50; fp::bodyStep(root, U, F, true); }
        if (pass==3 || pass>=6) for(int i=0;i<40;++i) {
            root[12]+=g_cfg.unitsPerM*.08f;
            fp::bodyLastMs=GetTickCount64()-50; fp::bodyStep(root,U,F,true);
        }
        const float bDown = fp::bodyYawCur - b0;
        if(pass>=4) dn &= fabsf(bDown-a)<2.f/57.2957795f;
        else if (pass == 0) { fp::headPitchDeg = 0.0f; for (int i = 0; i < 40; i++) { fp::bodyLastMs = GetTickCount64() - 50; fp::bodyStep(root, U, F, true); } dn &= fabsf(bDown) < 1.0f / 57.2957795f && fabsf(fp::bodyYawCur - a) < 2.0f / 57.2957795f; }
        else { if(pass==1)vrin::turnSeq++;else ++g_manualBodyCenter;
            for (int i = 0; i < 40; i++) { fp::bodyLastMs = GetTickCount64() - 50; fp::bodyStep(root, U, F, true); } dn &= fabsf(bDown) < 1.0f / 57.2957795f && fabsf(fp::bodyYawCur - a) < 2.5f / 57.2957795f; }
        logf("   body-still-looking-down pass %d: before %.1f, turned while down %.1f, after %.1f deg (the head at %.1f)", pass, b0 * 57.2957795f, bDown * 57.2957795f, fp::bodyYawCur * 57.2957795f, a*57.2957795f); }
    vrin::cfg.moveHead=savedMoveHead;
    fp::refOk = sro; fp::headOk = sho; g_fp.bodyFollow = sbf; g_fp.bodyHead = sbh; g_fp.bodyStillDown = ssd; g_fp.headDeadDownDeg=sdown; fp::torsoAim=oldAim; fp::bodyYawCur = sby; g_fp.headDeadDeg = sdd; g_fp.bodyTurnS = sbts; fp::headPitchDeg = spt; fp::nLone = sln; fp::headTurning = false; fp::bodyLastMs = 0; fp::lastRootOk = false; fp::bodyYaw = 0;
    logf("body-still-looking-down test (hold 25 deg, follow beyond 30, lift, snap, manual recenter): %s", dn ? "PASS" : "FAIL"); return dn;
}
