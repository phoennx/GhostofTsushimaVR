// Game side of the optional display overlays: what each finished image shows of the blade
// and the bow, and the stance and items carried. Included in gotvr.cpp after bowaim.
#pragma once
namespace display_tail {
static GvDisplayItem carried(int kind,int inventory) {
    GvDisplayItem out={kind,-1,-1};
    const u64 at=vrin::invAt.load(),now=GetTickCount64();
    if(inventory<0||inventory>=ammo::N_ITEMS||!at||now-at>=1000)return out;
    out.count=vrin::invCnt[inventory].load();out.capacity=vrin::invCap[inventory].load();
    return out;
}
static void tick() {   // game thread
    if(!tail||!cfg.katana)return;
    static u64 last=0;const u64 now=GetTickCount64();if(now-last<50)return;last=now;
    const int quick=vrin::thrQuickHip?vrin::qkSel:thr::QK_KUNAI,pouch=vrin::gwOn?vrin::gwSel:0;
    const auto gadget=[](int k){return k>0&&k<vrin::GW_N?carried(k,vrin::gwInfo[k].item):GvDisplayItem{-1,-1,-1};};
    const GvDisplayItem hip=quick==thr::QK_KUNAI?carried(0,ammo::ITEM_KUNAI):gadget(quick),back=gadget(pouch);
    const int stance=swd::stg::stanceNow();
    GvDisplayStatus &s=tail->status;
    gvWriteBegin(&s.seq);s.stampMs=(u32)now;s.stance=stance;s.item[0]=hip;s.item[1]=back;gvWriteEnd(&s.seq);
}
// Once per published frame, with the fence its images carry. Only this frame's own anchor
// and tracking are used. Without them the image gets no record and no overlay.
static void image(const FramePkt &pk,u32 frame,u64 fence) {
    if(!tail||!S||!pk.valid||pk.flat||!pk.tracking.valid)return;
    GvDisplayImage v={};
    v.fence=fence;v.generation=(u32)S->texGen;v.frame=frame;v.epoch=pk.epoch;v.localOrigin=pk.tracking.localOrigin;
    BladeAt b;afwanc::Anc anchor;
    // The second image of a pair can repeat the first one's body without solving it again.
    if(cfg.katana&&afwanc::get(frame,anchor)&&
       (bladeAt(frame,pk.epoch,b)||(pk.phase==1&&bladeAt(frame-1,pk.epoch,b)))&&
       wmap::toLocalIn(anchor,b.guard,v.guard)&&wmap::toLocalIn(anchor,b.tip,v.tip))v.mask|=GV_DISPLAY_BLADE;
    if((cfg.ranged||cfg.sight)&&vrin::bowHeld.load()&&pk.bowUi.valid&&pk.tracking.inputsValid&&(pk.tracking.hand[0].poseValid&1)) {
        const bool tube=vrin::blowOnCfg&&vrin::blowgunOn.load();
        const float draw=vrin::bowDraw.load();
        v.mask|=GV_DISPLAY_BOW|(tube?GV_DISPLAY_TUBE:0u);
        if(!tube&&vrin::bowArrowSt.load()==bow::A_NOCKED&&draw>=vrin::bowCfg.fireMin)v.mask|=GV_DISPLAY_DRAWN;
        memcpy(v.bowHand,pk.tracking.hand[0].grip.p,12);memcpy(v.bowDirection,pk.bowUi.direction,12);
        v.bowPower=g_bowPowerByDraw?bowaim::powerFor(draw,g_bowPowerMin,g_bowPowerCurve):1.f;v.bowZeroM=g_bowZeroM;
        // The distance hAim would sight this arrow in at, were it let go now.
        v.arrowZeroM=bow::zeroForDraw(g_bowZeroM,draw,!tube);
    }
    if(!v.mask)return;
    static u32 next=0;GvDisplayImage &slot=tail->image[next++%GV_DISPLAY_IMAGES];
    gvWriteBegin(&slot.seq);
    v.seq=slot.seq;memcpy((void *)&slot,&v,sizeof v);
    gvWriteEnd(&slot.seq);
}
}
