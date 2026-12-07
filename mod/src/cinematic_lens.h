#pragma once
#include "particle_fov.h"

namespace cinematic_lens {
// The game's other cameras (downed, hwacha, manual orbit) share the VR
// projection but must not inherit cinematic optics from a shot just left.
inline bool shot(int view, bool tagged, bool cinematic, int reason, bool standoff) {
    if (standoff || view==2 || view==3) return false;
    // A scripted shot may begin with the hero parked (5), outside the
    // first-person camera radius (6), or animating in a mode-6 scene (12).
    return tagged || cinematic || view==1 || reason==5 || reason==6 || reason==12;
}

inline float lensInput(const particle_fov::AuthoredFov &owned,
                       std::uintptr_t camera, float live, bool fromCoc,
                       bool stereo, bool cinematic) {
    if (!fromCoc || !stereo || !cinematic) return live;
    return owned.forSimulation(camera, live);
}
}
