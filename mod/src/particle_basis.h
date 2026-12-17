#pragma once
#include <cmath>
#include <cstring>
#include <cstdint>

// The particle system's camera space, without the head's roll.
//
// Native 0x74F1F0 (the particle manager's per-tick global update, one caller: 0x74E651) copies the
// camera's world rows at camera+0x850..+0x88F into the start of the particle global constant block
// (SPsysGlobal.SCoordSpace, cb8 of the particle compute shaders) and derives the rest of that block
// from them. Whether the affected smoke/fog uses this block for its sprite basis still needs
// an effect-specific live comparison. In VR the mod writes the EYE camera here
// (cull_follows_head, BUG-35), including roll. The candidate remains default off.
//
// Rows are the game's: forward 0..2, left 4..6, up 8..10, position 12..14; the world is Z up.
// upright() keeps forward and position exactly and rebuilds left / up about the world's up, i.e. the
// same view with the roll taken out. Near straight up / down the roll is not defined: the original
// basis is blended back in there, so nothing snaps while looking up at falling leaves.
namespace particle_basis {
inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float len3(const float *a) { return std::sqrt(dot3(a, a)); }
// in / out: 16 floats (four rows of four). Returns false (out = in) when the input is not a usable basis.
inline bool upright(const float *in, float *out, float *rollDeg = nullptr) {
    std::memcpy(out, in, 64); if (rollDeg) *rollDeg = 0;
    const float fl = len3(in), ll = len3(in + 4), ul = len3(in + 8);
    if (!std::isfinite(fl + ll + ul) || fl < 1e-4f || ll < 1e-4f || ul < 1e-4f) return false;
    const float F[3] = {in[0] / fl, in[1] / fl, in[2] / fl}, L0[3] = {in[4] / ll, in[5] / ll, in[6] / ll};
    const float h = std::sqrt(F[0] * F[0] + F[1] * F[1]);            // how far from straight up / down
    if (h < 0.10f) return true;                                      // within ~6 degrees of vertical: as rendered
    const float L1[3] = {-F[1] / h, F[0] / h, 0.0f};                 // world up x forward, level
    const float U1[3] = {F[1] * L1[2] - F[2] * L1[1], F[2] * L1[0] - F[0] * L1[2], F[0] * L1[1] - F[1] * L1[0]};   // forward x left
    const float roll = std::atan2(dot3(L0, U1), dot3(L0, L1));
    if (rollDeg) *rollDeg = roll * 57.2957795f;
    float w = (h - 0.10f) / 0.15f; w = w < 0 ? 0 : w > 1 ? 1 : w; w = w * w * (3 - 2 * w);
    float L[3];
    // Blend the angle about forward, not opposite vectors. Forcing L1 when
    // L0 faces away caused a near-180-degree snap at the vertical cutoff.
    const float retained = roll * (1.0f - w);
    const float c = std::cos(retained), s = std::sin(retained);
    for (int i = 0; i < 3; i++) L[i] = L1[i] * c + U1[i] * s;
    const float U[3] = {F[1] * L[2] - F[2] * L[1], F[2] * L[0] - F[0] * L[2], F[0] * L[1] - F[1] * L[0]};
    for (int i = 0; i < 3; i++) { out[4 + i] = L[i] * ll; out[8 + i] = U[i] * ul; }
    return true;
}
// The temporary substitution around the native update. begin() saves the three rotation rows and
// writes the upright ones; end() puts the saved rows back ONLY if nobody else wrote the camera in
// between (a camera update that landed meanwhile is newer than what was saved and must win).
// Axial candidate: camera-facing cards keep world up through pitch as well as roll.
// The last horizontal heading is retained near the poles; no return to the pitched
// input there. This is particle simulation space only, never the rendered camera.
struct Heading { float x = 1, y = 0; bool valid = false; };
inline bool axial(const float *in, float *out, Heading &heading) {
    std::memcpy(out, in, 64);
    const float fl = len3(in), ll = len3(in + 4), ul = len3(in + 8);
    if (!std::isfinite(fl + ll + ul) || fl < 1e-4f || ll < 1e-4f || ul < 1e-4f) return false;
    const float h = std::hypot(in[0], in[1]);
    if (h / fl > 0.1f) { heading.x = in[0] / h; heading.y = in[1] / h; heading.valid = true; }
    if (!heading.valid) return false;
    out[0] = heading.x * fl; out[1] = heading.y * fl; out[2] = 0;
    out[4] = -heading.y * ll; out[5] = heading.x * ll; out[6] = 0;
    out[8] = out[9] = 0; out[10] = ul;
    return true;
}
// The shared weather emitter frame is built once for both eyes. The engine
// deliberately gathers scene geometry relative to the first eye, so the draw
// origin/VP and depth inputs must still use that eye's original coordinates.
// The engine advances two render IDs per simulated tick in both paired modes.
inline int pairedPhase(int xr,bool flat,bool afw,int nativePhase,int alternatePhase){
    if(xr!=4||flat||afw)return -1;
    const int phase=nativePhase>=0?nativePhase:alternatePhase;
    return phase==0||phase==1?phase:-1;
}
// Positive ownership of the first render's simulation. Deferred preparation
// is consumed once. A load, mode change, manager change or missed tick cannot
// make an unrelated render reuse the previous rain / leaf buffers.
struct FrozenSimulation {
    uintptr_t manager=0;
    unsigned epoch=0;
    uint64_t tick=0;
    bool deferred=false;
    void record(uintptr_t owner,unsigned scene,uint64_t t){manager=owner;epoch=scene;tick=t;deferred=false;}
    bool matches(uintptr_t owner,unsigned scene,uint64_t t)const{
        return owner&&manager==owner&&epoch==scene&&tick==t;
    }
    bool defer(uintptr_t owner,unsigned scene,uint64_t t){
        if(!matches(owner,scene,t)||deferred)return false;
        deferred=true;return true;
    }
    bool take(uintptr_t owner,unsigned scene,uint64_t t){
        const bool use=deferred&&matches(owner,scene,t);
        *this={};return use;
    }
};
struct StereoEmitter {
    uintptr_t camera=0;unsigned epoch=0,frame=0;
    uint64_t simulationTick=0;
    float observed[3]{},opposite[3]{},center[3]{};
    void record(uintptr_t id,unsigned generation,unsigned number,const float *first,
                const float *other,float units,uint64_t tick=0){
        camera=0;simulationTick=tick;
        if(!id||!first||!other||!std::isfinite(units)||units<=0)return;
        float distance2=0;
        for(unsigned k=0;k<3;++k){
            const float delta=other[k]-first[k];distance2+=delta*delta;
            observed[k]=first[k];opposite[k]=other[k];center[k]=float((double(first[k])+other[k])*.5);
        }
        const float ipd2=distance2/(units*units);
        if(!std::isfinite(ipd2)||ipd2<.01f*.01f||ipd2>.14f*.14f)return;
        camera=id;epoch=generation;frame=number;
    }
    bool centerSimulationObserver(uintptr_t id,unsigned generation,unsigned number,float *observer) const {
        if(!id||camera!=id||epoch!=generation||number-frame>1u||!observer)return false;
        if(std::memcmp(observer,observed,12) && std::memcmp(observer,opposite,12))return false;
        std::memcpy(observer,center,12); // cb8.xyz only; w is the authored particle FOV
        return true;
    }
    bool apply(uintptr_t id,unsigned generation,unsigned number,float *world,float *inverse,float *remembered)const{
        if(!id||camera!=id||epoch!=generation||number-frame>1u||!world||!inverse||!remembered||
           std::memcmp(world+12,remembered,12) ||
           (std::memcmp(world+12,observed,12) && std::memcmp(world+12,opposite,12)))return false;
        float local[3];
        for(unsigned k=0;k<3;++k){
            // Native writes the inverse of the full affine frame. Recompute its
            // translation once at the center to avoid carrying the first eye's roundoff.
            local[k]=-float(double(center[0])*inverse[k]+double(center[1])*inverse[4+k]+
                            double(center[2])*inverse[8+k]);
            if(!std::isfinite(local[k]))return false;
        }
        std::memcpy(world+12,center,12);std::memcpy(inverse+12,local,12);
        std::memcpy(remembered,center,12);return true;
    }
};
// A live AFW renderer advances one simulation for each physical eye.
// Its particle placement may use only this camera update, never the paired
// history, previous velocity or deferred simulation of a frozen second eye.
inline bool afwWeatherView(int xr,bool live,bool flat,bool fixed,int nativePhase){
    return xr==4 && live && !flat && !fixed && nativePhase<0;
}
struct AfwEmitter {
    StereoEmitter pair{};
    uint64_t revision=0;
    unsigned origin=0;
    bool center(uintptr_t camera,unsigned epoch,unsigned frame,uint64_t tick,
                unsigned localOrigin,uint64_t view,float* world,float* inverse,
                float* remembered,float* observer)const{
        // Requiring the current eye twice also excludes the opposite view,
        // even if its frame were to survive a mode or camera change.
        if(!revision || revision!=view || localOrigin!=origin ||
           pair.frame!=frame || pair.simulationTick!=tick || !world || !observer ||
           std::memcmp(world+12,pair.observed,12) || std::memcmp(observer,pair.observed,12))
            return false;
        if(!pair.apply(camera,epoch,frame,world,inverse,remembered))return false;
        std::memcpy(observer,pair.center,12); // Preserve observer.w, the authored FOV.
        return true;
    }
};
// In the native near-rain spawn shaders cb8[53].xy is added to the new drop's
// world position. Leave native locomotion intact and remove only the measured
// movement of the rendering eye about the center of a tracked stereo pair.
struct EmitterMotion {
    StereoEmitter previous{};
    void advance(const StereoEmitter &current,const StereoEmitter &next) {
        if (!current.camera || next.camera!=current.camera || next.epoch!=current.epoch ||
            next.simulationTick-current.simulationTick>1u) previous={};
        else if (next.simulationTick!=current.simulationTick) previous=current;
    }
    static const float *otherEye(const StereoEmitter &pair,const float *position) {
        if (!std::memcmp(pair.observed,position,3*sizeof(float))) return pair.opposite;
        if (!std::memcmp(pair.opposite,position,3*sizeof(float))) return pair.observed;
        return nullptr;
    }
    bool centerVelocity(const StereoEmitter &current,const float *eye,const float *priorEye,
                        float step,float *velocity) const {
        if (!current.camera || previous.camera!=current.camera || previous.epoch!=current.epoch ||
            current.simulationTick-previous.simulationTick!=1u || !std::isfinite(step) || step<=0.f) return false;
        const float *other=otherEye(current,eye),*priorOther=otherEye(previous,priorEye);
        if (!other || !priorOther || !std::memcmp(eye,priorEye,3*sizeof(float))) return false;
        float corrected[2];
        for (unsigned k=0;k<2;++k) {
            const double native=(double(eye[k])-priorEye[k])/step;
            // Cuts, another camera job, or a different clock can own the native value.
            if (!std::isfinite(velocity[k]) || std::fabs(velocity[k]-native)>0.0005+0.00005*std::fabs(native))
                return false;
            const double oldOffset=(double(priorOther[k])-priorEye[k])*0.5;
            const double newOffset=(double(other[k])-eye[k])*0.5;
            corrected[k]=float(velocity[k]+(newOffset-oldOffset)/step);
            if (!std::isfinite(corrected[k])) return false;
        }
        if (corrected[0]==velocity[0] && corrected[1]==velocity[1]) return false;
        std::memcpy(velocity,corrected,sizeof(corrected));
        return true;
    }
};
// The native call advances manager history. The replayed eye gets the same
// previous-frame particle transform the first eye saw, even if it runs on another worker.
struct EmitterHistory {
    uintptr_t manager=0,camera=0;
    unsigned epoch=0,frame=0;
    float matrix[16]{};
    bool match(uintptr_t owner,const StereoEmitter &pair)const{
        return owner && manager==owner && camera==pair.camera && epoch==pair.epoch && frame==pair.frame;
    }
    void synchronize(bool second,uintptr_t owner,const StereoEmitter &pair,float *previous){
        if(!owner || !pair.camera || !previous)return;
        if(second){
            if(match(owner,pair))std::memcpy(previous,matrix,sizeof(matrix));
        }else if(!match(owner,pair)){
            for(int i=0;i<16;++i)if(!std::isfinite(previous[i]))return;
            manager=owner;camera=pair.camera;epoch=pair.epoch;frame=pair.frame;
            std::memcpy(matrix,previous,sizeof(matrix));
        }
    }
};
struct Swap { float saved[12]{}, written[12]{}; bool active = false; };
inline bool begin(float *rows, Swap &s, float *rollDeg = nullptr, Heading *axialHeading = nullptr) {
    float in[16], out[16]; std::memcpy(in, rows, 64);
    s.active = false; float deg = 0;
    if (axialHeading ? !axial(in, out, *axialHeading) : !upright(in, out, &deg)) return false;
    if (rollDeg) *rollDeg = deg;
    float change = 0; for (int i = 0; i < 12; i++) change = std::fmax(change, std::fabs(out[i] - in[i]));
    if (change <= 1e-5f * len3(in + 4)) return false;   // already level: the camera is not written at all
    std::memcpy(s.saved, in, 48); std::memcpy(s.written, out, 48); std::memcpy(rows, out, 48); s.active = true; return true;
}
inline bool end(float *rows, Swap &s) {
    if (!s.active) return false; s.active = false;
    if (std::memcmp(rows, s.written, 48)) return false;   // rewritten meanwhile: leave the newer camera alone
    std::memcpy(rows, s.saved, 48); return true;
}
}
