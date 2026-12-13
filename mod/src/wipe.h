// wipe.h - GoTVR 0.22.62: the blade wipe on the forearm (chiburi) and the real bow - the two decision cores of docs/BLADE_WIPE_AND_BOW_BRIEF.md §3.
// Pure (no game state), self-tested; the glue (the katana's constrained pose, the game's blood / bow) comes after the flat research (§5 R1 / R2).
// Units: centimetres for the wipe, metres for the bow; milliseconds.
#pragma once
#include <cmath>
#include <cstdint>

namespace wipe {
struct Cfg { float enterCm = 6, leaveCm = 10, crossDeg = 50; int gateMs = 150; };
struct In {
    float tip[3], guard[3];   // the blade (cm, any one frame)
    float crook[3];           // C: the inside of the left elbow
    float foreDir[3];         // the left forearm's direction (unit)
    bool armPose = false;     // the arm-pose gate (forearm level or up, elbow bent, hand above the hip) - from the glue
    bool rightGrip = false;   // the katana held
    bool bloody = false;
    unsigned long long t = 0;
    bool lowRubPose = false;
    bool measuredArm = false, restingArm = false;
    bool rubPose() const { return armPose || lowRubPose; }
    // The tip-first rail retains its original pose. For a deliberate close
    // draw across a bent elbow, a downward forearm is also natural.
    void armAngles(float bendCos,float wristHeightCm) {
        measuredArm=std::isfinite(bendCos) && std::fabs(bendCos)<=1.001f && std::isfinite(wristHeightCm);
        restingArm=foreDir[2]<-.94f || bendCos>.94f || wristHeightCm<-59.f;
        armPose=foreDir[2]>-.707107f && bendCos<.906308f && wristHeightCm>-55.f;
        lowRubPose=!armPose && foreDir[2]>-.906308f && bendCos<.8660254f && wristHeightCm>-58.f;
    }
};
struct Out { bool onRail = false, entered = false, done = false, slipped = false, letGo = false, refuse = false; float p = 0, wiped = 0; float railShift[3] = {0, 0, 0}; float scrape = 0; const char *ev = nullptr; };
static inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline float len3(const float *a) { return sqrtf(dot3(a, a)); }
// Relative coordinates avoid importing a previous frame's locomotion into a stroke.
// Distance between the two finite segments before any gesture filters.
// Also records contacts whose nearest point is a tip or an elbow.
static inline float segmentGap(const In &in,float foreCm) {
    float d[3],r[3];
    for(int k=0;k<3;++k){d[k]=in.tip[k]-in.guard[k];r[k]=in.guard[k]-in.crook[k];}
    const float l=len3(d);
    if(!(l>6 && foreCm>1 && std::isfinite(l) && std::isfinite(foreCm)))return -1;
    for(float& x:d)x/=l;
    const float c=dot3(d,in.foreDir),a=dot3(r,d),b=dot3(r,in.foreDir);
    auto clamp=[](float v,float hi){return std::fmax(0.f,std::fmin(hi,v));};
    const float hi=foreCm*.5f;
    float fore=1-c*c>1e-6f?clamp((b-c*a)/(1-c*c),hi):0;
    const float s=clamp(c*fore-a,l);
    fore=clamp(b+c*s,hi);
    for(int k=0;k<3;k++)r[k]+=s*d[k]-fore*in.foreDir[k];
    return len3(r);
}
// Native stereo can label the partner eye N+1 and then return to N.
// Use the game simulation and tracking clocks, never a virtual eye index.
inline bool currentArm(uint64_t measured,uint64_t now,int64_t source,uint64_t input) {
    if(!measured || now<measured || now-measured>1 || source<0)return false;
    if(!source)return now==measured;
    return uint64_t(source)<=input && input-uint64_t(source)<=100000000ull;
}
struct Approach {
    In pose{};
    float foreCm=0;
    void set(const float* shoulder,const float* elbow,const float* wrist,
             const float* guard,const float* tip,float unit){
        *this={}; if(!(unit>0))return;
        float upper[3],axis[3];
        for(int k=0;k<3;++k){
            upper[k]=(elbow[k]-shoulder[k])/unit;
            pose.foreDir[k]=(wrist[k]-elbow[k])/unit;
            pose.guard[k]=(guard[k]-elbow[k])/unit;
            pose.tip[k]=(tip[k]-elbow[k])/unit;
            axis[k]=pose.tip[k]-pose.guard[k];
        }
        const float u=len3(upper),f=len3(pose.foreDir),length=len3(axis);
        if(!(f>5 && f<70 && u>5 && u<70 && length>15 && length<160))return;
        for(auto &v:pose.foreDir)v/=f;
        pose.armAngles(dot3(pose.foreDir,upper)/u,(wrist[2]-shoulder[2])/unit);
        pose.rightGrip=true;foreCm=f;
    }
};
struct Sys {
    int st = 0;   // 0 free, 1 on the rail, 2 used (wait until the tip is well clear of the crook before another entry)
    float p = 0, pMax = 0; unsigned long long gateFail = 0, lastT = 0; float prevGap = 0, prevLat[3] = {}, prevAxis[3] = {}; bool prevShort = false;   // last tick: the tip short of the crook, near the axis (it can slide in)
    void step(const In &in, const Cfg &c, Out &o) {
        o = Out{}; float ax[3] = {in.tip[0] - in.guard[0], in.tip[1] - in.guard[1], in.tip[2] - in.guard[2]}; const float L = len3(ax);
        if (!(L > 1.0f)) { st = 0; return; } for (auto &v : ax) v /= L;
        const float gc[3] = {in.crook[0] - in.guard[0], in.crook[1] - in.guard[1], in.crook[2] - in.guard[2]}; const float s = dot3(gc, ax);   // C along the blade from the guard
        const float lat[3] = {gc[0] - s * ax[0], gc[1] - s * ax[1], gc[2] - s * ax[2]}; const float dl = len3(lat);                      // C off the blade's axis
        const float tc[3] = {in.crook[0] - in.tip[0], in.crook[1] - in.tip[1], in.crook[2] - in.tip[2]}; const float dTip = len3(tc);
        const float cr = fabsf(dot3(ax, in.foreDir)); const float crossDeg = acosf(fminf(1.0f, cr)) * 57.29578f;               // blade vs forearm, 0..90
        const unsigned long long dt = lastT && in.t > lastT ? in.t - lastT : 0; lastT = in.t;
        if (st == 2) { if (dTip > c.leaveCm * 2.0f && (s > L + c.leaveCm || s < 0.0f || dl > c.leaveCm)) st = 0; else return; }
        if (st == 0) {
            // Test the swept tip crossing, not just whether ONE sampled tip
            // lands inside the small end sphere. At lower tick rates a real
            // pull can cross that sphere completely between two samples.
            const bool wasShort = prevShort; const float gap=s-L;
            const float travel=prevGap-gap;
            const bool continuity=dt>0 && dt<=100 && dot3(ax,prevAxis)>.866f && travel>0 && travel<80;
            float crossLat[3];const float f=travel>0?prevGap/travel:0;
            for(int k=0;k<3;k++)crossLat[k]=prevLat[k]+f*(lat[k]-prevLat[k]);
            const bool swept=wasShort && continuity && gap<=0 && f>=0 && f<=1 && len3(crossLat)<=c.enterCm;
            prevShort = in.rightGrip && in.armPose && s > L && dl <= c.enterCm && dTip <= c.leaveCm * 2.0f;
            prevGap=gap;for(int k=0;k<3;k++){prevLat[k]=lat[k];prevAxis[k]=ax[k];}
            if (!in.rightGrip || (!swept && dTip > c.enterCm)) return;
            // the TIP first (INPUT-012's state at acquisition): the tip has just slid past the crook (short of it last tick, past it now),
            // across the forearm, the arm up and bent - a blade laid on the arm from the side, or with the tip still short, never engages
            const bool tipEnd = swept || (wasShort && continuity && s <= L + 0.5f && s >= L - c.enterCm), across = crossDeg > c.crossDeg;
            if (!tipEnd || !across || !in.armPose || dl > c.enterCm) { if (in.armPose && across && dl <= c.enterCm && !tipEnd) { o.refuse = true; o.ev = "not tip first"; } return; }
            st = 1; p = 0; pMax = 0; gateFail = 0; o.entered = true; o.ev = "the tip is in the crook"; }
        // on the rail
        if (!in.rightGrip) { st = 0; o.letGo = true; o.ev = "let go"; return; }
        if (!in.armPose) { if (!gateFail) gateFail = in.t; if (in.t - gateFail >= (unsigned long long)c.gateMs) { st = 2; o.slipped = true; o.wiped = pMax / L; o.ev = "the arm came down"; return; } } else gateFail = 0;
        if (dl > c.leaveCm) { st = 2; o.slipped = true; o.wiped = pMax / L; o.ev = "slipped off the arm"; return; }
        const float np = fminf(L, fmaxf(0.0f, L - s));   // tip to C along the blade
        if (dt) o.scrape = in.bloody ? fminf(1.0f, fabsf(np - p) / (float)dt * 1000.0f / 150.0f) : 0.0f;   // 150 cm/s = full
        p = np; if (p > pMax) pMax = p; o.p = p; o.wiped = pMax / L; o.onRail = true;
        for (int k = 0; k < 3; k++) o.railShift[k] = lat[k];   // move the blade by this (position only) so C is on its axis
        if (p >= L - 0.5f) { st = 2; o.done = true; o.onRail = false; o.wiped = 1.0f; o.ev = "fully through - wiped"; } }
};
// Surface strokes independent of the tip rail and wide pose-assisted
// window. Work in the elbow's moving frame. The contact point must actually
// slide on the forearm or along the steel. A bare overlap, a pivot in place,
// a perpendicular swipe and whole-body motion cannot supply that evidence.
struct SurfaceStroke {
    uint64_t last=0, start=0;
    float origin[3]{}, previous[3]{}, axis[3]{}, fore[3]{};
    float bladeAt=0, armAt=0, travel=0, gap=-1;
    bool active=false, used=false, resting=false;
    unsigned advances=0;
    const char* verdict="no contact";
    bool clear(const char* why) {
        active=used=false; start=last=0; travel=0; verdict=why; return false;
    }
    bool step(const In& in,const Cfg& c,float length) {
        gap=-1;
        if(!in.measuredArm || !in.rightGrip || !in.t || !(length>5.f && length<70.f))
            return clear("untracked arm");
        if(last && in.t<=last)return false;
        float a[3],r[3];
        for(int i=0;i<3;++i) {
            a[i]=in.tip[i]-in.guard[i];r[i]=in.guard[i]-in.crook[i];
            if(!std::isfinite(r[i]))return clear("invalid grip");
        }
        const float blade=len3(a);
        if(!(blade>15.f && blade<160.f && std::fabs(dot3(in.foreDir,in.foreDir)-1)<.01f))
            return clear("invalid geometry");
        for(float& v:a)v/=blade;
        const float k=dot3(a,in.foreDir);
        // Reject parallel carries, wrist-only approaches and the hilt.
        if(std::fabs(k)>=std::fmin(.925f,std::cos(c.crossDeg*.017453293f)))return clear("parallel");
        const float x=dot3(r,a);
        const float foreAt=(dot3(r,in.foreDir)-k*x)/(1.f-k*k);
        if(foreAt>length*(active?.82f:.74f))return clear("wrist");
        const float y=std::fmax(0.f,std::fmin(length*.74f,foreAt));
        const float b=y*k-x;
        if(!(b>=1 && b<=blade))return clear("off steel");
        float separation[3];
        for(int i=0;i<3;++i)separation[i]=r[i]+a[i]*b-in.foreDir[i]*y;
        gap=len3(separation);
        const float enter=std::fmin(c.enterCm,8.f);
        if(!(gap<=(active?std::fmin(c.leaveCm,enter+2.f):enter)))return clear("outside surface");
        if(active && in.t-last>100)clear("tracking gap");
        if(used){last=in.t;return false;}
        auto seed=[&](const char *why) {
            for(int i=0;i<3;++i){
                origin[i]=previous[i]=r[i];axis[i]=a[i];fore[i]=in.foreDir[i];
            }
            last=in.t;start=0;travel=0;advances=0;bladeAt=b;armAt=y;resting=in.restingArm;
            active=true; verdict=why; return false;
        };
        if(!active)return seed("contact");
        float d[3],step[3];
        for(int i=0;i<3;++i){d[i]=r[i]-origin[i];step[i]=r[i]-previous[i];previous[i]=r[i];}
        const uint64_t prev=last;last=in.t;
        if(len3(step)>.27f*float(in.t-prev)+.7f)return seed("fast crossing");
        if(dot3(axis,a)<.89f || dot3(fore,in.foreDir)<.85f)return seed("pivot");
        const float along=dot3(d,axis), up=dot3(d,fore);
        const float steelMove=along*(bladeAt-b)>0 ? std::fmin(std::fabs(along),std::fabs(b-bladeAt)) : 0.f;
        const float armMove=up*(y-armAt)>0 ? std::fmin(std::fabs(up),std::fabs(y-armAt)) : 0.f;
        const float dist=len3(d);
        const float progress=std::fmax(steelMove,armMove);
        if(progress>travel+.035f)++advances;
        travel=progress;
        if(!start && travel>.65f)start=prev;
        if(travel<.4f){start=0;advances=0;}
        // Begin a fresh measurement if the blade first settled onto the
        // sleeve from above, or rested there before the player started.
        if((dist>3.f && travel<dist*.38f) || (start && in.t-start>1250))
            return seed("settled");
        const float need=(resting || in.restingArm)?9.f:6.f;
        if(start && advances>=2 && in.t-start>=65 && travel>=need && travel>=.7f*dist && gap<=enter){
            verdict=armMove>steelMove?"along forearm":"along steel";used=true;return true;
        }
        verdict="measuring";return false;
    }
};
// Side-on cleaning uses the actual shaft crossing the proximal forearm. This
// recognizer never moves the wrist or takes ownership of the tip-first rail.
struct Rub {
    uint64_t last=0, movingSince=0, lastBent=0;
    uint32_t candidates=0, rejects=0;
    bool contact=false, used=false, closeStart=false;
    float startS=0, startRelative[3]{}, startAxis[3]{}, lastRelative[3]{};
    float travelCm=0, gapCm=0;
    const char* reason="no sample";

