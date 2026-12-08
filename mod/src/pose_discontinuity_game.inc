// Run after visual contact and recoil, before the world palette is published.
// The job's actual hand matrix and paired raw target are measured in the
// same frame as GRIP PATH. The previous coherent sample is never a hit source.
static bool repairPoseDiscontinuity(u8 *nd,float *pose,int cnt,const SwordPoseInput &job,
                                    u32 scene,u64 now,bool eligible){
    static pose_discontinuity::History history;
    using namespace contact_constraints;
    const auto &sp=job.value;
    const float cm=g_cfg.unitsPerM*.01f;
    const int joint=armsD[1].hand;
    if(!eligible || cnt!=655 || !nd || !pose || !(cm>0) || job.index<0 || !sp.ref.ok ||
       sp.state!=sword::S_DRAWN || sp.looseBlade || !sp.owner.matches(rigOwner(nd,cnt)) ||
       sp.drawSample<=0 || job.arms.sourceTime!=sp.drawSample || !(job.arms.sourceGripMask&2) ||
       !fistMOk[1] || joint<0 || joint>=cnt || !armSolvedJob[1] || ridingNow.load() ||
       activityBody() || vrin::manualThird() || g_mythStandoff.load() || now<g_mythAnimUntil.load()){
        history.clear();return false;
    }
    const auto *n=(const float*)(nd+0x150);
    const auto *g=fistGl[1];
    const auto *input=job.arms.sourceGrip[1].p;
    const V root{n[12],n[13],n[14]};
    const auto local=contact_scene::worldPoint({g[0],g[1],g[2]},pose+joint*16,{},1);
    float target[3];const auto fix=catchFor(sp.ref,n,jobTurnNow,false);
    fix.P(sp.rawG[1],target);
    pose_discontinuity::Sample p;
    p.owner=sp.owner;p.scene=scene;p.origin=unsigned(sp.sourceRecenter);p.sample=sp.drawSample;
    p.support=sp.twoHand!=0;p.mode=g_jinMode.load();p.yaw=atan2f(n[1],n[0]);
    p.node=mul(root,1.f/cm);p.input={input[0]*100.f,input[1]*100.f,input[2]*100.f};
    p.target=mul(sub(V{target[0],target[1],target[2]},root),1.f/cm);
    p.hand=contact_scene::worldPoint(local,n,root,cm);
    const auto &r=sp.ref.N;
    const V delta=mul(sub(root,V{r[12],r[13],r[14]}),1.f/cm);
    const auto prior=history.prev;
    const float mismatch=length(sub(p.hand,p.target));
    float angle=0;
    const bool rejected=!fix.on || length(delta)>150.f;
    if(rejected)history.clear();
    const bool held=!rejected && history.repair(p,pose,angle);
    if(held){
        if(fabsf(angle)>1.e-5f)turnPose(pose,cnt,angle,0.f,0.f);
        contacts::clear(now);
    }
    static u64 last=0;
    if((mismatch>150.f||length(delta)>150.f)&&now>=last+500){
        last=now;
        const auto moved=sub(p.node,prior.node);
        logf("POSE BREAK: mode %d action %016llx held %d catch %d prior %d node delta %.1f %.1f %.1f cm publication delta %.1f %.1f %.1f cm target %.1f %.1f %.1f cm hand %.1f %.1f %.1f cm grip change %.1f cm",
             p.mode,(unsigned long long)g_jinActId.load(),int(held),int(fix.on),int(prior.owner.matches(p.owner)),
             moved.x,moved.y,moved.z,delta.x,delta.y,delta.z,p.target.x,p.target.y,p.target.z,p.hand.x,p.hand.y,p.hand.z,length(sub(p.input,prior.input)));
    }
    return held;
}
