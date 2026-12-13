#pragma once
#include <cmath>
#include <atomic>
#include <cstdint>
// 30 Nov (owner: "I tried to sheathe my sword to do a heavenly move but kept missing - was it because my body wasn't properly turned to face my headset
// rotation"; "MAKE THE SHEATHE HIP CHANGE BUT VISUALLY STILL HAVE IT SHEATHE AT THE REGULAR LOCATION"). With the katana out Jin stands in his sword
// stance: in the owner's fight his hips were 24 - 37 cm behind and 11 - 19 cm left of the view and turned 27 - 51 deg, so the scabbard on Jin's hip was
// not where a scabbard on the player's own hip would be. This gives that second place: Jin's scabbard line (its mouth point and its direction) carried
// rigidly - a turn about the world's up and a level move - from where his hips ARE to where they would be under the player: the hips' middle `back`
// behind the head along the drawn heading, the hips' line (right hip -> left hip) square to that heading. Heights are kept. World z is up.
// The blade is only TAKEN there; it is still drawn going into Jin's scabbard (sword.h).
namespace sheath_own_hip {
// INPUT-010 / HAND-013. This is only a left-hand reach check. The two
// socket poses below and in sword::In still own all blade motion.
// LOCAL metres, Y up. The headset's level right vector stays usable looking
// down. Neither the animated pelvis nor the game's turn enters this frame.
struct MovingHip {
    float backCm=8.f,grabCm=0.f;
    template<class Pose,class Hand>
    float distanceCm(const Pose& head,const Hand& left)const{
        if((left.poseValid&21u)!=21u)return 1e9f; // tracked position and active squeeze
        const auto& q=head.q;
        const float norm=q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3];
        const float rx=1.f-2.f*(q[1]*q[1]+q[2]*q[2]),rz=2.f*(q[0]*q[2]-q[1]*q[3]);
        const float len=sqrtf(rx*rx+rz*rz);
        if(!(norm>.98f && norm<1.02f && len>.2f))return 1e9f;
        const auto& p=left.grip.p;
        const float x=100.f*(p[0]-head.p[0]),z=100.f*(p[2]-head.p[2]);
        const float side=-(x*rx+z*rz)/len,back=(z*rx-x*rz)/len,down=100.f*(head.p[1]-p[1]);
        if(!std::isfinite(side+back+down+backCm))return 1e9f;
        // Around the same 24 cm side / 65 cm drop as the other hip. Keep
        // the reach along the belt short. With 8 cm back and 12 cm radius
        // the center of the back and reaches past 22 cm belong to the pouch.
        auto outside=[](float v,float lo,float hi){return v<lo?lo-v:v>hi?v-hi:0.f;};
        const float a=outside(side,21.f,27.f),b=outside(back,backCm-7.f,backCm+2.f);
        const float c=outside(down,52.f,78.f);
        return sqrtf(a*a+b*b+c*c);
    }
};
// The controller poll may observe the next squeeze before the game tick.
// Share eligibility, never the previous hand position. Test the new sample
// again so moving from the hip to the actual pouch does not reserve it.
struct MovingOffer {
    std::atomic<MovingHip> zone{MovingHip{}};
    std::atomic<uint64_t> until{0};
    void clear(){until=0;}
    void offer(MovingHip hip,uint64_t now){zone=hip;until=now+100;}
    template<class Pose,class Hand>
    bool reserves(uint64_t now,int64_t headTime,int64_t handTime,const Pose& head,const Hand& left)const{
        if(headTime<=0 || handTime!=headTime || now>=until.load())return false;
        const auto hip=zone.load();
        return hip.distanceCm(head,left)<hip.grabCm;
    }
};
struct Out { float mouth[3], axis[3]; float movedCm = 0.0f, turnDeg = 0.0f; bool ok = false; };
// head: the player's head (world). heading: the drawn body's forward (world, level, any length). hipsMid / hipsLine: Jin's hips as drawn (world).
// back: how far behind the head the hips' middle belongs (world units). unitsPerCm for the report only.
inline Out place(const float *head, const float *heading, const float *hipsMid, const float *hipsLine, float back, const float *railMouth, const float *railAxis, float unitsPerCm) {
    Out o; const float fl = sqrtf(heading[0] * heading[0] + heading[1] * heading[1]), ll = sqrtf(hipsLine[0] * hipsLine[0] + hipsLine[1] * hipsLine[1]);
    if (!(fl > 1e-4f) || !(ll > 1e-4f) || !(unitsPerCm > 0.0f)) return o;
    const float F[2] = {heading[0] / fl, heading[1] / fl}, L[2] = {-F[1], F[0]};                     // left = up x forward
    const float th = atan2f((hipsLine[0] * F[0] + hipsLine[1] * F[1]) / ll, (hipsLine[0] * L[0] + hipsLine[1] * L[1]) / ll);   // the left hip this far forward of square
    const float c = cosf(th), s = sinf(th);                                                           // turning by +th brings the hips' line onto L
    auto rot = [&](const float *v, float *r) { r[0] = v[0] * c - v[1] * s; r[1] = v[0] * s + v[1] * c; r[2] = v[2]; };
    const float P[3] = {head[0] - F[0] * back, head[1] - F[1] * back, hipsMid[2]};
    const float d[3] = {railMouth[0] - hipsMid[0], railMouth[1] - hipsMid[1], railMouth[2] - hipsMid[2]}; float r[3]; rot(d, r);
    for (int k = 0; k < 3; k++) o.mouth[k] = P[k] + r[k]; rot(railAxis, o.axis);
    o.movedCm = sqrtf((o.mouth[0] - railMouth[0]) * (o.mouth[0] - railMouth[0]) + (o.mouth[1] - railMouth[1]) * (o.mouth[1] - railMouth[1])) / unitsPerCm; o.turnDeg = th * 57.2957795f;
    o.ok = std::isfinite(o.mouth[0] + o.mouth[1] + o.mouth[2] + o.axis[0] + o.axis[1] + o.axis[2] + o.movedCm) && o.movedCm < 150.0f; return o; }
}