    bool leave(const char* why) {
        if(contact && !used) ++rejects;
        contact=used=false;
        movingSince=lastBent=0;
        reason=why;
        return false;
    }
    bool step(const In& in,const Cfg& cfg,float forearmLengthCm) {
        gapCm=-1.f;
        if(!in.rightGrip || !(forearmLengthCm>1.f) || !std::isfinite(forearmLengthCm)) {
            last=0;
            return leave("arm pose");
        }
        if(in.t && in.t==last) return false;
        const uint64_t dt=in.t>last ? in.t-last : 0;
        if(!last || !dt || dt>100) leave("tracking gap");
        last=in.t;
        // A momentary elbow-pole change cannot start or finish a rub. Keep
        // observing the contact through it, just as the tip-first path does.
        if(in.rubPose())lastBent=in.t;
        else if(!contact || !lastBent || in.t-lastBent>uint64_t(cfg.gateMs))return leave("arm pose");
        float ax[3], relative[3];
        for(int i=0;i<3;++i) {
            ax[i]=in.tip[i]-in.guard[i];
            relative[i]=in.guard[i]-in.crook[i];
            if(!std::isfinite(relative[i]) || !std::isfinite(in.foreDir[i])) return leave("invalid geometry");
        }
        const float len=len3(ax);
        if(!(len>6 && std::isfinite(len))) return leave("invalid geometry");
        for(float& v:ax)v/=len;
        const float cross=dot3(ax,in.foreDir);
        if(std::fabs(cross)>=std::cos(cfg.crossDeg*.017453293f) || std::fabs(cross)>=.99f)
            return leave("blade parallel");
        // Nearest point on the inner half of the forearm to the line of steel.
        const float alongAxis=dot3(relative,ax);
        const float alongFore=(dot3(relative,in.foreDir)-cross*alongAxis)/(1.f-cross*cross);
        const float fore=std::fmax(0.f,std::fmin(forearmLengthCm*.5f,alongFore));
        float s=fore*cross-alongAxis;
        float offset[3];
        for(int i=0;i<3;++i)offset[i]=fore*in.foreDir[i]-relative[i]-s*ax[i];
        gapCm=len3(offset);
        // Respect the same configured contact window as a tip-first wipe.
        // A broader window must not let a touch near the wrist masquerade
        // as the proximal forearm. The clamped closest point alone cannot
        // distinguish this from a touch on the end of the allowed region.
        const float nearCm=cfg.enterCm,offCm=std::fmax(nearCm,cfg.leaveCm);
        // With an oblique approach the unbounded lines can intersect down
        // at the wrist even when the blade touches the inner elbow. Test
        // the crook itself before rejecting that extrapolated intersection.
        if(alongFore>forearmLengthCm*(contact?.75f:.64f)){
            const float crook=std::fmin(4.f,forearmLengthCm*.25f);
            s=crook*cross-alongAxis;
            for(int i=0;i<3;++i)offset[i]=crook*in.foreDir[i]-relative[i]-s*ax[i];
            gapCm=len3(offset);
            if(gapCm>nearCm){gapCm=-1.f;return leave("wrist only");}
        }
        if(s<0 || s>len){
            gapCm=-1.f;return leave("off blade or forearm");
        }
        if(gapCm>(contact?offCm:nearCm))return leave("off blade or forearm");
        if(used) return false;
        const float closeCm=std::fmin(nearCm,10.f);
        if(!contact) {
            if(!in.armPose && gapCm>closeCm)return leave("low arm outside elbow");
            contact=true; ++candidates; travelCm=0; movingSince=0; startS=s;
            closeStart=gapCm<=closeCm;
            for(int i=0;i<3;++i){startAxis[i]=ax[i];startRelative[i]=lastRelative[i]=relative[i];}
            reason="touch";
            return false;
        }
        float delta[3],stepDelta[3];
        for(int i=0;i<3;++i) {
            delta[i]=relative[i]-startRelative[i];
            stepDelta[i]=relative[i]-lastRelative[i];
            lastRelative[i]=relative[i];
        }
        if(dot3(ax,startAxis)<.89f || len3(stepDelta)>float(dt)*.32f+1.f) {
            // A fast placement or a rotation into position is not a wipe.
            // Require a new stroke from rest here, without forcing the player
            // to withdraw the blade past the release radius first.
            return leave("turned or struck across arm");
        }
        const float signedStroke=dot3(delta,startAxis);
        // Both the material point crossing the arm and the actual grip travel
        // must agree. Rotating in place and locomotion shared by both cannot count.
        travelCm=(s-startS)*signedStroke<=0 ? std::fmin(std::fabs(s-startS),std::fabs(signedStroke)) : 0.f;
        // Start timing with the first coherent movement. Waiting for 2 cm
        // here lost most of a short pull on slower simulation ticks.
        if(travelCm>=.75f && !movingSince) movingSince=in.t-dt;
        if(travelCm<.5f && movingSince) movingSince=0;
        if(movingSince && in.t-movingSince>1500) {
            contact=false; ++rejects; reason="no continuous stroke"; return false;
        }
        // The guard and the crossing must slide in opposite directions.
        // Allow a little wrist roll on short pulls, with tighter proximity
        // for a lowered forearm. Mere placement, a pivot or a swipe past the
        // arm cannot complete this test.
        const float needed=std::fmin(11.f,std::fmax(8.f,len*.15f));
        const bool close=closeStart && gapCm<=closeCm;
        // A tilted blade moves its intersection along the arm as well as
        // along the steel. Still require the full pull at the grip.
        const bool compact=std::fabs(signedStroke)>=6.5f && travelCm>=5.5f &&
                           gapCm<=nearCm && dot3(ax,startAxis)>.92f;
        const bool posed=in.armPose || (in.lowRubPose && close);
        if(posed && (travelCm>=needed || compact) && movingSince && in.t-movingSince>=65 &&
           std::fabs(signedStroke)>=len3(delta)*.75f) {
            used=true; reason="clean"; return true;
        }
        reason="awaiting axial rub";
        return false;
    }
};
// tests (gotvr.cpp stWipe): a blade along +x from the guard at the origin, 72 cm; the forearm along z
struct Rig { Sys s; Cfg c; In in; Out o; Rig() { in.foreDir[0] = 0; in.foreDir[1] = 0; in.foreDir[2] = 1; in.armPose = true; in.rightGrip = true; in.bloody = true; }
    void blade(float gx, float off) { in.guard[0] = gx; in.guard[1] = off; in.guard[2] = 0; in.tip[0] = gx + 72; in.tip[1] = off; in.tip[2] = 0; }   // guard at x = gx, the blade off C by `off`
    void at(unsigned long long t) { in.t = t; s.step(in, c, o); } };
static inline bool selfTest() {
    bool ok = true;
    // pulling the blade through tip-first moves the guard toward the crook: C runs from the tip (s = 72) to the guard (s = 0); p = 72 - s
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(20, 0); r.at(1000); ok &= !r.o.onRail;   // the tip 8 cm short: not yet
      r.blade(24, 0); r.at(1008); ok &= !r.o.entered;                                                                      // the tip 4 cm short (within reach): not yet
      r.blade(30, 0); r.at(1016); ok &= r.o.entered && r.o.onRail && r.o.p < 3.0f;                                         // slid 2 cm past the crook: on the rail
      r.blade(25, 0); r.at(1020); ok &= r.o.onRail && r.o.p == 0.0f;                                                       // pushed back out past the tip: clamped at 0
      r.blade(48, 3); r.at(1032); ok &= r.o.onRail && fabsf(r.o.p - 20.0f) < 0.1f && fabsf(r.o.railShift[1] + 3.0f) < 0.01f;   // pulled 18 cm; 3 cm off -> shifted back
      r.blade(86, 0); r.at(1048); ok &= r.o.onRail && fabsf(r.o.p - 58.0f) < 0.1f && r.o.scrape > 0.0f;                    // follows the pull, scrapes
      r.blade(70, 0); r.at(1064); ok &= r.o.onRail && fabsf(r.o.p - 42.0f) < 0.1f && r.o.wiped > 0.79f;                    // pushed back: what was wiped stays
      r.blade(100, 0); r.at(1080); ok &= r.o.done && !r.o.onRail && r.o.wiped == 1.0f;                                     // fully through: done ...
      r.blade(26, 0); r.at(1096); ok &= !r.o.done && !r.o.entered;                                                        // ... once, and straight back in:
      r.blade(30, 0); r.at(1112); ok &= !r.o.entered && !r.o.onRail; }                                                     // not until the tip is well clear
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(64, 0); r.at(1000); ok &= !r.o.entered && !r.o.onRail; }
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(30, 15); r.at(990); r.blade(30, 0); r.at(1000); ok &= !r.o.entered; }   // laid on the arm from the side, tip at the crook: never   // laid in mid-blade (C 36 cm from the guard): never
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(24, 0); r.at(990); r.blade(28, 0); r.at(1000); ok &= r.o.entered;
      r.blade(40, 8); r.at(1016); ok &= r.o.onRail && !r.o.slipped;                                                          // 8 cm off the axis: still on
      r.blade(40, 11); r.at(1032); ok &= r.o.slipped && !r.o.onRail && r.o.wiped > 0.0f && r.o.wiped < 1.0f; }               // 11 cm (past 10): slipped, partly wiped
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.in.foreDir[0] = 1; r.in.foreDir[2] = 0; r.blade(24, 0); r.at(990); r.blade(28, 0); r.at(1000); ok &= !r.o.entered; }   // along the forearm, not across: never
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(24, 0); r.at(990); r.blade(28, 0); r.at(1000); r.in.armPose = false; r.blade(40, 0); r.at(1100); ok &= r.o.onRail; r.at(1260); ok &= r.o.slipped; }   // the arm down 150 ms: off
    { Rig r; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(24, 0); r.at(990); r.blade(28, 0); r.at(1000); r.in.rightGrip = false; r.at(1016); ok &= r.o.letGo && !r.o.onRail; }   // the grip opened
    { Rig r; r.in.bloody = false; r.in.crook[0] = 100; r.in.crook[1] = 0; r.in.crook[2] = 0; r.blade(24, 0); r.at(990); r.blade(28, 0); r.at(1000); r.blade(40, 0); r.at(1100); ok &= r.o.onRail && r.o.scrape == 0.0f; }   // a clean blade rides, no scrape
    return ok; }
} // namespace wipe

