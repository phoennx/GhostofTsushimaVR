// Only for a missing native wipe emitter. Never substitute a generic hit effect.
static void emitWipeSpray(uintptr_t hero, uintptr_t blade) {
    if (!game_layout::updated || GetCurrentThreadId() != t_tick.load() ||
        !S || !blade || !hero || (uintptr_t)fp::heroPtr() != hero) return;
    const auto owner = fp::rigOwner(reinterpret_cast<u8*>(hero), 655);
    const auto now=GetTickCount64();
    const auto scene=g_renderEpoch.load();
    const LONG recenter=S->theaterRecenter;
    const auto drawStart=g_drawnAt.load();
    auto trackedHere=[&](const defense_recoil::TrackedBlade &pose,const WipePoseSpace &space){
        return pose.at>=drawStart && space.scene==scene && space.recenter==recenter && pose.current(owner,now);
    };
    fp::WipeArmSample skin;
    AcquireSRWLockShared(&fp::wipeArmLock);skin=fp::wipeArm;ReleaseSRWLockShared(&fp::wipeArmLock);
    auto steel=g_recoilBlade;
    const bool rendered=skin.steelValid && (uintptr_t)skin.node==hero && skin.rig==owner.epoch && skin.epoch==scene && skin.sourceRecenter==recenter &&
        skin.time && now>=skin.time && now-skin.time<=100 && frameCtr()-skin.frame<=2u &&
        skin.time>=drawStart;
    if(rendered){
        steel={owner,skin.time,{skin.steelGuard[0],skin.steelGuard[1],skin.steelGuard[2]},
               {skin.steelTip[0],skin.steelTip[1],skin.steelTip[2]},{}};
    }
    if (!(rendered?steel.current(owner,now):trackedHere(steel,g_wipePoseSpace))) {
        logf("BLADE SPRAY: held blade has no current world pose");
        return;
    }
    const auto axis=contact_constraints::sub(steel.tip,steel.guard);
    float bladeT=.5f;
    afwanc::Anc anchor;
    if(g_cur.valid && !g_cur.flat && g_cur.tracking.valid && g_cur.epoch==g_renderEpoch.load() &&
       g_cfg.unitsPerM>0 && afwanc::get(g_cur.frame,anchor)){
        world_sparks::Camera eyes[2]{};
        for(int e=0;e<2;++e){
            auto &eye=eyes[e];
            memcpy(eye.origin,anchor.o,12);memcpy(eye.basis,anchor.L,36);
            eye.units=g_cfg.unitsPerM;
            memcpy(eye.p,g_cur.tracking.eye[e].p,12);memcpy(eye.q,g_cur.tracking.eye[e].q,16);
            memcpy(eye.fov,g_cur.tracking.fov[e],16);
        }
        float guard[3]{steel.guard.x,steel.guard.y,steel.guard.z};
        float tip[3]{steel.tip.x,steel.tip.y,steel.tip.z};
        for(int k=0;k<3;++k){guard[k]/=g_cfg.unitsPerM;tip[k]/=g_cfg.unitsPerM;}
        bladeT=world_sparks::bladeEmission(guard,tip,eyes,bladeT);
    }
    const auto point=contact_constraints::add(steel.guard,contact_constraints::mul(axis,bladeT));
    alignas(16) float position[]{point.x,point.y,point.z,1.f};
    // Use the blade’s change of orientation during the wipe to exclude movement of the player.
    auto travel=axis;
    if(trackedHere(g_previousWipeBlade,g_previousWipeSpace) && trackedHere(g_recoilBlade,g_wipePoseSpace)){
        const auto swingAxis=contact_constraints::sub(g_recoilBlade.tip,g_recoilBlade.guard);
        const auto oldAxis=contact_constraints::sub(g_previousWipeBlade.tip,g_previousWipeBlade.guard);
        const auto rotating=contact_constraints::sub(swingAxis,oldAxis);
        if(contact_constraints::length(rotating)>.004f*g_cfg.unitsPerM)travel=rotating;
    }
    const float direction[]{travel.x,travel.y,travel.z};
    const bool posted=fp::publishWipeDroplets(position,direction);
    logf("BLADE SPRAY: world-space droplets %s from %.0f%% along %s",
         posted?"published":"unavailable",100.f*bladeT,rendered?"rendered steel":"tracked steel");
}
