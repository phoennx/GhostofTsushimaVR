#pragma once
#include <cmath>
namespace movement_policy {
constexpr float degrees = 57.295779513f;
inline float wrap(float x) { return std::remainder(x, 360.0f); }
// Ground locomotion uses projected forward, never forward + head-up: adding
// the up vector lets head roll steer the stick and the body sideways.
struct Heading {
    float yaw = 0, turn = 0;
    bool valid = false, held = false;
    void reset() { valid = false; held = false; }
    bool update(float x, float y, float z, float userTurn, float fallbackYaw) {
        if (!std::isfinite(x+y+z+userTurn+fallbackYaw)) return false;
        const float horizontal = std::sqrt(x*x+y*y), length = std::sqrt(x*x+y*y+z*z);
        if (length < 1e-5f) return false;
        const float h = horizontal / length;
        if (!valid) { yaw = h > .17364818f ? std::atan2(y,x)*degrees : fallbackYaw; turn = userTurn; valid = true; }
        // Only hold near the vertical singularity (80 deg); release at 75 deg.
        // Looking down at a weapon at 45-70 degrees must still allow normal yaw.
        if (h < .17364818f) held = true; else if (h > .25881905f) held = false;
        if (held) yaw = wrap(yaw + wrap(userTurn-turn));
        else yaw = std::atan2(y,x)*degrees;
        turn = userTurn; return true;
    }
};
// A headset's projected forward can be almost zero when looking at one's
// feet. Its left axis remains horizontal there. Use that axis only for the
// drawn torso, fading in from 55 to 75 degrees. Never feed roll into the
// stick direction or turn the camera. The basis belongs to the centre head
// pose, not either of the (possibly canted) eyes.
struct TorsoAim {
    float pitch=NAN, yaw=NAN;    // degrees, radians
    static TorsoAim from(const float *m) {
        const float x=m[0],y=m[1],z=m[2],sx=m[5],sy=-m[4];
        if(!std::isfinite(x+y+z+sx+sy))return {INFINITY,NAN};
        const float h=std::sqrt(x*x+y*y), s=std::sqrt(sx*sx+sy*sy);
        if(!std::isfinite(h+s)||h*h+z*z<1e-6f)return {INFINITY,NAN};
        const float pitch=std::atan2(z,h)*degrees;
        if(pitch>=-55.f)return {pitch,h>1e-4f?std::atan2(y,x):NAN};
        if(s<1e-4f)return {pitch,NAN};
        if(pitch<=-75.f)return {pitch,std::atan2(sy,sx)};
        const float f=(-55.f-pitch)*.05f, w=f*f*(3.f-2.f*f);
        const float a=(1.f-w)*x/h+w*sx/s,b=(1.f-w)*y/h+w*sy/s;
        return {pitch,a*a+b*b>.01f?std::atan2(b,a):NAN};
    }
};
inline void rotate(float &x, float &y, float relativeYaw) {
    const float a = relativeYaw / degrees, c = std::cos(a), s = std::sin(a), ox = x;
    x = ox*c-y*s; y = ox*s+y*c;
}
inline float intendedYaw(float basis, float x, float y) {
    return wrap(basis + std::atan2(-x,y)*degrees);
}
}