namespace bowg {
// 0.22.228 (owner 2026-11-13: "it really doesn't seem like me putting my hands to the side and bowing down is actually triggering the game's bow"; his log:
// 32 attempts, 0 bows - 23 "hands not at the sides", 8 "no forward lean", 1 "holding"). Three faults: (1) the hands were measured from the BOWED head,
// which is 15-30 cm ahead of hands that stay at the thighs (limit 25 cm) - now from where the neck was standing; (2) "forward" and "down" were the EYES',
// and a head pitched 58-71 deg puts the eyes 7 cm forward and 13-16 cm down by itself, so a look down read as a lean and a real bow as "too low
// (a crouch)" at 25 cm - now the neck pivot's (as spine_follow.h), and a crouch is told by going down more than twice as far as forward; (3) the hands
// had to be slower than 0.3 m/s and the pose held 0.5 s. head / standRef are the NECK pivot now. The head must pitch 30 deg (was 25).
struct Cfg { float pitchDeg = 30, releaseDeg = 15, fwdCm = 8, fwdPerDrop = 0.5f, belowM = 0.40f, behindM = 0.40f, aheadM = 0.30f, sideM = 0.50f, levelM = 0.25f, stillMps = 0.6f; int dwellMs = 400, rearmMs = 1000; };
struct In {
    float head[3];        // the neck pivot, metres, y up
    float pitchDeg = 0;   // the head's pitch, down positive
    float standRef[3];    // where the neck pivot is standing (slow-tracked)
    float fwd[3];         // the body's forward (horizontal, unit)
    float hand[2][3]; float handV[2] = {0, 0};
    bool allowed = false;   // out of combat, sheathed, nothing in the hands, gameplay, not riding / crouched by the button
    unsigned long long t = 0;
};
struct Out { bool fire = false, held = false; const char *why = nullptr; };
struct Sys {
    unsigned long long t0 = 0, upSince = 0; bool armed = true, fired = false;
    void step(const In &in, const Cfg &c, Out &o) {
        o = Out{}; const float d[3] = {in.head[0] - in.standRef[0], in.head[1] - in.standRef[1], in.head[2] - in.standRef[2]};
        const float fwdM = d[0] * in.fwd[0] + d[2] * in.fwd[2], dropM = -d[1];
        const float rgt[3] = {-in.fwd[2], 0.0f, in.fwd[0]};
        const char *hw = nullptr;   // the hands against where the body STANDS (not the bowed head): low, beside it, not thrust forward, not swinging
        for (int h = 0; h < 2 && !hw; h++) { const float r[3] = {in.hand[h][0] - in.standRef[0], in.hand[h][1] - in.standRef[1], in.hand[h][2] - in.standRef[2]};
            const float fo = r[0] * in.fwd[0] + r[2] * in.fwd[2], la = r[0] * rgt[0] + r[2] * rgt[2];
            if (-r[1] < c.belowM) hw = h ? "right hand not down at your side (too high)" : "left hand not down at your side (too high)";
            else if (fo > c.aheadM) hw = h ? "right hand in front of you" : "left hand in front of you";
            else if (fo < -c.behindM) hw = h ? "right hand behind you" : "left hand behind you";
            else if (fabsf(la) > c.sideM) hw = h ? "right hand too far out" : "left hand too far out";
            else if (in.handV[h] > c.stillMps) hw = h ? "right hand moving" : "left hand moving"; }
        if (!hw && fabsf(in.hand[0][1] - in.hand[1][1]) > c.levelM) hw = "one hand much higher than the other";
        const bool sides = !hw;
        // re-arm: the head back up (under the release pitch) for rearmMs
        if (in.pitchDeg < c.releaseDeg) { if (!upSince) upSince = in.t; if (!armed && in.t - upSince >= (unsigned long long)c.rearmMs) { armed = true; fired = false; } } else upSince = 0;
        const bool crouch = fwdM < c.fwdPerDrop * dropM;   // a bow goes forward at least half as far as down (60 deg, hips well back: 1.0); a crouch hardly at all
        const bool pose = in.pitchDeg > c.pitchDeg && fwdM * 100.0f > c.fwdCm && !crouch && sides;
        if (!in.allowed || !pose || !armed) { t0 = 0; o.why = !in.allowed ? "not now (combat / holding / riding)" : !armed ? "already bowed - head up first" : in.pitchDeg <= c.pitchDeg ? "head not down far enough"
                                                         : fwdM * 100.0f <= c.fwdCm ? "no forward lean (a look down)" : crouch ? "down more than forward (a crouch)" : hw; return; }
        if (!t0) t0 = in.t; o.held = true;
        if (in.t - t0 >= (unsigned long long)c.dwellMs) { o.fire = true; armed = false; fired = true; t0 = 0; o.why = "bowed"; } }
};
struct Rig { Sys s; Cfg c; In in; Out o;
    Rig() { in.standRef[0] = 0; in.standRef[1] = 1.7f; in.standRef[2] = 0; in.fwd[0] = 0; in.fwd[1] = 0; in.fwd[2] = -1; in.allowed = true; stand(); }
    void stand() { in.head[0] = 0; in.head[1] = 1.7f; in.head[2] = 0; in.pitchDeg = 0; hands(0.0f); }
    void hands(float fwdOff) { for (int h = 0; h < 2; h++) { in.hand[h][0] = h ? 0.25f : -0.25f; in.hand[h][1] = 0.9f; in.hand[h][2] = -fwdOff; } }
    void bow() { in.head[0] = 0; in.head[1] = 1.62f; in.head[2] = -0.14f; in.pitchDeg = 35; }
    void at(unsigned long long t) { in.t = t; s.step(in, c, o); } };
static inline bool selfTest() {
    bool ok = true;
    { Rig r; r.c.dwellMs = 500; r.at(1000); r.bow(); r.at(1100); ok &= r.o.held && !r.o.fire; r.at(1599); ok &= !r.o.fire; r.at(1600); ok &= r.o.fire;   // held 500 ms: bowed
      r.at(1700); r.at(2500); ok &= !r.o.fire;                                                                                       // once
      r.stand(); r.at(2600); r.at(3599); r.bow(); r.at(3600); r.at(4200); ok &= !r.o.fire;                                            // up only 999 ms: not re-armed
      r.stand(); r.at(4300); r.at(5300); r.bow(); r.at(5400); r.at(5900); ok &= r.o.fire; }                                          // up 1 s: again
    { Rig r; r.in.head[1] = 1.30f; r.in.pitchDeg = 10; r.at(1000); r.at(2000); ok &= !r.o.fire; r.in.pitchDeg = 35; r.at(2100); r.at(3000); ok &= !r.o.fire; }   // a crouch (down, no forward)
    { Rig r; r.in.head[1] = 1.30f; r.in.head[2] = -0.15f; r.in.pitchDeg = 35; r.in.hand[0][1] = r.in.hand[1][1] = 0.6f; r.at(1000); r.at(2000); ok &= !r.o.fire; }   // crouched and leaning (hands still at the sides): too low
    { Rig r; r.in.pitchDeg = 50; r.at(1000); r.at(2000); ok &= !r.o.fire && !r.o.held; }                                             // looking at the feet: pitch, no forward travel
    { Rig r; r.bow(); r.hands(0.4f); r.at(1000); r.at(2000); ok &= !r.o.fire; }                                                      // hands in front, not at the sides
    { Rig r; r.bow(); r.in.hand[0][1] = 1.5f; r.in.hand[1][1] = 1.5f; r.at(1000); r.at(2000); ok &= !r.o.fire; }                    // both hands raised (not at the sides)
    { Rig r; r.in.allowed = false; r.bow(); r.at(1000); r.at(2000); ok &= !r.o.fire; }                                               // in combat / holding something
    { Rig r; r.bow(); r.in.handV[0] = 0.9f; r.at(1000); r.at(2000); ok &= !r.o.fire; }                                               // hands swinging
    // 0.22.228 the owner's bows (2026-11-13 log, as neck values): 33 deg - neck 25 cm forward, 11 cm down, head 70 deg down, the hands still at the thighs
    // (so 30 cm BEHIND the bowed head - the old rule's "hands not at the sides"), drifting 0.4 m/s
    { Rig r; r.at(1000); r.in.head[1] = 1.59f; r.in.head[2] = -0.25f; r.in.pitchDeg = 70; r.in.hand[0][2] = r.in.hand[1][2] = 0.05f; r.in.handV[0] = r.in.handV[1] = 0.4f; r.at(1100); ok &= r.o.held; r.at(1500); ok &= r.o.fire; }
    { Rig r; r.in.pitchDeg = 28; r.in.head[1] = 1.62f; r.in.head[2] = -0.14f; r.at(1000); r.at(2000); ok &= !r.o.fire; }               // the head only 28 deg down: not a bow (30)
    { Rig r; r.in.pitchDeg = 60; r.in.head[1] = 1.69f; r.in.head[2] = -0.03f; r.at(1000); r.at(2000); ok &= !r.o.fire && !r.o.held; }  // looking at your feet: the neck went 3 cm forward
    { Rig r; r.in.pitchDeg = 40; r.in.head[1] = 1.40f; r.in.head[2] = -0.12f; r.at(1000); r.at(2000); ok &= !r.o.fire; }               // 30 cm down, 12 forward: a crouch
    { Rig r; r.bow(); r.in.hand[1][0] = 0.25f; r.in.hand[1][1] = 1.25f; r.at(1000); r.at(2000); ok &= !r.o.fire; }                    // one hand up at the chest
    return ok; }
} // namespace bowg

