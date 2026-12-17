#pragma once
#include <cmath>
#include <cwchar>
#include "world_scale.h"

// HAND-013. Only acquisition uses the rising edge. Attachment, draw, release
// and hover feedback keep their own geometry and analog thresholds.
namespace grab_zone {
struct Grip { bool down, pressed; };
inline Grip sample(bool& wasDown, bool valid, float squeeze, float on, float off, bool releaseBelow=false) {
    if (!valid || !std::isfinite(squeeze)) {
        // Neither a release nor a press. A tracked, open hand must rearm.
        wasDown = true;
        return {false, false};
    }
    const bool down = wasDown ? (releaseBelow ? squeeze>=off : squeeze>off) : squeeze>on;
    const bool pressed = down && !wasDown;
    wasDown = down;
    return {down, pressed};
}

// The pad mapper can return early or mask a squeeze for a menu, a scripted
// action, or another input owner. Observe physical hands before those filters.
// Only a tracked grip with an active squeeze action can arm or start a grab.
struct Pad {
    bool down[2]={true,true};
    std::uint64_t lastSample=0;
    void interrupt() { down[0]=down[1]=true;lastSample=0; }
    template<class Hand>
    unsigned read(const Hand (&hands)[2],bool live,bool fresh,std::uint64_t now,float on,float off) {
        if(!live || !lastSample || now-lastSample>=250)interrupt();
        unsigned mask=0;
        for (int h=0;h<2;++h) {
            const bool valid=live && (hands[h].poseValid&21u)==21u;
            if(sample(down[h],valid,hands[h].squeeze,on,off).pressed)mask|=1u<<h;
        }
        if (live && fresh)lastSample=now;
        return mask;
    }
};

// Custom targets use centimetres from the eyes along level right, up and
// forward. In a neutral OpenXR LOCAL frame forward is negative Z.
struct Zone {
    float xCm=0, yCm=0, zCm=0, radiusCm=0;
    bool enabled() const {
        return xCm>=-100 && xCm<=100 && yCm>=-150 && yCm<=75 &&
               zCm>=-100 && zCm<=100 && radiusCm>=2 && radiusCm<=60;
    }
    float radiusM() const { return radiusCm*.01f; }
    void centerM(const float eye[3], const float forward[3], float out[3]) const {
        out[0]=eye[0]+.01f*(-forward[2]*xCm+forward[0]*zCm);
        out[1]=eye[1]+.01f*yCm;
        out[2]=eye[2]+.01f*(forward[0]*xCm+forward[2]*zCm);
    }
    float distanceCm(const float eye[3], const float forward[3], const float hand[3]) const {
        float p[3]; centerM(eye,forward,p);
        const float x=hand[0]-p[0],y=hand[1]-p[1],z=hand[2]-p[2];
        return std::sqrt(x*x+y*y+z*z)*100.f;
    }
};

// Use the torso's current yaw offset from the HMD. Keep the previous
// throwables fallback to HMD yaw (or level LOCAL forward at the pole).
inline void bodyForward(const float q[4], float offset, float f[3]) {
    const float x=-2.f*(q[0]*q[2]+q[3]*q[1]),z=2.f*(q[0]*q[0]+q[1]*q[1])-1.f;
    const float len=std::sqrt(x*x+z*z);
    f[1]=0;
    if (!(len>1.e-4f)) { f[0]=0; f[2]=-1; return; }
    const float c=std::cos(offset),s=std::sin(offset);
    f[0]=(x*c+z*s)/len;
    f[2]=(z*c-x*s)/len;
}

// Read all four values as one record. A missing/malformed value or radius
// zero leaves the old item-specific shape and calibration in charge.
template<class Read> inline Zone load(const wchar_t* item, const Read& read) {
    auto value=[&](const wchar_t* field) {
        wchar_t key[64]{},text[64]{};
        std::swprintf(key,64,L"grab_%ls_%ls_cm",item,field);
        const auto n=read(key,text,64);
        if (!n || n>=63) return 1.e9f;
        return world_scale::finiteProfileNumber(text,1.e9f);
    };
    const Zone z{value(L"x"),value(L"y"),value(L"z"),value(L"radius")};
    return z.enabled() ? z : Zone{};
}
}
