#pragma once
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <array>

namespace blade_blood {
// The absolute channel level reaches the renderer even when the stamp list is empty.
// A local decal with a negative CPU level delta alone can leave a positive mask behind.
// Keep the game's writable texture alive. Only substitute the read-only material
// binding for the same sword until the game actually places fresh blood on it.
struct Part { uintptr_t entity=0, component=0; };
using Parts=std::array<Part,16>;
struct DepositSnapshot {
    using Slots=std::array<uint64_t,std::tuple_size<Parts>::value>;
    Slots components{},serials{};
    bool captured=false;
    uint64_t before(uintptr_t component,uint64_t fallback) const {
        if(captured)for(unsigned i=0;i<components.size();++i)if(components[i]==component)return serials[i];
        return fallback;
    }
};
struct WipeProgress {
    struct Entry { uintptr_t state=0; uint64_t depositAtStart=0; bool finished=false,clearedVisibleBlood=false; };
    std::array<Entry,std::tuple_size<Parts>::value> entries{};
    Parts original{};
    uint64_t sample=0;
    DepositSnapshot whenRecognized{};
    bool started=false;
};
struct Intent {
    uintptr_t actor=0, blade=0;
    uint64_t generation=0, sample=0, at=0;
    uint32_t scene=0;
    int32_t trackingOrigin=0;
    uint64_t drawStart=0;
    bool wetOnEarlierAttempt=false;
    WipeProgress progress{};
    bool current(uintptr_t who,uintptr_t held,uint64_t rig,uint32_t sceneNow,uint64_t now) const {
        return actor && actor==who && blade && blade==held && generation && generation==rig &&
            scene==sceneNow && sample && at && now>=at && now-at<=100;
    }
};
template<class Read> Parts partsOf(uintptr_t held,Read read){
    Parts parts{};
    if(!held)return parts;
    parts[0].entity=held;
    unsigned size=1;
    for(unsigned i=0;i<size;++i){
        const auto parent=parts[i].entity;
        uintptr_t c=0, owner=0;
        if(read(parent+0x2e8,&c,sizeof c) && c && !(c&7) &&
           (!i || (read(c+0x68,&owner,sizeof owner) && owner==parent)))parts[i].component=c;
        uintptr_t child=0;
        if(!read(parent+0x2c8,&child,sizeof child))continue;
        for(unsigned j=0;child && !(child&7) && j<32 && size<parts.size();++j){
            uintptr_t ownerEntity=0,next=0;
            if(!read(child+0x38,&ownerEntity,sizeof ownerEntity) || ownerEntity!=parent ||
               !read(child+0x40,&next,sizeof next))break;
            bool seen=false;
            for(unsigned k=0;k<size;++k)if(parts[k].entity==child){seen=true;break;}
            if(seen)break;
            parts[size++].entity=child;
            child=next;
        }
    }
    return parts;
}
struct CleanMaterial {
    std::atomic<uintptr_t> blade{0},components[std::tuple_size<Parts>::value]{};
    std::atomic<uint64_t> rig{0};
    std::atomic<uint32_t> scene{0},draws{0};
    // The low bit records fresh native blood. Bit 1 marks a passive watch:
    // even a natural hit followed by a natural clean must keep the stock
    // texture until the player has actually wiped this component.
    std::array<std::atomic<uint64_t>,std::tuple_size<Parts>::value> depositSerial{};
    // An observed neutral material belongs to a particular physical wipe.
    // Keep these tokens separate from the native deposit counter: the CPU
    // level can reveal fresh blood even if there was no observed deposit.
    std::array<std::atomic<uint64_t>,std::tuple_size<Parts>::value> wipeToken{},sampledWipe{};
    using Serials=std::array<uint64_t,std::tuple_size<Parts>::value>;
    void forget(){blade.store(0,std::memory_order_release);}
    bool matches(uintptr_t held,uint64_t generation,uint32_t epoch) const {
        return held && blade.load(std::memory_order_acquire)==held && rig.load()==generation && scene.load()==epoch;
    }
    int slot(uintptr_t component,uint64_t generation,uint32_t epoch) const {
        if(!component || !blade.load(std::memory_order_acquire) || rig.load()!=generation || scene.load()!=epoch)return -1;
        for(unsigned i=0;i<std::size(components);++i)
            if((components[i].load(std::memory_order_acquire)&~uintptr_t(3))==component)return int(i);
        return -1;
    }
    Serials serials() const {
        Serials out{};
        for(unsigned i=0;i<out.size();++i)out[i]=depositSerial[i].load(std::memory_order_acquire);
        return out;
    }
    DepositSnapshot depositsAtGesture(uintptr_t held,uint64_t generation,uint32_t epoch) const {
        DepositSnapshot out;
        if(!matches(held,generation,epoch))return out;
        for(unsigned i=0;i<out.components.size();++i){
            const auto component=components[i].load(std::memory_order_acquire)&~uintptr_t(3);
            const auto serial=depositSerial[i].load(std::memory_order_acquire);
            if((components[i].load(std::memory_order_acquire)&~uintptr_t(3))==component){
                out.components[i]=component;
                out.serials[i]=serial;
            }
        }
        out.captured=matches(held,generation,epoch);
        return out;
    }
    // Watch the native setters before issuing any reset, including a newly
    // equipped blade. Unmasked monitoring alone is not proof that it is wet.
    void watch(uintptr_t held,const Parts& parts,uint64_t generation,uint32_t epoch){
        if(!held)return;
        const bool same=matches(held,generation,epoch);
        if(!same){forget();draws.store(0);}
        for(unsigned i=0;i<parts.size();++i){
            const auto c=parts[i].component;
            if(!same || (components[i].load(std::memory_order_acquire)&~uintptr_t(3))!=c){
                wipeToken[i].store(0,std::memory_order_release);
                sampledWipe[i].store(0,std::memory_order_release);
                components[i].store(c?c|2:0,std::memory_order_release);
            }
        }
        rig.store(generation);scene.store(epoch);
        blade.store(held,std::memory_order_release);
    }
    void markOne(uintptr_t held,uintptr_t component,uint64_t generation,uint32_t epoch,unsigned i,uint64_t serial){
        if(!matches(held,generation,epoch) || !component)return;
        auto tag=components[i].load(std::memory_order_acquire);
        if((tag&~uintptr_t(3))!=component || depositSerial[i].load(std::memory_order_acquire)!=serial)return;
        if(components[i].compare_exchange_strong(tag,component,std::memory_order_acq_rel) &&
           depositSerial[i].load(std::memory_order_acquire)!=serial){
            auto expected=component;
            components[i].compare_exchange_strong(expected,component|1,std::memory_order_acq_rel);
        }
    }
    uintptr_t owner(uintptr_t component,uint64_t generation,uint32_t epoch) const {
        int i=slot(component,generation,epoch);
        return i>=0 && components[i].load(std::memory_order_acquire)==component?blade.load(std::memory_order_acquire):0;
    }
    bool stained(uintptr_t held,uintptr_t component,uint64_t generation,uint32_t epoch) const {
        if(!matches(held,generation,epoch))return false;
        const int i=slot(component,generation,epoch);
        if(i<0)return false;
        const auto tag=components[i].load(std::memory_order_acquire);
        return (tag&~uintptr_t(3))==component && (tag&1);
    }
    void fresh(uintptr_t held,uintptr_t component) {
        if(!held || !component || blade.load(std::memory_order_acquire)!=held)return;
        for(unsigned i=0;i<std::size(components);++i){
            auto current=components[i].load(std::memory_order_acquire);
            if((current&~uintptr_t(3))!=component)continue;
            depositSerial[i].fetch_add(1,std::memory_order_acq_rel);
            while((current&~uintptr_t(3))==component &&
                  !components[i].compare_exchange_weak(current,current|1,std::memory_order_acq_rel)){}
            return;
        }
    }
    void nativeClean(uintptr_t held,uintptr_t component,int index,uint64_t serial) {
        if(index<0 || !held || blade.load(std::memory_order_acquire)!=held)return;
        if(depositSerial[index].load(std::memory_order_acquire)!=serial)return;
        auto expected=components[index].load(std::memory_order_acquire);
        if((expected&~uintptr_t(3))!=component || !(expected&1))return;
        const auto cleared=expected&~uintptr_t(1);
        if(components[index].compare_exchange_strong(expected,cleared,std::memory_order_acq_rel) &&
           depositSerial[index].load(std::memory_order_acquire)!=serial){
            expected=cleared;
            components[index].compare_exchange_strong(expected,cleared|1,std::memory_order_acq_rel);
        }
    }
    uintptr_t texture(uintptr_t component,int channel,uintptr_t stock,uintptr_t neutral,uint64_t generation,uint32_t epoch){
        if(channel!=1 || !neutral || stock==neutral)return stock;
        const int i=slot(component,generation,epoch);
        if(i<0)return stock;
        const auto token=wipeToken[i].load(std::memory_order_acquire);
        if(components[i].load(std::memory_order_acquire)!=component)return stock;
        if(token && sampledWipe[i].load(std::memory_order_relaxed)!=token)
            sampledWipe[i].store(token,std::memory_order_release);
        if(!draws.load(std::memory_order_relaxed))draws.store(1,std::memory_order_relaxed);
        return neutral;
    }
};
enum class ClearResult { Cleared, AlreadyClean, Busy, Unavailable, Unconfirmed, NewDeposit };
struct Receipt {
    uintptr_t gadget=0, state=0;
    uint64_t rig=0;
    uint32_t scene=0;
    std::array<unsigned char,0x700> stamps{};
};
template<class Read>
bool bloodState(uintptr_t gadget,Read read,uintptr_t& component,uintptr_t& state){
    auto pointer=[&](uintptr_t at,uintptr_t& value){return read(at,&value,sizeof value)&&value&&(value&7)==0;};
    uintptr_t description=0,asset=0;
    unsigned char flags=0;
    return gadget && pointer(gadget+0x2e8,component) && pointer(component+0x48,description) &&
        read(description+0xe1,&flags,1) && (flags&4) && pointer(description+0xd0,asset) &&
        read(component+0xa8,&state,sizeof state) && !(state&7);
}
template<class Read,class Apply>
ClearResult tryClear(uintptr_t gadget,uint64_t rig,uint32_t scene,Receipt& receipt,Read read,Apply apply,
                     bool* wet=nullptr,bool acceptedDeposit=false){
    if(wet)*wet=false;
    uintptr_t component=0,state=0;
    if(!bloodState(gadget,read,component,state))return ClearResult::Unavailable;
    if(!state){receipt={};return ClearResult::AlreadyClean;}
    int count=0,work=0;
    float level=0,baseline=0;
    if(!read(state+0x714,&level,sizeof level) || !std::isfinite(level) ||
       !read(state+0x710,&baseline,sizeof baseline) || !std::isfinite(baseline) ||
       !read(state+0x700,&count,sizeof count) || count<0 || count>16 ||
       !read(state+0x738,&work,sizeof work))return ClearResult::Unavailable;
    if(work!=0)return ClearResult::Busy;
    const bool known=receipt.gadget==gadget && receipt.state==state && receipt.rig==rig && receipt.scene==scene;
    if(level<=0 && count==0 && baseline==0){
        // Retirement zeroes the count before changing the submitted baseline
        // to -1. The stock absolute-zero setter clears these same fields and
        // its return clears the deposit witness. With a known live deposit,
        // let the game finish that operation before calling this surface dry.
        return acceptedDeposit?ClearResult::Busy:ClearResult::AlreadyClean;
    }
    // The native renderer consumes the count but leaves those 16 records in place.
    // A mark may already have reached the texture by the next gesture; the CPU
    // aggregate can be zero again by then. Sample only on a completed gesture.
    std::array<unsigned char,0x700> stamps;
    if(!read(state,stamps.data(),stamps.size()))return ClearResult::Unavailable;
    if(level<=0 && count==0 && baseline==-1 && known && !acceptedDeposit && stamps==receipt.stamps)
        return ClearResult::AlreadyClean;
    bool positive=level>0 || baseline>0 || acceptedDeposit;
    for(int i=0;i<16 && !positive;++i){
        // A changed positive native record since our own verified reset is
        // evidence even after retirement. Historical records on first sight are not.
        if(i>=count && (!known || !std::memcmp(stamps.data()+i*0x70,receipt.stamps.data()+i*0x70,0x70)))continue;
        float strength=0;
        std::memcpy(&strength,stamps.data()+i*0x70+0x58,sizeof strength);
        positive=strength>0;
    }
    apply(component,1,0.f);
    uintptr_t currentState=0;
    if(!read(component+0xa8,&currentState,sizeof currentState) || currentState!=state ||
       !read(state+0x710,&baseline,sizeof baseline) || baseline!=0 ||
       !read(state+0x714,&level,sizeof level) || level!=0 ||
       !read(state+0x700,&count,sizeof count) || count!=0)return ClearResult::Unconfirmed;
    receipt={gadget,state,rig,scene,stamps};
    if(wet)*wet=positive;
    return ClearResult::Cleared;
}

// Some equipped models have more than one independently stained render component.
// The engine keeps each mask, scalar and outstanding GPU-work count on that component.
struct WipeResult {
    ClearResult result=ClearResult::Unavailable;
    Parts parts{};
    CleanMaterial::Serials before{};
    bool exposedBlood=false,sameSections=false,unreadableSection=false;
    unsigned wet=0,cleared=0,renderable=0,newDeposits=0;
};
template<class Read,class Apply> WipeResult clearEquipped(uintptr_t held,uint64_t rig,uint32_t scene,
        std::array<Receipt,std::tuple_size<Parts>::value>& previous,CleanMaterial& material,Read read,Apply apply,
        WipeProgress* pending=nullptr,bool bind=false){
    WipeResult out;
    auto parts=partsOf(held,read);
    WipeProgress local;
    auto& progress=pending?*pending:local;
    std::array<uintptr_t,std::tuple_size<Parts>::value> states{};
    for(unsigned i=0;i<parts.size();++i){
        const auto part=parts[i];
        uintptr_t component=0;
        if(!part.component || !bloodState(part.entity,read,component,states[i]) || component!=part.component)
            parts[i]={};
        if(progress.started && (parts[i].component!=progress.original[i].component ||
           parts[i].entity!=progress.original[i].entity || states[i]!=progress.entries[i].state)) {
            out.result=ClearResult::Unavailable;
            return out;
        }
    }
    out.parts=parts;
    out.sameSections=true;
    if(bind)material.watch(held,parts,rig,scene);
    out.before=material.serials();
    if(!progress.started){
        progress.original=parts;progress.started=true;
        for(unsigned i=0;i<parts.size();++i){
            progress.entries[i].state=states[i];
            progress.entries[i].depositAtStart=progress.whenRecognized.before(parts[i].component,out.before[i]);
        }
    }
    for(unsigned i=0;i<parts.size();++i){
        if(!parts[i].component || !states[i] || progress.entries[i].finished)continue;
        if(out.before[i]!=progress.entries[i].depositAtStart)continue;
        int work=0;
        if(read(states[i]+0x738,&work,sizeof work) && work!=0){out.result=ClearResult::Busy;return out;}
    }
    for(unsigned i=0;i<out.parts.size();++i){
        const Part part=out.parts[i];
        if(!part.component)continue;
        // A retry belongs to the blood observed before this physical wipe.
        // The absolute native setter cannot remove that blood separately
        // from a newly landed stamp on the same component. Keep the new hit.
        if(material.depositSerial[i].load(std::memory_order_acquire)!=progress.entries[i].depositAtStart){
            ++out.newDeposits;continue;
        }
        if(progress.entries[i].finished){++out.renderable;continue;}
        const bool exposed=!material.owner(part.component,rig,scene);
        bool wet=false;
        const auto current=tryClear(part.entity,rig,scene,previous[i],read,apply,&wet,material.stained(held,part.component,rig,scene));
        if(current!=ClearResult::Cleared && current!=ClearResult::AlreadyClean){
            out.parts[i].component=0;
            if(current==ClearResult::Unconfirmed || current==ClearResult::Busy)out.result=current;
            else out.unreadableSection=true;
            continue;
        }
        ++out.renderable;
        progress.entries[i].finished=true;
        if(bind){
            if(wet && exposed && progress.sample)
                material.wipeToken[i].store(progress.sample,std::memory_order_release);
            material.markOne(held,part.component,rig,scene,i,out.before[i]);
        }
        if(current==ClearResult::Cleared)++out.cleared;
        if(wet){
            ++out.wet;
            out.exposedBlood|=exposed;
            progress.entries[i].clearedVisibleBlood=exposed;
        }
    }
    if(!out.unreadableSection && out.result==ClearResult::Unavailable){
        if(out.newDeposits)out.result=ClearResult::NewDeposit;
        else if(out.renderable)out.result=out.cleared?ClearResult::Cleared:ClearResult::AlreadyClean;
    }
    return out;
}
}
