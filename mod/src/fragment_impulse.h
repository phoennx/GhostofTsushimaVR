#pragma once
#include "dismemberment.h"

namespace death_fx {
// Cosmetic velocities in game centimetres per second. Both render paths
// use the same strike, mass class, lift and speed limit. The native piece
// keeps its authored shape, contacts, inertia and lifetime.
struct Launch { V3 velocity{},spin{}; float turn=0; };
inline Launch launch(Part piece,V3 dir,float speed){
    const float n=len(dir);
    if(!valid(dir) || !(n>.4f) || !std::isfinite(n) || !(speed>0 && speed<=60) ||
       piece==Part::None || unsigned(piece)>regions)return {};
    dir=mul(dir,1.f/n);
    const bool leg=piece==Part::LeftThigh || piece==Part::RightThigh;
    const bool full=piece==Part::LeftArm || piece==Part::RightArm;
    const bool small=piece==Part::LeftFoot || piece==Part::RightFoot ||
                     piece==Part::LeftHand || piece==Part::RightHand;
    const float response=leg?.89f:full?.95f:small?1.06f:1.f;
    const float rate=fminf(213.f,(69.f+7.2f*speed)*response);
    V3 velocity=mul(dir,rate);
    // A glancing cut gets a small lift. Keep the sense of downstrokes,
    // and never let an upward motion launch a piece metres into the air.
    velocity.z=fminf(196.f,fmaxf(-100.f,velocity.z*.87f+72.f*response));
    const float turn=fminf(8.75f,response*(2.95f+.40f*speed));
    const float nativeRate=.095f+.004f*turn;
    return {velocity,{-nativeRate*dir.y,nativeRate*dir.x,.06f*dir.z},turn};
}
} // namespace death_fx
