#pragma once
#include <cstdint>
#include <cstring>

// core_common: distinguish individual call sites, NOT all projections,
// controllers, markers, mode-7 scenes, or methods with the same argument size.
// The 8 words before each call are instructions and constants. No relocated
// object or native-function pointers. +0x10 past the aligned mask is the
// first instruction after the call descriptor. Indices are in words.
namespace activity_site {
using Word=std::uint32_t;
enum Site { Other, Focus, Marker0, Marker1, Marker2, Cut, Move, StickX, StickY, SpringX, SpringY };
constexpr Word projection=0x4281b, setup=0x581b, shot=0x381b, axis=0x3101b, button=0x1181b;
inline bool candidate(Word op,bool haiku,bool spring){
    return (haiku && (op==projection || op==setup || op==shot || op==axis)) ||
           (spring && op==button);
}
inline Site identify(Word op,const Word p[8],Word mask,const Word after[2]){
    auto match=[&](Word a,Word b,Word c,Word d,Word e,Word f,Word g,Word h){
        return p[0]==a && p[1]==b && p[2]==c && p[3]==d && p[4]==e &&
               p[5]==f && p[6]==g && p[7]==h;
    };
    switch(op){
    case projection: // Haiku, SDistPosXY against (0,0). NOT the camera pan.
        if(mask==1 && after[0]==0x1823 && after[1]==0x40401 &&
           match(0x18dc,0x48,0x824,0x100020a7,0x1023,0x824,0x1adc,8))return Focus;
        break;
    case setup: // IHaikuLine's three CUiMarker::SetMarkerPos calls
        if(mask==3 && after[0]==0x5823 && after[1]==0x824 &&
           match(0x1024,0x824,0x124,0x724,0x824,0x1adc,p[6],0x20350086)){
            switch(p[6]){case 0x18:return Marker0;case 0x20:return Marker1;case 0x28:return Marker2;}
        }
        break;
    case shot:
        if(after[0]!=0x3823)break;
        if(mask==7 && after[1]==2 && match(0x10,0x424,0x4000407,0x20,0xc24,0x824,0x11adc,0x48))return Cut;
        if(mask==0x3f && after[1]==0x3029 && match(0,0x8e,0x423,0x40401,8,0x824,0x11adc,0x48))return Move;
        break;
    case axis:
        if(mask==1 && after[0]==0xc23 && after[1]==0x305 &&
           match(0x305,p[1],0x424,0x40401,1,0x824,0x11adc,0x40)){
            if(p[1]==0x1c)return StickX;
            if(p[1]==0x20)return StickY;
        }
        break;
    case button: // Hot spring reflection. Leave both original results intact.
        if(mask==1 && after[0]==0x1723 && after[1]==0x1c002d){
            if(match(0x118002c,0x124,0x40401,0x68,0x424,0xc24,0x1adc,8))return SpringX;
            if(match(0xa8002b,0x124,0x40401,0x69,0x424,0xc24,0x1adc,8))return SpringY;
        }
        break;
    }
    return Other;
}
}
