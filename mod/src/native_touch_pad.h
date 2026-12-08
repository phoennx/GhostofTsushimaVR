#pragma once
#include "game_layout.h"
#include <cstdint>
#include <cstring>

// GamepadXInput::Poll, with the game's own edge/dead-zone functions. Only used
// for a focused VR pad when the normal game's XInput -> GoTVR path was bypassed.
namespace native_touch_pad {
// Resolve after PE selection. A namespace-scope initializer can observe the
// zero-initialized layout and cache June offsets inside a November process.
inline unsigned pollRva(){return GV_RVA(0x498030);}
inline unsigned loaderReadyRva(){return GV_RVA(0x19b2678);}
inline unsigned nativeGateRva(){return GV_RVA(0x148595c);}
inline unsigned getStateRva(){return GV_RVA(0x19b2688);}
inline unsigned advanceRva(){return GV_RVA(0x497550);}
inline unsigned buttonRva(){return GV_RVA(0x4973d0);}
inline unsigned axisRva(){return GV_RVA(0x497a90);}
constexpr unsigned changedOffset=0x78, connectedOffset=0x79, stateOffset=0x80, packetOffset=0x118, slotOffset=0x11c;

struct Fresh {
    uint64_t sample=0, advanced=0;
    bool update(uint64_t now, uint64_t serial, bool active) {
        if(!active || !serial) { sample=0;advanced=0;return false; }
        if(serial!=sample) { sample=serial;advanced=now; }
        return now>=advanced && now-advanced<250;
    }
};

template<class T> inline T read(const unsigned char *p) {
    T value; std::memcpy(&value,p,sizeof value);return value;
}
template<class T> inline void write(unsigned char *p,T value) {std::memcpy(p,&value,sizeof value);}

struct Native {
    using Advance=void (*)(unsigned char *,unsigned char *);
    using Button=bool (*)(unsigned char *,bool,unsigned char *,unsigned);
    using Axis=bool (*)(unsigned char *,unsigned,short,short);
    Advance advance;
    Button button;
    Axis axis;
};

template<class G>
inline void deliver(unsigned char *pad,const Native &api,uint32_t packet,const G &g,bool force) {
    unsigned char *state=pad+stateOffset;
    const bool newlyConnected=!pad[connectedOffset];
    pad[connectedOffset]=1;
    api.advance(pad,state);
    if(!force && !newlyConnected && packet==read<uint32_t>(pad+packetOffset))return;
    bool changed=false;
    constexpr unsigned masks[]={1,2,4,8,16,32,64,128,256,512,4096,8192,16384,32768};
    for(unsigned i=0;i<sizeof(masks)/sizeof(masks[0]);++i)
        changed|=api.button(pad,(g.wButtons&masks[i])!=0,state,0x190+i);
    changed|=api.axis(pad,0,g.bLeftTrigger,0);
    changed|=api.axis(pad,1,g.bRightTrigger,0);
    changed|=api.axis(pad,2,g.sThumbLX,g.sThumbLY);
    changed|=api.axis(pad,3,g.sThumbRX,g.sThumbRY);
    pad[changedOffset]=changed;
    write(pad+packetOffset,packet);
}
}

