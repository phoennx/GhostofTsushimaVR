#pragma once
#include <atomic>
#include <stdint.h>

// The game replaces its ranged item on its own (e.g. learning a new item).
// A grip asks for the selected bow / tube. The joint alone cannot acknowledge
// that request: THROW is also attached to joint 639 during aim.
namespace ranged_slot {
using Time = uint64_t;
enum class Seen : unsigned { Unknown, OtherHand, ThrowStowed, ThrowHand };

struct Evidence {
    bool inHand=false, stowed=false, other=false;
    void add(int slot,int joint) {
        // 13 stays present even with THROW. It is not an equipped bow.
        if(slot==12) {
            inHand |= joint==639;
            stowed |= joint==10;
        } else if(slot==10 || slot==11) other |= joint==639;
    }
    Seen result() const {
        if(other)return inHand?Seen::Unknown:Seen::OtherHand;
        return inHand?Seen::ThrowHand:stowed?Seen::ThrowStowed:Seen::Unknown;
    }
};
inline bool wrong(Seen s){return s==Seen::ThrowStowed || s==Seen::ThrowHand;}

// Only the mapper starts sessions. Only the game thread publishes evidence.
// A slow game tick finishing after release can't acknowledge the next grip.
// No game pointer or pose crosses between threads.
struct Channel {
    static constexpr Time ttl=180;
    std::atomic<Time> request{0}, answer{0};
    static Time pack(Time ms,unsigned id,Seen state=Seen::Unknown){
        return (ms<<18)|(Time(id&65535u)<<2)|unsigned(state);
    }
    static unsigned token(Time value){return unsigned((value>>2)&65535u);}
    static bool fresh(Time value,Time now){
        const Time ms=value>>18;
        return value && now>=ms && now-ms<=ttl;
    }
    unsigned active(Time now) const {
        const Time r=request.load();
        return fresh(r,now)?token(r):0;
    }
    Seen read(Time now,unsigned id) const {
        const Time a=answer.load();
        return id && token(a)==id && fresh(a,now)?Seen(a&3u):Seen::Unknown;
    }
};

struct Step {
    bool dpad=false, inhibit=false, pressed=false, completed=false;
    bool confirmed=false, exhausted=false;
};
struct Restore {
    unsigned id=0, tries=0;
    bool active=false, demanded=false, warned=false;
    Time start=0, press=0, release=0;
    Seen last=Seen::Unknown;
    void stop(Channel &ch){
        if(active){ch.request.store(0);active=false;}
    }
    void startGrip(){
        if(!(id=(id+1)&65535u))++id;
        active=true; tries=0; demanded=warned=false;
        start=press=release=0; last=Seen::Unknown;
    }
    // Normal timing: aim 150 ms, one 150 ms selection, settle for 150 ms.
    // Base the last two intervals on an actual button sample. A hitch cannot
    // make the whole press disappear. Reissue only on fresh positive evidence.
    Step poll(Time now,Seen seen,bool cachedThrow,bool lt,bool manual,bool afterLoad=false){
        Step out;
        if(manual){
            tries=0; demanded=warned=false; start=press=0; release=now;
        }
        const bool missed=wrong(seen);
        if(seen==Seen::OtherHand && !afterLoad){
            out.confirmed=wrong(last) || demanded || tries>0;
            tries=0; demanded=warned=false;
            if(!press)start=0;
        } else if(missed) demanded=true;
        if(seen!=Seen::Unknown)last=seen;
        // Missing or ambiguous scans cannot acknowledge a replacement.
        // Protect the trigger without generating input from stale data.
        const bool unconfirmed=wrong(last);
        if(manual){
            out.inhibit=unconfirmed;
            return out;
        }
        const bool initial=tries==0 && !release && (afterLoad || (cachedThrow && seen!=Seen::OtherHand));
        const bool ready=!release || (now>=release && now-release>=320);
        if(!lt){
            if(!press)start=0;
            out.inhibit=initial || unconfirmed || press || (release && now-release<150);
            return out;
        }
        if(!press && !start && ready && tries<3 && (initial || missed)) start=now;
        // Do not turn a transient observation or an old menu sample into input.
        if(!press && start && !initial && !missed) start=0;
        if(start && !press && now>=start && now-start>=150){
            press=now; ++tries; out.pressed=true;
        }
        if(press){
            if(now-press<150)out.dpad=true;
            else{start=press=0;release=now;out.completed=true;}
        }
        if(missed && tries==3 && !press && ready && !warned && !out.completed){
            warned=true;out.exhausted=true;
        }
        out.inhibit=start || unconfirmed || (release && now-release<150);
        return out;
    }
};

// A delayed asset is not a permanent failure. Rate-limit after the normal
// half-second equip interval instead of abandoning the rest of this grip.
struct ModelWait {
    Time from=0, next=0;
    bool reported=false;
    bool due(Time now) {
        if(next && now<next)return false;
        if(!from)from=now;
        next=now+(now-from>=500?100:15);
        return true;
    }
    bool late(Time now) {
        if(reported || !from || now-from<500)return false;
        return reported=true;
    }
};
// The game reads the right stick click as Concentration only while it aims.
// Without that aim the same click is crouch / stand. Time the aim button the
// game was really sent: a raise, a recovery release or a gap in the pad
// stream starts the wait again. A request is kept until its deadline and
// pressed once, never while the aim is off.
struct FocusTap {
    static constexpr Time settleMs=400, waitMs=900, pressMs=80, gapMs=200;
    Time aimFrom=0, pressFrom=0, last=0;
    bool aiming=false, pressing=false;
    // aimSent: the aim button in this same pad sample. ready: no selection is
    // being repaired. until: the deadline of the request, 0 = none.
    bool step(Time now,bool aimSent,bool ready,Time &until){
        if(last && (now<last || now-last>gapMs))aiming=pressing=false;
        last=now;
        if(!aimSent)aiming=pressing=false;
        else if(!aiming){aiming=true;aimFrom=now;}
        if(!ready || now-pressFrom>=pressMs)pressing=false;
        if(pressing || (until && now>=until))until=0;
        if(until && aiming && ready && now-aimFrom>=settleMs){
            until=0;pressing=true;pressFrom=now;
        }
        return pressing;
    }
};

// A crouch click accepted before the weapon came up finishes its own press
// before the aim begins. from: when that press starts. before: the weapon was
// not up when the stick was clicked.
inline bool finishClick(Time now,Time from,Time pressMs,bool before){
    return before && from && now<=from+pressMs;
}
} // namespace ranged_slot
