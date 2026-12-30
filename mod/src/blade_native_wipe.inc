// November retail. Both flat samples ran 413f50afc4f15535 -> eeff32ff4217495e.
// Only the bloody one removed this appearance group and spawned the attached
// effect. Channel 1 remained at 0.333917 after the blade was visibly clean.
// Do not replay the action, alter input, or substitute a renderer texture.
namespace native_wipe {
constexpr u64 groupKey=0x50f1d4cff942a74cull;
constexpr u64 sprayKey=0xf7f986af008f1925ull;
constexpr u64 dirtyKey=0xa04cd071d55bc13eull;
constexpr u64 itemClass=0x000066676dde2b2dull;
static bool ready(){
    if(!game_layout::updated)return false;
    static const bool ok=[](){
        const Sig sites[]={
            {"wipe appearance override",0xa11670,"4C 8B 41 28 8B 0D 8A 7D E0 00 4D 8B C8 49 C1 E9 20 45 33 C8 85"},
            {"wipe group lookup",0x58d4e0,"40 53 48 83 EC 20 48 8B 81 80 05 00 00 48 8B"},
            {"wipe group removed",0x589190,"40 53 48 83 EC 20 48 8B D9 E8 42 43 00 00 48 85 C0 74 2D 44 0F B7 40 0C"},
            {"wipe remove group",0x58f150,"40 53 48 83 EC 20 48 8B D9 E8 82 E3 FF FF 48 85 C0 74 10 48 8B D0 48 8B CB 48 83 C4 20 5B E9 7D FE FF FF"},
            {"wipe script class",0x7e0660,"48 89 5C 24 08 57 48 83 EC 20 48 8B 59 20 48 8B FA 48 85 DB"},
            {"wipe script field",0x8441b0,"48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 41 0F B6 F8 48 8B F2 48 8B D9"},
            {"wipe script field storage",0x844204,"48 8B 4B 78 48 85 C9 74 E5 48 8B 5C 24 30 48 8B 74 24 38 48 98 48 03 C1"},
            {"wipe blood scale",0x637570,"80 3D E4 DD 6B 01 00 74 05 F3 0F 10 01 C3 0F 57 C0 C3"}
        };
        for(const auto& s:sites)if(!checkSig(s))return false;
        return true;
    }();
    return ok;
}
template<class T> static bool sample(uintptr_t address,T& value){
    return fp::frozen_render_pose::katanaRead(address,&value,sizeof value);
}
static u8* dirtyField(uintptr_t blade){
    uintptr_t script=0;
    if(!sample(blade+0x20,script) || !script || (script&7))return nullptr;
    using Implements=bool(*)(uintptr_t,u64);
    using Resolve=u8*(*)(uintptr_t,u64,u8);
    if(!reinterpret_cast<Implements>(g_base+0x7e0660)(blade,itemClass))return nullptr;
    // VM property read/write 20/21, bool type 1. Resolve the matching scope
    // afresh, never write a fixed offset into a model or a previous rig.
    auto* value=reinterpret_cast<Resolve>(g_base+0x8441b0)(script,dirtyKey,1);
    if(!value)return nullptr;
    for(unsigned i=0;script && i<16;++i){
        uintptr_t storage=0,next=0;
        unsigned short length=0;
        if(!sample(script+0x78,storage) || !sample(script+0x90,length))break;
        if(storage && uintptr_t(value)>=storage && uintptr_t(value)-storage<length)return value;
        if(!sample(script+0x18,next) || script==next)break;
        script=next;
    }
    return nullptr;
}
struct State {
    uintptr_t group=0;
    u8 *flag=nullptr;
    bool removed=false,dirty=false;
};
static bool inspect(uintptr_t blade,State& s){
    using Group=uintptr_t(*)(uintptr_t,u64);
    using Removed=bool(*)(uintptr_t,u64);
    if(!blade || !ready())return false;
    uintptr_t skin=0,definition=0,table=0;
    int count=0;
    if(!sample(blade+0x580,skin))return false;
    if(skin){
        u64 id=0;
        if(!sample(skin+0x28,id))return false;
        definition=reinterpret_cast<uintptr_t(*)(uintptr_t)>(g_base+0xa11670)(skin);
    }else if(!sample(blade+0x28,definition))return false;
    if(!definition || !sample(definition+0x90,table) || !table ||
       !sample(definition+0x98,count) || count<=0 || count>4096 ||
       !readable(reinterpret_cast<void*>(table),size_t(count)*0x50))return false;
    s.group=reinterpret_cast<Group>(g_base+0x58d4e0)(blade,groupKey);
    uintptr_t bits=0,render=0;
    unsigned short range[8]{};
    if(!s.group || !fp::frozen_render_pose::katanaRead(s.group,range,sizeof range) ||
       range[6]>=range[7] || !sample(blade+0x4f0,bits) || !bits || (bits&7) ||
       !sample(blade+0x2e8,render) || !render)return false;
    u64 word=0;
    if(!sample(bits+8*(range[6]/64),word) || !sample(bits+8*((range[7]-1)/64),word))return false;
    s.removed=reinterpret_cast<Removed>(g_base+0x589190)(blade,groupKey);
    s.flag=dirtyField(blade);
    u8 value=0;
    if(s.flag && (!sample(uintptr_t(s.flag),value) || value>1))return false;
    s.dirty=value==1;
    return true;
}
static bool spawn(uintptr_t blade){
    namespace effects=cbt::gtr::r6;
    static const bool ok=checkSig({"wipe attached effect",0x991800,"48 83 EC 38 4C 89 4C 24 20 48 8D 0D C0 07 54 01 4D 8B C8 4C 8B C2 8B 54 24 60 E8 31 D6 EC FF"});
    if(!ok || !effects::bfxReady())return false;
    // D13AC0 supplied flags 3. The last two arguments are omitted and must
    // be zero, even though the original VM stack had stale data there.
    using Find=u8*(*)(u8*,u64,u8*,u8*,unsigned);
    auto *item=reinterpret_cast<u8*>(blade);
    auto *tpl=reinterpret_cast<Find>(g_base+0x991800)(g_base+0x34ed622,sprayKey,item,nullptr,0);
    if(!effects::bfxIsTpl(tpl,sprayKey) || *reinterpret_cast<u8**>(tpl+0x38)!=item)
        tpl=effects::bfxFindIn(item,sprayKey,0,nullptr);
    if(!tpl)return false;
    // Same native script slot ownership as the game. SPAWN starts the
    // attached particle itself. Do not start it again or move it to the hero.
    u8 *handle=nullptr;
    reinterpret_cast<effects::FnH>(g_base+effects::RVA_TPL_MAKE)(tpl,&handle);
    if(!handle)return false;
    effects::bfxReleaseAt(&handle);
    return true;
}
enum class Result { Unavailable, Clean, Changed, Unconfirmed };
struct Outcome {
    Result result=Result::Unavailable;
    bool flagKnown=false,wasDirty=false,wasVisible=false,flagCleared=false,spray=false,enabled=false;
};
static bool bloodEnabled(){
    using Scale=float(*)(u8*);
    const float intensity=reinterpret_cast<Scale>(g_base+0x637570)(g_base+0x14ace68);
    return std::isfinite(intensity) && intensity>=1.f;
}
// Simulation thread only, read-only. A partial stroke must never clean the blade.
static bool wet(uintptr_t blade){
    State s{};
    return inspect(blade,s) && (!s.removed || s.dirty) && bloodEnabled();
}
template<class Spawn> static Outcome apply(uintptr_t blade,Spawn fire){
    Outcome out;
    State initial{};
    if(!inspect(blade,initial))return out;
    out.flagKnown=initial.flag!=nullptr;
    out.wasDirty=initial.dirty;
    out.wasVisible=!initial.removed;
    if(initial.removed && !initial.dirty){out.result=Result::Clean;return out;}
    out.enabled=bloodEnabled();
    using Remove=void(*)(uintptr_t,u64);
    if(!initial.removed)reinterpret_cast<Remove>(g_base+0x58f150)(blade,groupKey);
    State after{};
    if(!inspect(blade,after) || initial.group!=after.group || !after.removed){
        out.result=Result::Unconfirmed;return out;
    }
    out.result=Result::Changed;
    if(out.enabled)out.spray=fire(blade);
    // The callback ends by clearing only this item's script bool. A new
    // model or a new deposit during the call must keep its own state.
    if(initial.dirty && after.flag==initial.flag && after.dirty){
        State finalState{};
        if(inspect(blade,finalState) && finalState.removed && finalState.group==initial.group &&
           finalState.flag==initial.flag && finalState.dirty){
            u8 expected=1;
            MEMORY_BASIC_INFORMATION info{};
            if(VirtualQuery(initial.flag,&info,sizeof info) && info.State==MEM_COMMIT &&
               !(info.Protect&PAGE_GUARD) && ((info.Protect&255)==PAGE_READWRITE || (info.Protect&255)==PAGE_WRITECOPY))
                out.flagCleared=__atomic_compare_exchange_n(initial.flag,&expected,u8(0),false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
        }
    }else out.flagCleared=after.flag && !after.dirty;
    return out;
}
} // namespace native_wipe
