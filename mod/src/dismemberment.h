// Optional presentation after an accepted VR hit. No damage, timing or animation authority.
#pragma once
#include "melee.h"

namespace death_fx {
using melee::V3;
using melee::Edge;
using melee::add;
using melee::sub;
using melee::mul;
using melee::len;
using melee::dot;

// Preserve the original diagnostic values for the two forearms and head.
// The same order is used in the mesh incidence masks (one bit per region).
enum class Part : uint8_t {
    None, Left, Right, Head, LeftArm, RightArm, LeftHand, RightHand,
    LeftThigh, RightThigh, LeftShin, RightShin, LeftFoot, RightFoot
};
constexpr unsigned regions=unsigned(Part::RightFoot);
constexpr bool nativePart(Part p) {
    return p==Part::Left || p==Part::Right || p==Part::Head;
}
constexpr unsigned mask(Part p) {
    return unsigned(p)>0 && unsigned(p)<=regions ? 1u<<(unsigned(p)-1) : 0;
}

inline V3 cross3(V3 a,V3 b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
inline bool valid(V3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
inline V3 along(V3 a,V3 b,float t) { return add(a,mul(sub(b,a),t)); }
inline bool valid(const Edge& e) {
    const float l=len(sub(e.tip,e.guard));
    return valid(e.tip) && valid(e.guard) && l>=34.f && l<=145.f;
}

// The melee receipt records a closing speed, which includes the other
// actor's movement. It is never enough on its own. Each accepted sample
// still needs a sweeping motion of the observed edge in the player's frame.
inline bool qualifying(const melee::Hit& hit) {
    // A close contact can be near the guard even on a quick swing. Below
    // 5 m/s require full travel and a direct, independently moving crossing.
    return hit.stroke && valid(hit.at) && hit.speed>=4.5f && hit.speed<=55.f &&
           hit.travel>=(hit.speed<5.f?14.f:9.f) && std::isfinite(hit.travel);
}
struct Sweep {
    Edge a{},b{};
    V3 displacement{}, contact{};
    float dt=0;
    bool reachTrimmed=false;
    V3 motion() const {return sub(sub(b.tip,a.tip),displacement);}
    bool sample(const melee::Core& path,const melee::Hit& hit) {
        dt=0;
        return qualifying(hit) && measured(path,hit.at);
    }
    enum class Step { Bad, Quiet, Moving };
    struct Trace {
        const char* reason="ok";
        float tickMs=0,poseMs=0,hand=0,tip=0,reachDelta=0;
        bool tracked=false,commonReach=false,motionOutlier=false,corroborated=false;
    };
    // Reject discontinuities, but do not compare distance between two XR
    // samples to the spacing of the game callbacks that consumed them.
    Step interval(const melee::Core& path,int i,int j,V3 point,Trace* trace=nullptr) {
        dt=0;reachTrimmed=false;
        Trace t{};
        auto result=[&](Step step,const char* why) {
            if(trace){t.reason=why;*trace=t;}
            return step;
        };
        if(i<0 || i>=j || j>=path.hn || j>=melee::HIST || !valid(point))
            return result(Step::Bad,"invalid interval");
        if(path.hms[j]<=path.hms[i] || path.hms[j]-path.hms[i]>65)
            return result(Step::Bad,"game time gap");
        t.tickMs=float(path.hms[j]-path.hms[i]);
        if(!path.hbOk[i] || !path.hbOk[j] || !valid(path.hb[i]) || !valid(path.hb[j]))
            return result(Step::Bad,"missing body pose");
        a=path.edges[i]; b=path.edges[j]; contact=point;
        if(!valid(a) || !valid(b))return result(Step::Bad,"invalid edge");
        if(a.source!=b.source)return result(Step::Bad,"pose source changed");
        displacement=sub(path.hb[j],path.hb[i]);
        if(!(len(displacement)<=t.tickMs*1.6f+2.f))return result(Step::Bad,"body discontinuity");
        t.poseMs=t.tickMs;
        if(a.poseNs || b.poseNs) {
            if(a.poseNs<=0 || b.poseNs<a.poseNs || b.poseNs-a.poseNs>65000000)
                return result(Step::Bad,"tracking time gap");
            t.tracked=true;
            t.poseMs=float(b.poseNs-a.poseNs)*1.e-6f;
            if(t.poseMs==0)return result(Step::Quiet,"repeated pose");
        }
        const float seconds=t.poseMs*.001f;
        const V3 e0=sub(a.tip,a.guard),e1=sub(b.tip,b.guard);
        const float l0=len(e0),l1=len(e1);
        t.reachDelta=fabsf(l0-l1);
        if(!(dot(e0,e1)>-.96f*l0*l1))return result(Step::Bad,"ambiguous turn");
        // The combat proxy extends after a parry and shortens at walls.
        // Only use the span present on BOTH samples. The disappearing or
        // newly exposed tip cannot supply either motion or a contact.
        if(t.reachDelta>9.f) {
            if(!t.tracked || a.source==Edge::Physical || t.reachDelta>70.f)
                return result(Step::Bad,"reach discontinuity");
            const float common=fminf(l0,l1);
            a.tip=add(a.guard,mul(e0,common/l0));
            b.tip=add(b.guard,mul(e1,common/l1));
            reachTrimmed=t.commonReach=true;
        }
        const V3 hand=sub(sub(b.guard,a.guard),displacement);
        // Speed sanity applies at the visible tip. The extra contact reach
        // beyond the visible blade can otherwise reject fast rotations.
        const float reach=fminf(76.f,fminf(l0,l1));
        const V3 visual=add(hand,sub(mul(e1,reach/l1),mul(e0,reach/l0)));
        t.hand=len(hand);t.tip=len(visual);
        // A fast rotation can exceed the fitted tip bound even when the
        // guard is steady. Only retain it when the independent input rail
        // confirms that same turn. Never waive a jump at the hand, a wall,
        // a source/reach transition, or a tracking gap.
        if(t.tip>seconds*5400.f+3.f && t.tip<=seconds*6200.f+3.f &&
           t.hand<=seconds*2050.f+3.f && t.tracked && !t.commonReach &&
           !a.limited && !b.limited && a.source==Edge::Fitted && t.reachDelta<.25f) {
            const auto u=sub(path.ht[i],path.hg[i]),v=sub(path.ht[j],path.hg[j]);
            const float x=len(u),y=len(v);
            const auto grip=sub(sub(path.hg[j],path.hg[i]),displacement);
            if(x>=34.f && x<=145.f && fabsf(x-y)<.25f &&
               dot(e0,u)>.88f*l0*x && dot(e1,v)>.88f*l1*y &&
               len(grip)<=seconds*2050.f+3.f) {
                const auto raw=add(grip,sub(mul(v,reach/y),mul(u,reach/x)));
                const float length=len(raw);
                t.corroborated=length>=.78f*t.tip && length<=seconds*6200.f+3.f &&
                               dot(raw,visual)>.92f*t.tip*length;
            }
        }
        if(!(t.hand<=seconds*2050.f+3.f) || (!(t.tip<=seconds*5400.f+3.f) && !t.corroborated)) {
            t.motionOutlier=true;
            return result(Step::Bad,t.hand>seconds*2050.f+3.f?"fitted guard jump":"fitted tip jump");
        }
        if(len(motion())<seconds*350.f)return result(Step::Quiet,"settled pose");
        dt=seconds;
        return result(Step::Moving,t.corroborated?"tip confirmed by input":"ok");
    }
    bool measured(const melee::Core& path,V3 point) {
        if(path.hn<2 || path.hn>melee::HIST){dt=0;return false;}
        const int j=path.hn-1;
        int i=j-1;
        if(interval(path,i,j,point)!=Step::Moving)return false;
        const V3 latest=motion();
        while(i>0 && path.hms[j]-path.hms[i]<16 &&
              path.hms[j]>path.hms[i-1] && path.hms[j]-path.hms[i-1]<=31) {
            Sweep prev{},total{};
            if(prev.interval(path,i-1,i,point)!=Step::Moving || dot(prev.motion(),latest)<=0 ||
               total.interval(path,i-1,j,point)!=Step::Moving)break;
            *this=total;
            --i;
        }
        return true;
    }
};

// The gameplay query can select a point on the straight path between
// samples, or one on the rigid arc. In a fast rotation those can be far
// apart. Retain the exact point that won the query, never sweep a second
// volume through the middle of the actor. The physical path supplies
// motion only. It is never substituted for the rendered hit position.
struct ContactMotion {
    V3 at{},axis{},velocity{};
    bool controller=false;
    float seconds=0;
    bool capture(const melee::Core& path,int j,const melee::Hit& hit,
                 const Sweep& s,const Sweep::Trace& trace) {
        if(j<1 || j>=path.hn || j>=melee::HIST || !trace.tracked || trace.poseMs<=0 ||
           trace.poseMs>65 || !valid(hit.at) || !std::isfinite(hit.railDistance) ||
           hit.railDistance<=0 || s.a.source!=s.b.source || s.b.source!=Edge::Fitted ||
           trace.commonReach || s.a.limited || s.b.limited)return false;
        const V3 a=sub(s.a.tip,s.a.guard),b=sub(s.b.tip,s.b.guard);
        const float l=len(a),r=len(b),station=hit.railDistance+s.b.rail;
        if(!(station>=10.f && station<=fminf(l,r)+.25f && fabsf(l-r)<.25f &&
             fabsf(s.a.rail-s.b.rail)<.25f))return false;
        const auto from=add(s.a.guard,mul(a,station/l));
        const auto to=add(s.b.guard,mul(b,station/r));
        float u=0,v=0;
        if(!(melee::segSeg(from,to,hit.at,hit.at,u,v)<=2.25f))return false;
        const auto dir=along(a,b,u);
        if(!(len(dir)>10.f))return false;
        axis=mul(dir,1.f/len(dir));
        at=hit.at;
        // We know where the hit was. Independently verify hand motion at
        // that point so that IK corrections cannot cause a cosmetic cut.
        const Edge e0{path.hg[j-1],path.ht[j-1]},e1{path.hg[j],path.ht[j]};
        if(!valid(e0) || !valid(e1))return false;
        const V3 p0=sub(e0.tip,e0.guard),p1=sub(e1.tip,e1.guard);
        const float x=len(p0),y=len(p1);
        if(!(fabsf(x-y)<.25f && hit.railDistance<=fminf(x,y)+.25f &&
             dot(p0,p1)>-.96f*x*y && dot(a,p0)>.65f*l*x && dot(b,p1)>.65f*r*y))return false;
        const V3 hand=sub(sub(e1.guard,e0.guard),s.displacement);
        const V3 turn=sub(mul(p1,1.f/y),mul(p0,1.f/x));
        const float elapsed=trace.poseMs*.001f;
        if(!(len(hand)<=elapsed*2050.f+3.f &&
             len(add(hand,mul(turn,fminf(76.f,fminf(x,y)))))<=elapsed*5400.f+3.f))return false;
        const auto delta=add(hand,mul(turn,hit.railDistance));
        const auto fitted=sub(sub(to,from),s.displacement);
        if(!(dot(delta,fitted)>.25f*len(delta)*len(fitted) &&
             len(delta)>=elapsed*350.f && len(delta)<=elapsed*5500.f))return false;
        velocity=mul(delta,1.f/elapsed);
        controller=trace.motionOutlier;
        seconds=elapsed;
        return true;
    }
};

// The ordinary hit volume contains armour and space outside the skeleton.
// A cosmetic match still has to reach the actual pre-reaction limb. Use a
// radius appropriate to the body region, not the torso's hit volume.
inline float regionRadius(Part part) {
    switch(part) {
    case Part::Head: return 12.f;
    case Part::LeftThigh: case Part::RightThigh: return 13.f;
    case Part::LeftArm: case Part::RightArm: return 11.f;
    case Part::LeftHand: case Part::RightHand:
    case Part::LeftFoot: case Part::RightFoot: return 8.f;
    default: return 9.f;
    }
}
// Only the *accepted* upright body shape may explain the distance from
// the gameplay contact to the rig. Copy a short inset at that point. This
// never alters a hit or guesses a joint from an unrelated actor or shield.
struct BodySurface {
    V3 contact{},inset{};
    float depth=0;
    void capture(const melee::Hit& h,const melee::Target& t,int bodyId,float padding) {
        *this={};
        if(!h.stroke || t.stroke!=h.stroke || t.id!=bodyId || t.id!=h.target ||
           t.owner>=0 || !valid(h.at) || !valid(t.a) || !valid(t.b) ||
           !(t.r>0 && t.r<=26.1f && padding>=0 && padding<=16.f) ||
           !(h.speed>=8.f && h.speed<=55.f))return;
        const V3 axis=sub(t.b,t.a);
        if(!(axis.z>=120.f && axis.z<=180.f && fabsf(axis.x)+fabsf(axis.y)<.5f))return;
        float u=0,v=0;
        const float d=sqrtf(melee::segSeg(h.at,h.at,t.a,t.b,u,v));
        if(!(d>8.f && d<=fminf(36.f,t.r+padding)+.05f))return;
        contact=h.at;
        depth=fminf(23.f,d*.70f);
        inset=along(h.at,along(t.a,t.b,v),depth/d);
    }
    bool supports(Part which,V3 joint,V3 blade,V3 plane,float offset) const {
        if(!depth || !(offset<=41.f) || !(len(sub(blade,contact))<=15.f))return false;
        // Keep the allowance in the measured cut plane. A torso touch
        // can't claim a head above the stroke or reach through the body.
        const float radius=regionRadius(which);
        const float extra=which==Part::Head?5.f:radius<=8.f?4.f:9.f;
        const float limit=which==Part::Head?31.f:radius<=8.f?32.f:41.f;
        const V3 gap=sub(joint,blade);
        if(!(offset<=limit && len(gap)<=limit && fabsf(dot(plane,gap))<=radius+4.f))return false;
        float u=0,v=0;
        return melee::segSeg(contact,inset,joint,joint,u,v)<=(radius+extra)*(radius+extra) &&
               u>.15f;
    }
};
inline const char* regionName(Part p) {
    constexpr const char* labels[]={"none","left forearm","right forearm","head",
        "left arm","right arm","left hand","right hand","left thigh","right thigh",
        "left shin","right shin","left foot","right foot"};
    static_assert(sizeof labels/sizeof *labels==regions+1);
    return mask(p)?labels[unsigned(p)]:labels[0];
}
struct Match {
    Part part=Part::None;
    float score=1e6f, speed=0;
    V3 at{},direction{};
    float closest=1e6f, bestCross=0, bestAngle=0;
    Part nearest=Part::None;
    float nearestLimit=0, nearestOffset=0;
    const char* nearestCheck="none";
    bool insetMatch=false;
    static float alignment(float d2,float direct) {
        if(d2<=direct*direct)return .22f;
        // Avoid a cliff at direct + 6 cm. A wider miss still needs a
        // clearer cut than direct contact, even on a quick swing.
        return .32f+.08f*fminf(1.f,fmaxf(0.f,(sqrtf(d2)-direct-6.f)/8.f));
    }
    void note(Part which,float d2,float limit,float offset,const char* why) {
        if(d2>=closest)return;
        nearest=which;closest=d2;nearestLimit=limit;nearestOffset=offset;nearestCheck=why;
    }
    // A confirmed lethal hit may land on the outside of a padded body
    // capsule before it reaches a joint. Keep a SECOND choice on the
    // measured path, never an extension of that path. A direct match in
    // the subsequent follow-through always wins over it.
    struct Alternative {
        Part part=Part::None;
        float score=1e6f, speed=0;
        V3 at{},direction{};
        bool insetMatch=false;
    } nearby;
    static float envelope(Part p,float closing) {
        if(!(closing>=5.f && closing<=55.f))return regionRadius(p);
        const float fraction=fminf(1.f,(closing-5.f)/9.f);
        const bool end=p==Part::LeftHand || p==Part::RightHand ||
                       p==Part::LeftFoot || p==Part::RightFoot;
        // Only the cosmetic locator uses this allowance. Small endpoints
        // remain tighter than shoulders and thighs. No gameplay hit is added.
        const bool major=p==Part::LeftArm||p==Part::RightArm||
                         p==Part::LeftThigh||p==Part::RightThigh;
        const float margin=p==Part::Head?13.f:end?17.f:major?25.f:22.f;
        // Intermediate closing speed can be small even for a fast cut
        // while both actors turn. Ease the shoulder of the curve without
        // enlarging the full-speed limit or accepting a slow brush.
        const float start=end?7.f:9.f;
        return fminf(major?36.f:31.f,regionRadius(p)+start+(margin-start)*fraction);
    }
    bool useNearby(){
        if(part!=Part::None || nearby.part==Part::None)return false;
        part=nearby.part;score=nearby.score;speed=nearby.speed;
        at=nearby.at;direction=nearby.direction;insetMatch=nearby.insetMatch;
        return true;
    }
    // Fallback only at the receipt's exact contact point. A straight
    // interpolation must never enlarge the normal region or its envelope.
    void atContact(const ContactMotion& h,Part which,V3 start,V3 end,float closing,const BodySurface& body={}) {
        if(!mask(which) || !(h.seconds>0) || !valid(start) || !valid(end))return;
        const auto segment=sub(end,start);
        const float length=len(segment);
        if(!(length>=2 && length<=(which==Part::Head?35.f:65.f)))return;
        float u=0,v=0;
        const float d2=melee::segSeg(h.at,h.at,start,end,u,v);
        const float direct=regionRadius(which),allowed=envelope(which,closing);
        const V3 joint=along(start,end,v);
        const bool padded=d2>allowed*allowed;
        const bool nearestNow=d2<closest;
        if(nearestNow)note(which,d2,allowed,sqrtf(d2),"distance");
        if(padded && !body.depth)return;
        const auto normal=cross3(h.axis,h.velocity);
        const float side=len(normal),magnitude=len(h.velocity);
        const float across=side*.01f;
        if(padded && (!(across>=6.f) ||
           !body.supports(which,joint,h.at,mul(normal,1.f/side),sqrtf(d2))))return;
        if(nearestNow)nearestCheck="motion";
        if(across>bestCross)bestCross=across;
        if(!(across>=(closing<5.f?4.5f:3.5f) && side>=.42f*magnitude && magnitude>0))return;
        const float square=fabsf(dot(normal,segment))/(side*length);
        if(square>bestAngle)bestAngle=square;
        if(nearestNow)nearestCheck="angle";
        if(!(square>=alignment(d2,direct)))return;
        if(nearestNow)nearestCheck="qualified";
        const float cost=d2+22.f*(1.f-square);
        if(d2<=direct*direct){
            if(cost<score){
                score=cost;part=which;speed=across;
                at=joint;direction=mul(h.velocity,1.f/magnitude);insetMatch=false;
            }
        }else if(part==Part::None && cost<nearby.score) {
            nearby={which,cost,across,joint,mul(h.velocity,1.f/magnitude),padded};
        }
    }
    // Compare the actual arc with each span. At a large change of orientation
    // the chord through the two tips has the wrong speed and direction near
    // the ends of the arc. Use the local tangent of the rigid rotation.
    void consider(const Sweep& s,Part which,V3 start,V3 end,float closing=0,const BodySurface& body={}) {
        if (!mask(which) || !(s.dt>0) || !valid(start) || !valid(end))return;
        const V3 span=sub(end,start);
        const float length=len(span);
        if (!(length>=2 && length<=(which==Part::Head?35:65)))return;
        const V3 limb=mul(span,1.f/length);
        const V3 d0=sub(s.a.tip,s.a.guard), d1=sub(s.b.tip,s.b.guard);
        const float l0=len(d0), l1=len(d1);
        if (!(l0>10 && l1>10))return;
        const V3 axis=mul(d0,1.f/l0), last=mul(d1,1.f/l1);
        const float cosine=fminf(1.f,dot(axis,last));
        if(!(cosine>-.96f))return;
        const V3 ortho=sub(last,mul(axis,cosine));
        const float sinAngle=len(ortho);
        const float angle=sinAngle>.0001f ? atan2f(sinAngle,cosine) : 0.f;
        const V3 tangent=angle>0 ? mul(ortho,1.f/sinAngle) : V3{};
        const V3 shift=sub(s.b.guard,s.a.guard);
        const V3 base=sub(shift,s.displacement);
        const float travel=len(shift)+fmaxf(l0,l1)*angle+fabsf(l0-l1);
        if (!(travel>=.25f && travel<=440.f))return;
        const int n=int(fminf(128.f,ceilf(travel*.5f)));
        const float direct=regionRadius(which), allowed=envelope(which,closing);
        for (int k=0;k<=n;++k) {
            const float f=float(k)/float(n), a=angle*f, c=cosf(a), sn=sinf(a);
            const V3 dir=add(mul(axis,c),mul(tangent,sn));
            const V3 g=add(s.a.guard,mul(shift,f));
            const float reach=l0+(l1-l0)*f;
            float u=0,v=0;
            const float d2=melee::segSeg(add(g,mul(dir,10)),add(g,mul(dir,reach)),start,end,u,v);
            const bool padded=d2>allowed*allowed;
            const bool nearestNow=d2<closest;
            if(!nearestNow && padded && (!body.depth || d2>41.f*41.f))continue;
            const float radius=10+u*(reach-10);
            const V3 at=along(start,end,v);
            const float offset=len(sub(s.contact,at));
            if(nearestNow)note(which,d2,allowed,offset,"distance");
            if(padded && (!body.depth || d2>41.f*41.f || offset>41.f || s.a.limited || s.b.limited))continue;
            // A lethal touch can be registered on the inner blade while
            // the outer blade crosses a joint. Permit the measured span,
            // bounded by the visible blade, only on continuous tracking.
            // Never extend a clipped, extrapolated or assist-only edge.
            const bool tracked=!padded && !s.reachTrimmed && closing>=5.f && s.a.poseNs>0 &&
                s.b.poseNs>s.a.poseNs && s.b.poseNs-s.a.poseNs<=65000000 &&
                !s.a.limited && !s.b.limited && s.a.source==s.b.source &&
                s.a.source!=Edge::Published && fabsf(l0-l1)<1.f;
            const float spanLimit=tracked?fminf(which==Part::Head?50.f:76.f,fminf(l0,l1)):0.f;
            if (!(offset<=fmaxf(which==Part::Head?48.f:62.f,spanLimit))){
                if(nearestNow)nearestCheck="contact offset";
                continue;
            }
            // A changing reach (such as parry assist) contributes no speed.
            const V3 change=add(base,mul(sub(mul(tangent,c),mul(axis,sn)),angle*radius));
            const V3 normal=cross3(dir,change);
            const float transverse=len(normal), magnitude=len(change);
            const float across=transverse/s.dt*.01f;
            if(padded && (!(across>=6.f) || !body.supports(which,at,add(g,mul(dir,radius)),
                                                   mul(normal,1.f/transverse),offset)))continue;
            if(nearestNow)nearestCheck="motion";
            if(across>bestCross)bestCross=across;
            if (!(across>=(closing>0 && closing<5.f?4.5f:3.5f) &&
                  transverse>=.42f*magnitude && magnitude>0))continue;
            const float square=fabsf(dot(normal,limb))/transverse;
            if(square>bestAngle)bestAngle=square;
            // A near match must not promote a glancing direct hit. Require
            // clearer alignment when only the expanded envelope overlaps.
            if(nearestNow)nearestCheck="angle";
            if (!(square>=alignment(d2,direct)))continue;
            if(d2<=direct*direct){
                const float cost=d2+.055f*offset*offset+22.f*(1.f-square);
                if (cost<score) {
                    score=cost; part=which; nearby={};insetMatch=false;
                    this->at=at; direction=mul(change,1.f/magnitude); speed=across;
                }
            }else if(part==Part::None && (offset<=(which==Part::Head?31.f:43.f) ||
                     (offset<=spanLimit && across>=5.f && square>=.40f))){
                // Prefer the side closest to both the actual sweep and
                // this victim's verified hit, not merely the widest limb.
                const float cost=d2+.22f*offset*offset+54.f*(1.f-square);
                if(cost<nearby.score)
                    nearby={which,cost,across,at,mul(change,1.f/magnitude),padded};
            }else if(part==Part::None){
                if(nearestNow)nearestCheck="contact offset";
                continue;
            }
            if(nearestNow)nearestCheck="qualified";
        }
    }
};

// Freeze only the world-space joint spans from the accepted hit. A
// later reaction or collapse cannot slide a different joint into that path.
struct Targets {
    struct Span { Part part; V3 a,b; };
    Span spans[regions+2]{};
    unsigned count=0;
    void add(Part p,V3 a,V3 b) {
        if (mask(p) && count<regions+2 && valid(a) && valid(b))spans[count++]={p,a,b};
    }
    void test(const Sweep& s,Match& result,float closing=0,const BodySurface& body={}) const {
        for(unsigned i=0;i<count;++i)result.consider(s,spans[i].part,spans[i].a,spans[i].b,closing,body);
    }
    Match closest(const Sweep& s) const {
        Match result;
        test(s,result);
        return result;
    }
};
// A standoff is a game-authored strike. Its opener has no VR contact,
// and even when a streak has one, only the game's lethal result counts.
// Keep this separate from ordinary, projectile, and scripted damage.
inline bool standoffStrike(bool active,uint32_t flags) {
    return active && (flags&0x63c00041u)==0x03c00001u;
}
inline bool authoredContact(const Targets& targets,V3 origin,Match& match) {
    if(!valid(origin) || match.part!=Part::None)return false;
    // No reconstructed controller pass. Choose the closest supported
    // upper-body attachment to the attacker, using this actor's pose.
    float best=1e9f;
    for(unsigned i=0;i<targets.count;++i) {
        const auto& joint=targets.spans[i];
        if(!nativePart(joint.part))continue;
        const float length=len(sub(joint.b,joint.a));
        if(!(length>=2.f && length<=(joint.part==Part::Head?35.f:65.f)))continue;
        const auto at=along(joint.a,joint.b,.5f);
        auto delta=sub(at,origin);
        delta.z=0;
        const float d=len(delta);
        if(!(d>.1f && d<best && d<=700.f && fabsf(at.z-origin.z)<350.f))continue;
        best=d;
        match.part=joint.part;
        match.at=at;
        // Initial motion is presentation only. No fabricated controller
        // speed is sent to the combat system or logged as measured.
        match.direction=mul(delta,1.f/d);
        match.speed=8.f;
    }
    return match.part!=Part::None;
}
struct Victim {
    uintptr_t actor=0,definition=0,hero=0;
    uint64_t epoch=0;
    uint32_t generation=0;
    bool same(const Victim& other) const {
        return actor && definition && hero && actor!=hero &&
            actor==other.actor && definition==other.definition && hero==other.hero &&
            epoch==other.epoch && generation==other.generation;
    }
};
struct Receipt {
    Victim victim{};
    uint64_t stroke=0, when=0;
    Sweep sweep{};
    Targets targets{};
    uint64_t pose=0;
    uint64_t contactPose=0;
    float closing=0;
    unsigned segments=0;
    int joints=0;
    bool extended=false;
    const char* rejection=nullptr;
    const char* route="capture";
    // Only fixed-size snapshots cross the hit callback. Expensive intersection
    // work runs after a confirmed lethal receipt, never for ordinary damage.
    Sweep evidence[melee::HIST-1]{};
    unsigned recorded=0;
    Sweep::Trace trace{};
    ContactMotion impact{};
    BodySurface body{};
    bool standoff=false;
    bool seedOnly=false;
    // Armed only by the game's confirmed same-actor perfect counter
    // route, never by an ordinary strike inside a timer.
    bool perfectCounter=false;
    bool assisted=false;
    bool lead(Match& match) {
        for(unsigned i=0;i<recorded;++i) {
            ++segments;
            targets.test(evidence[i],match,closing,i==0 && !seedOnly && !trace.commonReach ? body : BodySurface{});
            if(match.part!=Part::None){route=i?"lead-in":"contact";return true;}
        }
        return false;
    }
    bool current(const Victim& now,uint64_t pass,uint64_t ms) const {
        return stroke && stroke==pass && victim.same(now) && ms>=when && ms-when<=180;
    }
    bool accepts(const Victim& now,uint64_t pass,uint64_t ms) const {
        return current(now,pass,ms) && !rejection && (sweep.dt>0 || contactPose ||
                   (perfectCounter && !standoff && targets.count));
    }
    // The hit shape can register in front of the flesh or an arm can be
    // crossed just before reaching it. Keep only consecutive measured
    // intervals along this motion. Stroke and hms are QPC, when is uptime.
    // The two time bases are deliberately never subtracted from each other.
    bool capturePath(const melee::Core& path,const melee::Hit& hit) {
        if (recorded || contactPose) {rejection="reused evidence";return false;}
        if (!qualifying(hit)) {rejection="receipt speed/travel";return false;}
        if (path.hn<2 || path.hn>melee::HIST){rejection="no history";return false;}
        const int j=path.hn-1;
        pose=contactPose=path.hms[j];
        if(!pose || !path.hbOk[j] || !valid(path.hb[j]) || !valid(path.edges[j])) {
            rejection="invalid contact pose";return false;
        }
        closing=hit.speed;
        sweep.b=path.edges[j];sweep.contact=hit.at;
        // Up to one 30 Hz step before the contact. At high refresh, test
        // the individual segments instead of interpolating over their bend.
        const bool knownOnset=stroke<=pose && pose-stroke<=600;
        V3 recent{};
        for(int k=j;k>0;--k) {
            if(k!=j && (path.hms[k]>pose || pose-path.hms[k]>34 ||
               (knownOnset && path.hms[k]<=stroke) || pose-path.hms[k-1]>52))break;
            Sweep one{};
            const auto step=one.interval(path,k-1,k,hit.at,k==j?&trace:nullptr);
            if(k==j && (step==Sweep::Step::Moving || trace.motionOutlier))
                impact.capture(path,j,hit,one,trace);
            if(step==Sweep::Step::Bad) {
                // A bad *previous* sample is not a bad contact position.
                // Start a new segment here and require measured motion on
                // this same pass. Never draw through the missing interval.
                if(k==j)seedOnly=!(impact.seconds>0);
                break;
            }
            // A small settling movement can follow the cut before damage
            // resolves. Never join the opposite side of a real reversal.
            if(step==Sweep::Step::Quiet && !one.dt && one.a.poseNs>0 && one.a.poseNs==one.b.poseNs)
                continue;
            const V3 delta=one.motion();
            if(dot(recent,recent)>=1.f && dot(delta,delta)>=.25f && dot(recent,delta)<=0)break;
            if(step==Sweep::Step::Quiet) {
                if(sweep.dt>0 || pose-path.hms[k-1]>34)break;
                recent=add(recent,delta);
                continue;
            }
            if(sweep.dt>0 && dot(delta,sweep.motion())<=0)break;
            recent=delta;
            if(sweep.dt==0)sweep=one;
            evidence[recorded++]=one;
        }
        return true;
    }
    const char* stop="none";
    // Give a direct cut priority on every sample. A close, transverse
    // near match no longer needs to wait for a reversal or an 84 ms timeout
    // once the same pass has continued beyond the point of contact.
    bool settled(Match& m) {
        if(m.part!=Part::None || !contactPose || pose<contactPose ||
           pose-contactPose<28 || m.nearby.part==Part::None)return false;
        const float limit=regionRadius(m.nearby.part)+6.f;
        if(m.nearby.score>limit*limit+60.f || !finishEvidence(m))return false;
        stop="settled";
        return true;
    }
    bool finishEvidence(Match& match) {
        if(rejection || !stroke || match.part!=Part::None)return false;
        // The game's chord can directly cross one region while the rigid
        // arc only grazes another. Resolve the exact contact before accepting
        // any less precise candidate, including one found during settling.
        if(impact.seconds>0) {
            for(unsigned i=0;i<targets.count;++i) {
                const auto& region=targets.spans[i];
                match.atContact(impact,region.part,region.a,region.b,closing,body);
            }
            if(match.part!=Part::None) {
                route=impact.controller?"controller-at-contact":"swept-contact";
                return true;
            }
        }
        if(!(segments || impact.seconds>0) || !match.useNearby())return false;
        route=match.insetMatch?"body-contact":"near-contact";
        return true;
    }
    // Only an already confirmed perfect counter gets an authored
    // attachment when the measured cut didn't qualify. Prefer the
    // closest pre-reaction joint to the actual impact. An assisted
    // riposte has no contact and uses the same origin rule as a standoff.
    bool counterMatch(Match& m,V3 point,bool contact) {
        if(!perfectCounter || standoff || rejection || !stroke || !targets.count)return false;
        if(m.part!=Part::None || finishEvidence(m))return true;
        if(!valid(point))return false;
        if(!contact) {
            if(!authoredContact(targets,point,m))return false;
            route="perfect-assisted";
            return true;
        }
        float best=1e9f;
        for(unsigned i=0;i<targets.count;++i) {
            const auto& span=targets.spans[i];
            const float length=len(sub(span.b,span.a));
            if(!mask(span.part) || !(length>=2 && length<=(span.part==Part::Head?35:65)))continue;
            float u=0,v=0;
            const float cost=melee::segSeg(point,point,span.a,span.b,u,v);
            if(!(cost<best && cost<=180.f*180.f))continue;
            const auto at=along(span.a,span.b,v);
            auto dir=impact.seconds>0?impact.velocity:recorded?evidence[0].motion():sub(at,point);
            const float speed=len(dir);
            if(!std::isfinite(speed))continue;
            best=cost;m.part=span.part;m.at=at;
            m.direction=speed>.01f?mul(dir,1.f/speed):V3{0,0,1};
            m.speed=8.f; // presentation impulse, never a gameplay speed
        }
        if(m.part==Part::None)return false;
        route="perfect-contact";
        return true;
    }
    // A repeated pose has no path length. Wait for the next valid sample,
    // never project it. Reject a source change, gap, reversal or new pass.
    bool follow(const melee::Core& path,uint64_t pass,uint64_t ms,Match& match) {
        const auto end=[&](const char* why){stop=why;return false;};
        if(ms<when || ms-when>84)return end("time");
        if(pass!=stroke || !pass)return end("pass");
        if(path.hn<2 || path.hn>melee::HIST)return end("history");
        const int j=path.hn-1;
        const uint64_t t=path.hms[j];
        if(!t || t<pose || t-pose>65 || (contactPose && t-contactPose>84))return end("sample-time");
        if(t==pose)return (path.hbOk[j] && valid(path.hb[j]) && valid(path.edges[j]) &&
                          path.edges[j].source==sweep.b.source) || end("invalid-repeat");
        int k=j-1;
        while(k>0 && path.hms[k]>pose)--k;
        if(path.hms[k]!=pose || path.edges[k].source!=sweep.b.source)return end("path-break");
        for(;k<j;++k) {
            Sweep next{};
            Sweep::Trace status{};
            const auto step=next.interval(path,k,k+1,sweep.contact,&status);
            if(step==Sweep::Step::Bad)return end(status.reason);
            if(next.b.source!=sweep.b.source)return end("pose source changed");
            if(step==Sweep::Step::Moving) {
                if(sweep.dt>0 && dot(next.motion(),sweep.motion())<=0)return end("reversal");
                if(!sweep.dt)sweep=next;
                ++segments;
                targets.test(next,match,closing);
                if(match.part!=Part::None){route="follow-through";pose=path.hms[k+1];return true;}
            }
        }
        pose=t;
        return true;
    }
};
inline bool lethal(float before,float after) {
    return before>0 && after<=0 && std::isfinite(before) && std::isfinite(after);
}
enum class Decision { Reject, Wait, Ready, FinishCounter };
inline Decision decide(const Victim& saved,const Victim& now,uint64_t when,uint64_t ms,
                       float health,int state,bool perfectCounter=false) {
    if (!saved.same(now) || ms<when || ms-when>180 || !std::isfinite(health) ||
        health>0 || state<0 || state>3)return Decision::Reject;
    if(state==2)return perfectCounter && health==0.f ? Decision::FinishCounter : Decision::Reject;
    return state==3?Decision::Ready:Decision::Wait;
}
// One budget for authored pieces and the fallback. Do not multiply the
// number of effects when several targets are hit within the same tick.
struct Budget {
    uint64_t until[8]{};
    unsigned next=0;
    bool available(uint64_t ms) const {return ms>=until[next];}
    void used(uint64_t ms) {until[next]=ms+20000; next=(next+1)%8;}
};
}
