#pragma once
/*
MIT License

Copyright (c) 2026 endynamoo

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

// Environmental metal-katana blade impact sparks. No combat calls or simulation. Adapted from
// endynamoo/tsushimavr @ 9ddd89e7c23edc17d029be7d778239dab74da671, SparkMath.h. No game or Windows code here, so it can be tested on
// its own (sparks_selftest).
//
// Where each spark is depends only on the burst and its age, so nothing has to be kept from
// image to image. Like the highlight, they are worked out with the very camera that an image
// is drawn with. Both images of a stereo pair have to show the same age: at 9 m/s, a spark
// moves 6 cm in 7 ms, and would be in two places.

#include <cmath>
#include <cstdint>

namespace world_sparks {

inline constexpr int kSparks = 16;
inline constexpr int kMaxStreaks = 28; // room for the finer droplets around a fresh cut
inline constexpr float kLongest = 0.26f;     // s that a spark lasts, at most
inline constexpr float kStreak = 0.035f;    // s of its way that is drawn behind it
inline constexpr float kSlowest = 0.7f;   // m/s at first, for the strongest burst
inline constexpr float kFastest = 1.9f;
inline constexpr float kDrag = 4.0f;        // 1/s
inline constexpr float kGravity = 9.8f;   // m/s^2
inline constexpr float kRadius = 0.0015f;      // cm: the bright middle of a streak
inline constexpr float kFlash = 0.018f;      // cm: the flash of the strongest burst
inline constexpr float kFlashFade = 0.06f;  // s
inline constexpr float kFlashEnd = 0.10f;   // s
inline constexpr float kNearest = 0.05f;     // cm in front of the eye

struct Burst {
    float at[3] = {};    // in the world (metres)
    float away[3] = {};  // where most of them go: any length, and 0 is up
    float power = 0.0f;  // 0 (off) to 1
    uint32_t seed = 0;
};

// In one image, as in GlowMath.h: X and Y are 0 in the middle, up is +1 at the top, and X
// has the same units as Y.
struct Shown {
    float strength = 0.0f;  // 0: nothing to draw
    float aspect = 1.0f;
    float flash[4] = {};             // X, Y, radius and brightness
    float streak[kMaxStreaks][4] = {};   // its tail, and then its head
    float look[kMaxStreaks][2] = {};     // radius and brightness; 0 is not shown
};

// The same number for the same three, from 0 up to 1.
inline float Random(uint32_t seed, int spark, int use) {
    uint32_t x = seed * 2654435761u + static_cast<uint32_t>(spark) * 40503u +
                 static_cast<uint32_t>(use) * 9176411u + 1u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x >> 8) / 16777216.0f;
}

inline float Life(const Burst& burst, int spark) {
    return kLongest * (0.4f + 0.6f * Random(burst.seed, spark, 4));
}

// Where a spark is in the world.
inline void Place(const Burst& burst, int spark, float age, float out[3]) {
    float way[3], size = 0.0f, away = 0.0f;
    for (float v : burst.away) {
        away += v * v;
    }
    away = std::sqrt(away);
    for (int k = 0; k < 3; ++k) {
        const float main = away > 1.0e-4f ? burst.away[k] / away : k == 2 ? 1.0f : 0.0f;
        way[k] = 0.5f * main + 2.0f * Random(burst.seed, spark, k) - 1.0f;
        size += way[k] * way[k];
    }
    // Keep the emitted hemisphere outside the confirmed contact plane.
    float inward=0;for(int k=0;k<3;++k)inward+=way[k]*(away>1e-4f?burst.away[k]/away:float(k==2));
    if(inward<0){size=0;for(int k=0;k<3;++k){way[k]-=2*inward*(away>1e-4f?burst.away[k]/away:float(k==2));size+=way[k]*way[k];}}
    size = std::fmax(0.05f, std::sqrt(size));
    const float speed = (kSlowest + (kFastest - kSlowest) * Random(burst.seed, spark, 3)) *
                        (0.5f + 0.5f * burst.power);
    const float gone = (1.0f - std::exp(-kDrag * age)) / kDrag;
    for (int k = 0; k < 3; ++k) {
        out[k] = burst.at[k] + way[k] / size * speed * gone;
    }
    out[2] -= 0.5f * kGravity * age * age;
}

// Room-from-world anchor of the exact eye image. The anchor basis maps OpenXR
// metres into game world units; no head/yaw-only approximation is used.
struct Camera {
    float origin[3]{}, basis[9]{}, q[4]{0,0,0,1}, p[3]{}, fov[4]{};
    float units=0;
};
// The pixels were captured at raw, but may be published/reprojected at another
// room pose. Evaluate their shown camera back in the CAPTURE anchor. This is
// raw * inverse(published) * shown, not a guessed current player/head anchor.
inline bool InCaptureAnchor(Camera &c,const float rawQ[4],const float rawP[3],
                            const float publishedQ[4],const float publishedP[3]){
    const auto multiply=[](const float *a,const float *b,float *o){
        o[0]=a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1];
        o[1]=a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0];
        o[2]=a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3];
        o[3]=a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2];
    };
    float nq=0,np=0;for(int i=0;i<4;++i){nq+=rawQ[i]*rawQ[i];np+=publishedQ[i]*publishedQ[i];}
    if(!(nq>.99f&&nq<1.01f&&np>.99f&&np<1.01f))return false;
    const float inverse[4]={-publishedQ[0],-publishedQ[1],-publishedQ[2],publishedQ[3]};
    float q[4],shown[4];multiply(rawQ,inverse,q);multiply(q,c.q,shown);
    float v[3];for(int i=0;i<3;++i)v[i]=c.p[i]-publishedP[i];
    const float t[3]={2*(q[1]*v[2]-q[2]*v[1]),2*(q[2]*v[0]-q[0]*v[2]),2*(q[0]*v[1]-q[1]*v[0])};
    const float cross[3]={q[1]*t[2]-q[2]*t[1],q[2]*t[0]-q[0]*t[2],q[0]*t[1]-q[1]*t[0]};
    for(int i=0;i<3;++i){c.p[i]=rawP[i]+v[i]+q[3]*t[i]+cross[i];if(!std::isfinite(c.p[i]))return false;}
    for(int i=0;i<4;++i)c.q[i]=shown[i];
    return true;
}
inline bool ToImage(const float world[3], const Camera &c, float, float *x,float *y,float *scale,float *depthOut=nullptr) {
    const float *m=c.basis;
    const float det=m[0]*(m[4]*m[8]-m[5]*m[7])-m[1]*(m[3]*m[8]-m[5]*m[6])+m[2]*(m[3]*m[7]-m[4]*m[6]);
    if(!(c.units>0)||!std::isfinite(det)||std::fabs(det)<1e-6f)return false;
    float w[3];for(int k=0;k<3;++k)w[k]=world[k]*c.units-c.origin[k];
    float r[3]={
      ((m[4]*m[8]-m[5]*m[7])*w[0]+(m[2]*m[7]-m[1]*m[8])*w[1]+(m[1]*m[5]-m[2]*m[4])*w[2])/det-c.p[0],
      ((m[5]*m[6]-m[3]*m[8])*w[0]+(m[0]*m[8]-m[2]*m[6])*w[1]+(m[2]*m[3]-m[0]*m[5])*w[2])/det-c.p[1],
      ((m[3]*m[7]-m[4]*m[6])*w[0]+(m[1]*m[6]-m[0]*m[7])*w[1]+(m[0]*m[4]-m[1]*m[3])*w[2])/det-c.p[2]};
    const float norm=c.q[0]*c.q[0]+c.q[1]*c.q[1]+c.q[2]*c.q[2]+c.q[3]*c.q[3];
    if(!(norm>.99f&&norm<1.01f))return false;
    const float u[3]={-c.q[0],-c.q[1],-c.q[2]};
    const float t[3]={2*(u[1]*r[2]-u[2]*r[1]),2*(u[2]*r[0]-u[0]*r[2]),2*(u[0]*r[1]-u[1]*r[0])};
    float e[3]={r[0]+c.q[3]*t[0]+u[1]*t[2]-u[2]*t[1],r[1]+c.q[3]*t[1]+u[2]*t[0]-u[0]*t[2],r[2]+c.q[3]*t[2]+u[0]*t[1]-u[1]*t[0]};
    const float l=std::tan(c.fov[0]),rr=std::tan(c.fov[1]),up=std::tan(c.fov[2]),down=std::tan(c.fov[3]),depth=-e[2];
    if(!(depth>=kNearest)||!(rr>l+.02f&&up>down+.02f)||!std::isfinite(e[0]+e[1]+depth+l+rr+up+down))return false;
    const float aspect=(rr-l)/(up-down);
    *x=((2*e[0]/depth-l-rr)/(rr-l))*aspect;
    *y=(2*e[1]/depth-up-down)/(up-down);
    // Uniform scale is the established anchor contract. Fail closed if corrupt.
    const float s0=std::sqrt(m[0]*m[0]+m[3]*m[3]+m[6]*m[6]);
    const float s1=std::sqrt(m[1]*m[1]+m[4]*m[4]+m[7]*m[7]);
    const float s2=std::sqrt(m[2]*m[2]+m[5]*m[5]+m[8]*m[8]);
    if(!(s0>0)||det<=0||std::fabs(s1-s0)>s0*.01f||std::fabs(s2-s0)>s0*.01f)return false;
    for(int i=0;i<3;++i)for(int j=i+1;j<3;++j)
        if(std::fabs(m[i]*m[j]+m[3+i]*m[3+j]+m[6+i]*m[6+j])>s0*s0*.01f)return false;
    *scale=2*c.units/(s0*depth*(up-down));
    if(depthOut)*depthOut=depth;
    return std::isfinite(*x+*y+*scale);
}

// Stay on the physical blade. Prefer the stroke end while it is well inside
// both views; when the tip leaves the view, shed from exposed steel closer to
// the guard. A blade wholly outside both views still emits where it really is.
inline float bladeEmission(const float guard[3],const float tip[3],const Camera (&eyes)[2],float preferred) {
    float best=preferred,bestScore=-1.f;
    for(int i=0;i<=12;++i){
        const float t=i==0?preferred:.12f+.76f*float(i-1)/11.f;
        float p[3];for(int k=0;k<3;++k)p[k]=guard[k]+t*(tip[k]-guard[k]);
        float margin=1.f;
        for(const auto &eye:eyes){
            float x=0,y=0,scale=0;
            if(!ToImage(p,eye,0,&x,&y,&scale)){margin=-1.f;break;}
            const float aspect=(std::tan(eye.fov[1])-std::tan(eye.fov[0]))/
                               (std::tan(eye.fov[2])-std::tan(eye.fov[3]));
            margin=std::fmin(margin,1.f-std::fmax(std::fabs(x)/aspect,std::fabs(y)));
        }
        if(margin<0.f)continue;
        const float score=std::fmin(margin,.25f)-.08f*std::fabs(t-preferred);
        if(score>bestScore){bestScore=score;best=t;}
        if(i==0 && margin>=.25f)break;
    }
    return best;
}

// False when there is nothing to show.
inline bool Project(const Burst& burst, float age, const Camera &camera, float tanH,
                    float tanV, Shown* out) {
    *out = Shown();
    if (!(burst.power > 0.0f && burst.power <= 1.0f) || !(age >= 0.0f && age < kLongest) ||
        !(tanH > 0.01f) || !(tanV > 0.01f)) {
        return false;
    }
    const float bright = 0.5f + 0.5f * burst.power;
    bool any = false;
    float scale = 0.0f;
    if (age < kFlashEnd &&
        ToImage(burst.at, camera, tanV, &out->flash[0], &out->flash[1], &scale)) {
        out->flash[2] = kFlash * bright * scale;
        out->flash[3] = bright * std::exp(-age / kFlashFade);
        any = true;
    }
    for (int i = 0; i < kSparks; ++i) {
        const float left = 1.0f - age / Life(burst, i);
        float head[3], tail[3], tailScale = 0.0f;
        Place(burst, i, age, head);
        Place(burst, i, std::fmax(0.0f, age - kStreak), tail);
        if (left > 0.0f &&
            ToImage(tail, camera, tanV, &out->streak[i][0], &out->streak[i][1], &tailScale) &&
            ToImage(head, camera, tanV, &out->streak[i][2], &out->streak[i][3], &scale)) {
            out->look[i][0] = kRadius * scale;
            out->look[i][1] = bright * left * left;
            any = true;
        }
    }
    out->aspect = tanH / tanV;
    out->strength = any ? 1.0f : 0.0f;
    return any;
}

// A blade shedding liquid produces short, gravity-affected beads travelling
// along its motion. Sample once in world space, independent of eye and frame rate.
inline constexpr int kDrops=8;
inline constexpr float kDropTail=.007f;
inline void PlaceDrop(const Burst &b,int drop,float age,float out[3]){
    const float along=.65f+1.05f*Random(b.seed,drop,3);
    for(int k=0;k<3;++k){
        const float spread=(Random(b.seed,drop,k)-.5f)*.85f;
        out[k]=b.at[k]+(b.away[k]*along+spread)*age;
    }
    out[2]-=.5f*kGravity*age*age;
}
inline bool ProjectDrops(const Burst &b,float age,const Camera &camera,float tanH,float tanV,Shown *out){
    *out=Shown{};
    if(!(age>=0&&age<kLongest&&tanH>.01f&&tanV>.01f))return false;
    out->aspect=tanH/tanV;
    for(int i=0;i<kDrops;++i){
        const float life=.19f+.07f*Random(b.seed,i,4);
        if(age>=life)continue;
        float a[3],z[3],tailScale,headScale;
        PlaceDrop(b,i,age,z);PlaceDrop(b,i,std::fmax(0.f,age-kDropTail),a);
        auto &streak=out->streak[i];
        if(!ToImage(a,camera,tanV,&streak[0],&streak[1],&tailScale)||
           !ToImage(z,camera,tanV,&streak[2],&streak[3],&headScale))continue;
        out->look[i][0]=(.0018f+.0016f*Random(b.seed,i,5))*headScale;
        out->look[i][1]=.89f*std::fmin(1.f,(life-age)/.05f);
        out->strength=1.f;
    }
    return out->strength>0;
}

// How far the light of a streak and of the flash can be seen, in their own radiuses.
inline constexpr float kStreakReach = 8.5f;
inline constexpr float kFlashReach = 1.7f;
inline constexpr float kThinnest = 0.0012f;  // about a pixel, so that far ones do not flicker

// The part of the image that some of the sparks light up (left, bottom, right, top), so that
// only that has to be drawn. False if it is none of it.
inline bool Box(const Shown& shown, int first, int count, bool flash, float out[4], float reachFactor=kStreakReach) {
    out[0] = shown.aspect;
    out[1] = 1.0f;
    out[2] = -shown.aspect;
    out[3] = -1.0f;
    bool any = false;
    const auto add = [&](float x, float y, float reach) {
        if (!std::isfinite(x + y + reach)) {
            return;
        }
        out[0] = std::fmin(out[0], x - reach);
        out[1] = std::fmin(out[1], y - reach);
        out[2] = std::fmax(out[2], x + reach);
        out[3] = std::fmax(out[3], y + reach);
        any = true;
    };
    if (flash && shown.flash[3] > 0.0f) {
        add(shown.flash[0], shown.flash[1], kFlashReach * shown.flash[2]);
    }
    for (int i = first; i < first + count && i < kMaxStreaks; ++i) {
        if (shown.look[i][1] > 0.0f) {
            const float reach = reachFactor * std::fmax(shown.look[i][0], kThinnest);
            add(shown.streak[i][0], shown.streak[i][1], reach);
            add(shown.streak[i][2], shown.streak[i][3], reach);
        }
    }
    out[0] = std::fmax(out[0], -shown.aspect);
    out[1] = std::fmax(out[1], -1.0f);
    out[2] = std::fmin(out[2], shown.aspect);
    out[3] = std::fmin(out[3], 1.0f);
    return any && out[0] < out[2] && out[1] < out[3];
}

// Where the 3D view is in a window (left, top, width, height, in pixels): all of it, apart from
// bars at the sides or at the top. `image` is the whole window's frustum
// (cameramath::ImageTangents). False if any of it is unreadable.
inline bool Region(float viewTanH, float viewTanV, float imageTanH, float imageTanV, float width,
                   float height, float out[4]) {
    if (!(viewTanH > 0.01f && viewTanV > 0.01f && width >= 1.0f && height >= 1.0f) ||
        !(imageTanH >= viewTanH && imageTanV >= viewTanV) ||
        !std::isfinite(imageTanH + imageTanV + width + height)) {
        return false;
    }
    out[2] = width * viewTanH / imageTanH;
    out[3] = height * viewTanV / imageTanV;
    out[0] = 0.5f * (width - out[2]);
    out[1] = 0.5f * (height - out[3]);
    return true;
}

// Keeps the burst and its age for the second image of a stereo pair. `pair` is 0 without one.
class ForPair {
public:
    void Update(uint64_t pair, const Burst& burst, float age) {
        if (pair == 0 || pair != pair_) {
            burst_ = burst;
            age_ = age;
        }
        pair_ = pair;
    }
    const Burst& burst() const { return burst_; }
    float age() const { return age_; }

private:
    uint64_t pair_ = 0;
    Burst burst_;
    float age_ = -1.0f;
};

}  // namespace tsv::sparks