namespace clean_flick {
// A quick, compact wrist rotation that reverses or comes to rest. The
// gameplay caller decides when an attack, defense or held item owns the hand.
struct State {
    uint64_t sample=~uint64_t(0),last=0,start=0,settle=0,firedAt=0,restSince=0,translationUntil=0;
    uint32_t candidates=0,rejects=0;
    float q[4]{},pos[3]{},origin[3]{},startQ[4]{},peakAngle=0,travelCm=0,pathCm=0,largestStep=0;
    int phase=0,outwardSamples=0;
    uint64_t leadAt=0;
    float leadQ[4]{},leadPos[3]{},leadAngle=0,leadTravel=0;
    const char* reason="no sample";
    void cancel(const char* why) {
        if(phase)++rejects;
        phase=0;start=settle=0;reason=why;
    }
    void trackingLost() {
        cancel("tracking gap");last=leadAt=restSince=translationUntil=0;
        sample=~uint64_t(0);
    }
    bool step(uint64_t seq,uint64_t now,const float rotation[4],const float hand[3],bool allowed) {
        if(!allowed){trackingLost();reason="gameplay owns hand";return false;}
        if(sample!=~uint64_t(0) && (seq<=sample || now<=last))return false;
        sample=seq;
        const uint64_t dt=last&&now>last?now-last:0;last=now;
        float dot=0,dist=0,norm=0;for(int k=0;k<4;k++)norm+=rotation[k]*rotation[k];
        if(!std::isfinite(norm)||norm<.25f||norm>4.f){trackingLost();reason="invalid pose";return false;}
        float previousQ[4];for(int k=0;k<4;k++)previousQ[k]=q[k];
        float previousPos[3];for(int k=0;k<3;k++)previousPos[k]=pos[k];
        const float inv=1.f/sqrtf(norm);
        for(int k=0;k<4;k++)dot+=q[k]*rotation[k]*inv;
        for(int k=0;k<3;k++){float d=hand[k]-pos[k];dist+=d*d;}
        if(!std::isfinite(dist)){trackingLost();reason="invalid pose";return false;}
        const float a=2*acosf(fminf(1.f,fabsf(dot)));
        for(int k=0;k<4;k++)q[k]=rotation[k]*inv;for(int k=0;k<3;k++)pos[k]=hand[k];
        if(!dt || dt>100){
            // Reacquiring a rig or reference space can start a new sample
            // clock. Its cooldown cannot be timed against the old clock.
            if(!dt && firedAt>now)firedAt=0;
            cancel("tracking gap");return false;
        }
        const float omega=a*1000.f/dt,speed=sqrtf(dist)*1000.f/dt;
        if(firedAt){
            // Rearm a separate flick after the tracked wrist actually settles.
            // Continue suppressing the bounce and return of the same snap.
            if(omega<=1.8f && speed<=.35f){if(!restSince)restSince=now-dt;}
            else restSince=0;
            if(now>=firedAt && (now-firedAt>=2000 ||
               (now-firedAt>=280 && restSince && now-restSince>=100)))firedAt=restSince=0;
            else{reason="cooldown";return false;}
        }
        // A slash may end in a wrist rotation. Don't open a new cleaning
        // candidate during the immediate follow-through of a translated cut.
        // An elbow pivot moves the tracked grip in an arc. Distinguish this from
        // a cut carrying the whole arm away, using grip travel per radian.
        if((speed>1.6f && speed>.65f+.14f*omega) || omega>35.f)translationUntil=now+100;
        if(now<translationUntil){cancel("translated stroke or discontinuity");return false;}
        if(!phase) {
            if(omega<=4.f){
                // A frame can straddle the onset. Retain at most that one
                // interval, then confirm its direction against the fast step.
                leadAt=omega>1.8f?now-dt:0;
                if(leadAt){
                    for(int k=0;k<4;++k)leadQ[k]=previousQ[k];
                    for(int k=0;k<3;++k)leadPos[k]=previousPos[k];
                    leadAngle=a;leadTravel=100.f*sqrtf(dist);
                }
                reason="waiting for wrist rotation";return false;
            }
            ++candidates;phase=1;start=now-dt;settle=0;peakAngle=travelCm=pathCm=largestStep=0;outwardSamples=0;
            for(int k=0;k<4;k++)startQ[k]=previousQ[k];
            for(int k=0;k<3;k++)origin[k]=previousPos[k];
            if(leadAt && now>=leadAt && now-leadAt<=85){
                float d=0;for(int k=0;k<4;k++)d+=q[k]*leadQ[k];
                const float joined=2*acosf(fminf(1.f,fabsf(d)));
                if(joined>a+.65f*leadAngle){
                    for(int k=0;k<4;k++)startQ[k]=leadQ[k];
                    for(int k=0;k<3;k++)origin[k]=leadPos[k];
                    start=leadAt;peakAngle=largestStep=leadAngle;pathCm=leadTravel;outwardSamples=1;
                }
            }
            leadAt=0;
        }
        float reach=0;for(int k=0;k<3;k++){float d=hand[k]-origin[k];reach+=d*d;}
        travelCm=fmaxf(travelCm,100.f*sqrtf(reach));
        pathCm+=100.f*sqrtf(dist);
        
        if(now-start>450){cancel("timed out");return false;}
        float fromStart=0;for(int k=0;k<4;k++)fromStart+=q[k]*startQ[k];
        const float excursion=2*acosf(fminf(1.f,fabsf(fromStart)));
        largestStep=fmaxf(largestStep,a);
        if(omega>2.f && excursion>peakAngle+.018f)++outwardSamples;
        peakAngle=fmaxf(peakAngle,excursion);
        if(travelCm>fminf(21.f,4.f+14.f*peakAngle) || pathCm>28.f){
            translationUntil=now+100;cancel("wrist travelled too far");return false;
        }
        // A small wrist-only snap must have two measured outward increments,
        // then a distinct brake or return. One jumped tracking sample and
        // normal low-angle jitter do not supply that sequence.
        const bool shortSnap=peakAngle>=.28f && outwardSamples>=2 && largestStep<=.82f*peakAngle &&
            now-start>=35 && now-start<=200 && pathCm<=2.5f+12.f*peakAngle &&
            (omega<=1.8f || (omega>2.f && peakAngle-excursion>=.10f));
        // A settled undersized movement can be preparation for a separate
        // flick in the opposite direction. End it here so the next arc is
        // measured from the pose where the player actually started it.
        const bool measuredArc=outwardSamples>=2 && largestStep<=.90f*peakAngle;
        if(!shortSnap && (peakAngle<.45f || !measuredArc)){
            if(omega<=1.8f && speed<=.35f)cancel("short wrist arc");
            else reason="short wrist arc";
            return false;
        }
        if(omega<1.2f && speed<.35f){
            if(!settle)settle=now;
        }else settle=0;
        // A pronounced compact snap can flow into the next pose. A smaller
        // motion still needs a reversal or a short rest to distinguish it.
        const bool compactSnap=peakAngle>=.95f && now-start>=28 && now-start<=175 &&
                               pathCm<=3.f+12.f*peakAngle;
        // A wrist snap can end with a controlled deceleration while the hand
        // continues drifting. Use its angular motion, with a compact grip
        // path, instead of requiring the whole controller to stop for 65 ms.
        const bool brakedSnap=peakAngle>=.55f &&
            now-start>=40 && now-start<=240 && omega<=1.8f &&
            pathCm<=3.f+10.f*peakAngle;
        if(shortSnap || compactSnap || brakedSnap || (omega>2.f && peakAngle-excursion>=.12f) || (settle && now-settle>=65)){
            phase=0;start=settle=restSince=0;firedAt=now;reason="clean";return true;
        }
        reason="waiting for reverse or settle";
        return false;
    }
};
}
