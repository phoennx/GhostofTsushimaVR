// Inside fp. Capture the contact-constrained mesh before cosmetic impact
// recoil. Both held sockets already bind the actual model in swordApply.
// A frozen partner or a replay of an old publication cannot advance gameplay.
static blade_contact::Mailbox bladePose;
static bool sampleContactSteel(u8* nd,const float* pose,int cnt,const SwordPoseInput& job,
                              const wipe::SteelAnchor* steel,int64_t handTime,u32 epoch,
                              blade_contact::Steel& sample) {
    const auto& sp=job.value;
    if(job.index<0 || !sp.contactStamp.primary(rigOwner(nd,cnt),g_simTicks.load(),epoch,
           g_consumedLocalOrigin.load(),sp.sourceRecenter,handTime,g_freezeNow.load()!=0,g_zPhase.load()) ||
       sp.drawSample!=handTime || job.arms.sourceTime!=handTime || !armSolvedJob[1] ||
       !sp.owner.matches(sp.contactStamp.actor) || !sp.katOk || sp.state!=sword::S_DRAWN || sp.looseBlade ||
       !steel || steel->rig!=sp.owner.epoch || steel->sourceRecenter!=sp.sourceRecenter ||
       steel->root<0 || steel->root>=cnt)return false;
    const auto actor=fing::fromPose((const float*)(nd+0x150));
    const auto joint=fing::fromPose(pose+size_t(steel->root)*16);
    const auto model=fing::mul(fing::mul(actor,joint),steel->modelFromRoot);
    float m[16];fing::toPose(model,m);
    const auto a=contact_scene::worldPoint(contact_items::adultSteelGuard,m,{},1.f);
    const auto b=contact_scene::worldPoint(contact_items::adultSteelTip,m,{},1.f);
    const auto& frame=contacts::drawn;
    const auto& hit=frame.accepted.contact[1];
    const bool blocked=frame.source==pose && frame.sourceFrame==frameCtr() &&
                       (hit.worldHand || hit.worldWeapon || frame.accepted.crossedUnresolved);
    sample={{a.x,a.y,a.z},{b.x,b.y,b.z},blocked};
    return true;
}
