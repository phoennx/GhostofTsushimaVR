// In cbt::gtr::aflash. One underlying attack owns the rim at a time.
// Never use a cached actor after its registry generation or blow changes.
struct Warning {
    u8 *own=nullptr;
    u64 occurrence=0,at=0,rig=0;
    u32 generation=0,scene=0;
    int slot=-1,reach=0;
    bool first=true;
};
struct Candidate {
    u64 occurrence=0;
    float rel=0,meters=0,urgency=0;
    bool direct=false;
    u8 *own=nullptr;
};
static bool prefer(const Candidate &a,const Candidate &b){
    if(!b.occurrence)return true;
    if(a.direct!=b.direct)return a.direct;
    if(a.urgency!=b.urgency)return a.urgency<b.urgency;
    return a.occurrence<b.occurrence;
}
static void track(const Pend *pending,int count){
    static Warning active[32]{};
    static u64 shown=0;
    static int used=0;
    if(!used && !count && !shown)return;
    const u64 now=GetTickCount64(),rig=fp::rigEpoch.load();
    const u32 scene=g_renderEpoch.load();
    auto clear=[&]{
        used=0;
        if(S && shown)S->atkAmp=0.f;
        shown=0;
    };
    if(!S || !on || !vrin::headYawOk.load() || g_playFlat || g_flatRender.load()){
        clear();return;
    }
    u8 *hero=fp::heroPtr();
    const float units=g_cfg.unitsPerM,yaw=vrin::headYawNow.load();
    float origin[3];
    if(!hero || !rdF3(hero,origin) || !(units>0.f) || !std::isfinite(yaw+units)){
        clear();return;
    }
    // Use the published center of the eyes when leaning. Never an individual
    // eye or the previous scene's camera. A missing pose uses the player root.
    if(fp::activeNow && fp::node==hero){
        float eye[2];
        const auto view=vrin::viewTurn.read();
        if(fp::currentBodyEye(hero,fp::rigOwner(hero,fp::rigKind.load()),scene,view.hold,view.turn,eye) &&
           std::hypot(eye[0]-origin[0],eye[1]-origin[1])<units*1.25f){
            origin[0]=eye[0];origin[1]=eye[1];
        }
    }
    Ph observed[32];
    AcquireSRWLockShared(&phLock);memcpy(observed,ph,sizeof observed);ReleaseSRWLockShared(&phLock);
    auto phase=[&](u8 *own,u64 start)->const Ph*{
        for(const auto &p:observed)
            if(p.own==own && p.occurrence && p.blowStart==start && p.start==start &&
               (p.st==1 || p.st==2) && !p.parryEnd && p.landAt<start &&
               now>=start && now-start<3000 && now>=p.at && now-p.at<3000)return &p;
        return nullptr;
    };
    for(int i=0;i<count;++i){
        const auto &p=pending[i];
        if(!p.own || p.own==hero)continue;
        // Kill the prior entry even if a combo suppresses the new one.
        for(int j=0;j<used;++j)if(active[j].own==p.own){active[j]=active[--used];break;}
        const auto *state=phase(p.own,p.t);
        if(!state || used>=32)continue;
        if(judge(p.seen,p.prevSt,p.prevAt,p.t,0,0)==AF_COMBO){nCombo++;continue;}
        const int slot=regIdx(p.own);
        if(!alive(p.own) || !(knownFoe(p.own) || attitude(p.own,hero)==2)){nNotFoe++;continue;}
        active[used++]={p.own,state->occurrence,p.t,rig,slot>=0?regGen[slot]:0u,
                        scene,slot,reachMs(state->def),true};
    }
    Candidate best{};
    int write=0;
    for(int i=0;i<used;++i){
        Warning w=active[i];
        if(w.rig!=rig || w.scene!=scene)continue;
        const auto *state=phase(w.own,w.at);
        if(!state || state->occurrence!=w.occurrence)continue;
        if(w.slot>=0 && (reg[w.slot]!=w.own || regGen[w.slot]!=w.generation))continue;
        if(w.slot<0 && (w.slot=regIdx(w.own))>=0)w.generation=regGen[w.slot];
        float pos[3];
        if(!alive(w.own) || !rdF3(w.own,pos))continue;
        const float x=pos[0]-origin[0],y=pos[1]-origin[1],meters=std::hypot(x,y)/units;
        const float rel=std::remainder(std::atan2(y,x)*57.2957795f-yaw,360.f);
        if(!std::isfinite(rel) || !(meters>.005f))continue;
        const int reason=judge(false,0,0,now,rel,meters);
        if(reason!=AF_SEND){
            if(w.first){if(reason==AF_FRONT)nFront++;else nFar++;}
            continue;
        }
        const auto aim=readGuardFocus(w.own,guard_focus::Purpose::Warning);
        if(aim==guard_focus::Read::Other || aim==guard_focus::Read::DefendingOther ||
           aim==guard_focus::Read::Rear){if(w.first)nNotFoe++;continue;}
        w.first=false;active[write++]=w;
        // Prefer a verified attacker over a merely hostile bystander. For
        // competing blows use contact time and range, with a little inertia
        // to keep two almost identical threats from flipping sides per tick.
        const float left=state->st==2?0.f:std::fmax(0.f,float(w.reach>0?w.reach:650)-float(now-w.at));
        Candidate next{w.occurrence,rel,meters,left+meters*155.f-(shown==w.occurrence?55.f:0.f),
                       aim==guard_focus::Read::Hero,w.own};
        if(prefer(next,best))best=next;
    }
    used=write;
    if(!best.occurrence){clear();return;}
    if(shown==best.occurrence){
        S->atkDirDeg=best.rel;
        return;
    }
    emit(best.rel);
    shown=best.occurrence;
    const u64 k=nSent.load();
    if(k<=50 || k%20==0)
        logf("ATTACK FLASH: enemy %p attack %llu, %.0f deg %s, %.1f m, direct %d, %d eligible",
             (void*)best.own,(unsigned long long)shown,fabsf(best.rel),best.rel>0?"left":"right",
             best.meters,int(best.direct),used);
}
