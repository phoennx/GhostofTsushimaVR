// Called from the game tick only. The shared attachment point (639) is
// ambiguous, so qualify it with the gadget template and this hero. Keep all
// entity references on this thread. 0xf4 can be zero on a detached VR prop.
static bool rangedGadget(u8 *e,u8 *owner,int &slot,int &joint){
    const auto valid=[](u8 *p){return uintptr_t(p)>=65536 &&
        uintptr_t(p)<0x0000800000000000ull-0x600 && !(uintptr_t(p)&7u);};
    u8 *def=nullptr,*parent=nullptr;
    u64 vt=0;
    return owner && valid(e) && safeCopy(&vt,e,8) && vt==(u64)g_base+VT_GADGET &&
           safeCopy(&parent,e+0x38,8) && parent==owner &&
           safeCopy(&def,e+0x28,8) && valid(def) &&
           safeCopy(&slot,def+0x330,4) && safeCopy(&joint,e+0xF0,4);
}
static bool ownsGadget(u8 *e,u8 *hero,int wanted){
    int slot=-1,joint=-1;
    return rangedGadget(e,hero,slot,joint) && slot==wanted;
}
struct RangedScan {
    ranged_slot::Seen seen=ranged_slot::Seen::Unknown;
    u8 *item=nullptr;
    int joint=-1;
    unsigned children=0;
};
static RangedScan inspectRanged(u8 *hero,int wanted){
    RangedScan out;
    ranged_slot::Evidence seen;
    u8 *e=nullptr;
    if(!hero || !safeCopy(&e,hero+0x2C8,8))return {};
    // This is the full scene child list, not an equipment array. Even
    // just 20 gadgets can share it with over 340 other nodes. Bound the
    // walk independently and reject cycles without a per-frame allocation.
    u8 *anchor=e;
    unsigned window=1,steps=0;
    for(;e;){
        if(++out.children>8192 || (uintptr_t(e)&7u) || uintptr_t(e)<65536 ||
           uintptr_t(e)>0x00007ffffffffa00ull)return {};
        struct Child { u64 type; u8 pad[0x38]; u8 *next; } child;
        static_assert(offsetof(Child,next)==0x40,"sibling layout");
        if(!safeCopy(&child,e,sizeof child))return {};
        int slot=-1,joint=-1;
        if(child.type==(u64)g_base+VT_GADGET && rangedGadget(e,hero,slot,joint)){
            seen.add(slot,joint);
            if(slot==wanted && (!out.item || joint==639)){
                out.item=e;
                out.joint=joint;
            }
        }
        if(child.next==anchor || child.next==e)return {};
        e=child.next;
        if(++steps==window){anchor=e;steps=0;window*=2;}
    }
    out.seen=seen.result();
    return out;
}
// Keep entity pointers on the game thread. The renderer only needs a
// short-lived confirmation for the current grab, hand and selection.
// The first native aim after a switch may still contain the previous
// attachment's position. Allow a simulation update at the new position.
struct AimAnchor {
    u8 *entity=nullptr;
    u64 first=0,last=0,id=0;
    std::atomic<u64> ready{0};
    static u64 key(u64 take,int hand,int kind){
        return (take<<8)|(u64)((hand<<6)|kind);
    }
    void clear(){
        entity=nullptr;
        if(ready.load(std::memory_order_relaxed))ready.store(0);
    }
    void placed(u8 *e,u64 key,u64 tick){
        if(entity!=e || id!=key || tick-last>1){
            clear();entity=e;id=key;first=tick;
        }
        last=tick;
        if(tick!=first)ready.store(key);
    }
};
static AimAnchor aimAnchor;
static bool gameArcUp(){
    if(!vrin::gwArcUp.load())return false;
    const int kind=vrin::gwHeldKind.load();
    if(vrin::gwTestKind.load()>0 || kind<=0 || kind>=vrin::GW_N ||
       vrin::gwModelSlot[kind]!=12)return true;
    const int h=vrin::thrHeld[0].load()==(int)thr::GADGET?0:1;
    return vrin::thrHeld[h].load()==(int)thr::GADGET &&
           aimAnchor.ready.load()==AimAnchor::key(vrin::nGwTakes.load(),h,kind);
}
// Hide the outgoing item only through the short swap. Never keep parking
// the player's only visible model for a whole grip when selection fails.
template<class Park>
static void shoulderTick(u8 *hero,u64 now,bool free,u8 *windup,Park &park){
    static unsigned current=0;
    static u64 since=0, next=0;
    static u8 *lastHero=nullptr;
    static ranged_slot::Seen last=ranged_slot::Seen::Unknown;
    auto &channel=vrin::rangedChannel;
    const unsigned id=hero && free && vrin::bowHeld.load()?channel.active(now):0;
    if(!id){
        if(current)channel.answer.store(0);
        current=0;lastHero=nullptr;
        return;
    }
    if(id!=current || hero!=lastHero){
        current=id;lastHero=hero;since=now;next=0;
        last=ranged_slot::Seen::Unknown;
        channel.answer.store(0);
    }
    if(now<next)return;
    const RangedScan scan=inspectRanged(hero,12);
    if(channel.active(now)!=id)return;
    channel.answer.store(ranged_slot::Channel::pack(now,id,scan.seen));
    if(last!=scan.seen && ranged_slot::wrong(scan.seen) && !ranged_slot::wrong(last)){
        static unsigned notes=0;
        if(++notes<=30 || notes%64==0)logf("RANGED: shoulder %u found native THROW joint %d",id,scan.joint);
    }
    last=scan.seen;
    const bool outgoing=scan.seen==ranged_slot::Seen::ThrowHand && scan.item && scan.item!=windup;
    next=now+(outgoing?0:45);
    if(!outgoing || vrin::thrHeld[0].load() || vrin::thrHeld[1].load() ||
       vrin::aimedReleaseBusy(now) || !thrk::xfOk)return;
    if(now>=since && now-since<440){park(scan.item);return;}
    // In a script that will not accept a switch, the current native item
    // should be visible. Do not detach it, spawn a copy or synthesize a grab.
    if(!swd::gripOk[0])return;
    float m[16],mf[16];
    thr::gripPlace(swd::gripM[0],thr::Grip{},true,g_cfg.unitsPerM*.01f,m);
    for(float f:m)if(!std::isfinite(f))return;
    const bool fix=fp::hlock::drawnFix(0,m,mf);
    ((thrk::FnXf)(void *)(g_base+GV_RVA(0x93B510)))(scan.item,fix?mf:m);
}
