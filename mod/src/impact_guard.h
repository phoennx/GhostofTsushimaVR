#pragma once
#include "adult_intercept.h"

// Supplementary evidence for a *normal block at damage delivery*. These
// samples never enter the parry/motion grader, attack reach, or a combo latch.
namespace impact_guard {
using namespace adult_intercept;
struct Leg {V3 hip{},knee{},ankle{},toe{};};
struct Feet {
    uintptr_t model=0,layout=0;
    Leg leg[2]{};
};
struct Stop {
    uint64_t at=0;
    V3 point{}; // on the player's actual weapon, relative to Jin
    float gap=0;
    int leg=-1;
};
struct Track {
    Observation prev{};
    Feet feet{};
    Stop high{},kick{};
    float minGrip=-1,closestFoot=-1;
    unsigned samples=0;

    static bool lane(V3 point,V3 hero,V3 enemy,float cm,float bottom) {
        auto forward=sub(enemy,hero);forward.z=0;
        const auto size=len(forward);
        if(!(size>15.f*cm && size<=310.f*cm))return false;
        const float depth=dot(point,forward)/size;
        const float side=fabsf(point.y*forward.x-point.x*forward.y)/size;
        return point.z>=bottom*cm && point.z<=212.f*cm && depth>=10.f*cm &&
            depth<size && depth<=115.f*cm && side<=(bottom>100.f?36.f:39.f)*cm;
    }
    static bool remains(const Stop& hit,const Observation& o,float cm){
        if(!hit.at || o.at<hit.at || o.at-hit.at>65 ||
           !lane(hit.point,o.hero,o.attacker,cm,hit.leg<0?114.f:30.f))return false;
        const auto steel=guardSpan(o.hand.blade,o.hand.hilt);
        return spansPoint(steel,add(o.hero,hit.point),cm,o.hand.hilt>0);
    }
    // A fast descending cut may cross the top guard between two queries,
    // then be below the grip by HitProc. No widening the whole sword or
    // accepting a parked pommel beside a horizontal attack.
    void overhead(const Observation& o,const Rules& r,float ms){
        const float cm=.01f*r.units;
        if(o.gripRole!=3 || prev.gripRole!=3 || !prev.known || !o.known ||
           prev.second!=o.second || o.hand.hilt<8*cm ||
           o.hand.hilt>45*cm || r.gapCm<=10.f){high={};return;}
        const auto before=sub(prev.enemy.tip,prev.enemy.guard);
        const auto now=sub(o.enemy.tip,o.enemy.guard);
        if(!(dot(before,now)>0 && fabsf(len(before)-len(now))<12*cm &&
             travel(prev.enemy,o.enemy)<=(7.f+ms*4.5f)*cm &&
             len(sub(prev.enemy.guard,o.enemy.guard))<=(5.f+ms*2.6f)*cm)){
            high={};return;
        }
        if(!remains(high,o,cm))high={};
        const auto delta=sub(o.hero,prev.hero);
        if(fmaxf(prev.hand.blade.guard.z-prev.hero.z,o.hand.blade.guard.z-o.hero.z)<88.f*cm)return;
        // Match a point on the advancing weapon, not the player's raised
        // hand. Never interpolate between the two swords of a paired rig.
        auto drop=[&](float part){
            return mix(prev.enemy.guard,prev.enemy.tip,part).z-mix(o.enemy.guard,o.enemy.tip,part).z;
        };
        const float descent=fmaxf(drop(0),drop(1));
        if(descent<-.15f*ms*cm){ high={};return; }
        if(descent<.20f*ms*cm)return;
        const float tol=fminf(20.f,r.gapCm)*cm;
        const int n=int(fminf(40.f,1+ceilf((travel(prev.enemy,o.enemy)+
                             travel(o.hand.blade,prev.hand.blade))/(4.f*cm))));
        for(int i=n;i>=0;--i){
            const float t=float(i)/n;
            const auto katana=between(prev.hand.blade,o.hand.blade,t);
            const auto sword=between(prev.enemy,o.enemy,t);
            // Recede from the very end. A near miss past the pommel
            // should not score simply because the other blade is fast.
            const auto span=guardSpan(katana,o.hand.hilt);
            float a=0,b=0;
            const float gap=segSeg(span.guard,katana.guard,sword.guard,sword.tip,a,b);
            if(!(gap<=tol*tol && a*o.hand.hilt>=3.f*cm && b>=.08f &&
                 transverse(katana,sword,fmaxf(25.f,r.crossDeg))))continue;
            const auto point=mix(span.guard,katana.guard,a);
            const auto enemyPoint=mix(sword.guard,sword.tip,b);
            const auto me=mix(prev.hero,o.hero,t);
            const auto local=sub(point,me);
            if(!lane(local,me,mix(prev.attacker,o.attacker,t),cm,114.f) ||
               !transverse(katana,{me,mix(prev.attacker,o.attacker,t)},r.crossDeg) ||
               enemyPoint.z<point.z-4*cm)continue;
            // The SAME weapon section must descend in both world and
            // player space. A player simply lifting into still steel fails.
            const float dz=drop(b);
            if(fminf(dz,dz+delta.z)<.20f*ms*cm)continue;
            const auto stationary=add(point,sub(prev.hero,me));
            const float approach=len(sub(mix(prev.enemy.guard,prev.enemy.tip,b),stationary));
            const auto end=add(point,sub(o.hero,me));
            const float after=len(sub(mix(o.enemy.guard,o.enemy.tip,b),end));
            if(approach+after<.10f*cm || (after>approach && !i))continue;
            // The hit can already be on the rising side of the distance
            // curve. Require actual approach or passage through this level.
            if(approach<sqrtf(gap)+.08f*ms*cm &&
               !(mix(prev.enemy.guard,prev.enemy.tip,b).z>=stationary.z &&
                 mix(o.enemy.guard,o.enemy.tip,b).z<=end.z))continue;
            Stop test{o.at-uint64_t(ms*(1.f-t)+.5f),local,sqrtf(gap)/cm,-1};
            if(!remains(test,o,cm))continue;
            high=test;
            return;
        }
    }
    // A foot must be well above a planted stride, extended out of its
    // actor's body and actively coming toward the defender. Running body
    // translation, a dangling boot, a turn and moving the controller
    // through a stationary shin cannot supply approach on their own.
    void legs(const Observation& o,const Feet& legs,const Rules& r,float ms){
        const float cm=.01f*r.units;
        if(!legs.model || !legs.layout || legs.model!=feet.model || legs.layout!=feet.layout){
            kick={};return;
        }
        V3 axis=sub(o.attacker,o.hero);axis.z=0;
        const float size=len(axis);
        if(!(size>=25.f*cm && size<240.f*cm)){kick={};return;}
        axis=mul(axis,1/size);
        auto depth=[&](V3 pt){return dot(pt,axis);};
        if(!remains(kick,o,cm))kick={};
        for(int side=0;side<2;++side){
            const auto& f=legs.leg[side];const auto& p=feet.leg[side];
            const auto move=sub(p.ankle,f.ankle);
            const float body=depth(sub(o.attacker,prev.attacker));
            const float close=depth(move);
            const float rel=close+body, guard=close+depth(sub(o.hero,prev.hero));
            if(kick.leg==side && (rel<-.12f*ms*cm || f.ankle.z-o.attacker.z<24*cm))kick={};
            if(rel<.11f*ms*cm || guard<.11f*ms*cm || close<.07f*ms*cm ||
               len(move)>(4.f+2.3f*ms)*cm || len(sub(f.toe,p.toe))>(6.f+2.7f*ms)*cm)continue;
            const float limit=cm*fminf(16.f,r.gapCm);
            const int steps=int(fminf(32.f,1+ceilf((len(move)+travel(prev.hand.blade,o.hand.blade))/(4*cm))));
            for(int i=steps;i>=0;--i){
                const float t=float(i)/steps;
                const auto hip=mix(p.hip,f.hip,t),knee=mix(p.knee,f.knee,t);
                const auto ankle=mix(p.ankle,f.ankle,t),toe=mix(p.toe,f.toe,t);
                const auto enemy=mix(prev.attacker,o.attacker,t),hero=mix(prev.hero,o.hero,t);
                if(ankle.z-enemy.z<33.f*cm || ankle.z-hero.z<28.f*cm ||
                   depth(sub(hip,ankle))<37.f*cm || depth(sub(enemy,ankle))<31.f*cm ||
                   depth(sub(knee,ankle))<7.f*cm || len(sub(ankle,hip))<55.f*cm)continue;
                const auto sword=between(prev.hand.blade,o.hand.blade,t);
                const auto span=guardSpan(sword,o.hand.hilt);
                // Limit the contact to shin and boot rather than including
                // the thigh, hip or an upright torso collision capsule.
                for(int boot=0;boot<2;++boot){
                    float u,v;
                    const auto start=boot?ankle:mix(knee,ankle,.18f);
                    const auto end=boot?toe:ankle;
                    const float d=segSeg(span.guard,span.tip,start,end,u,v);
                    if(closestFoot<0 || d<closestFoot*closestFoot*cm*cm)closestFoot=sqrtf(d)/cm;
                    if(!(d<=limit*limit && ((u>.03f && u<.97f) || d<=9*cm*cm)))continue;
                    const auto local=sub(mix(span.guard,span.tip,u),hero);
                    if(!lane(local,hero,enemy,cm,30.f) ||
                       !transverse(sword,{hip,ankle},r.crossDeg))continue;
                    Stop test{o.at-uint64_t(ms*(1.f-t)+.5f),local,sqrtf(d)/cm,side};
                    if(remains(test,o,cm)){kick=test;return;}
                }
            }
        }
    }
    void sample(const Observation& o,const Feet& current,const Rules& r) {
        const auto& p=o.hand;
        const float cm=.01f*r.units;
        if(!r.watchArrival || !o.swing.same(o.swing) || o.swing.delayed ||
           !o.swing.instance || !o.swing.generation || !o.swing.component || !o.swing.occurrence ||
           !p.draw || !p.chain || !p.stamp.valid() || !p.blade.valid(r.units) ||
           !blade_contact::sane(o.hero) || !blade_contact::sane(o.attacker) ||
           !p.trackedAt || o.at<p.trackedAt || o.at-p.trackedAt>60 ||
           (o.known && (!blade_contact::sane(o.enemy.guard) || !blade_contact::sane(o.enemy.tip)))) {*this={};return;}
        if(prev.at && o.at<prev.at)return;
        if(prev.at && prev.swing.same(o.swing) && p.draw==prev.hand.draw &&
           p.chain==prev.hand.chain && p.stamp.sameSpace(prev.hand.stamp) &&
           p.stamp.sample>=prev.hand.stamp.sample && p.stamp.sample-prev.hand.stamp.sample<=65000000 &&
           p.hilt==prev.hand.hilt && o.at-prev.at<=65 &&
           len(sub(o.hero,prev.hero))<=42*cm && len(sub(o.attacker,prev.attacker))<=60*cm &&
           len(sub(p.blade.guard,prev.hand.blade.guard))<=40*cm &&
           dot(sub(p.blade.tip,p.blade.guard),sub(prev.hand.blade.tip,prev.hand.blade.guard))>0) {
            if(o.at==prev.at)return;
            const float ms=float(o.at-prev.at);
            overhead(o,r,ms);
            legs(o,current,r,ms);
        }else *this={};
        prev=o;feet=current;
        if(current.model)++samples;
        if(o.gripRole==3 && o.known && p.hilt>0){
            float s,t;
            const float gap=sqrtf(segSeg(guardSpan(p.blade,p.hilt).guard,p.blade.guard,
                                         o.enemy.guard,o.enemy.tip,s,t))/cm;
            if(minGrip<0 || gap<minGrip)minGrip=gap;
        }
    }
    Stop decision(const Swing& swing,const Frame& p,uint64_t now,float units)const {
        if(!swing.same(prev.swing) || swing.delayed || now<prev.at || now-prev.at>32 ||
           p.draw!=prev.hand.draw || p.chain!=prev.hand.chain ||
           !p.stamp.matches(prev.hand.stamp) || now<p.trackedAt || now-p.trackedAt>60)return {};
        Observation o=prev;o.at=now;
        if(remains(high,o,.01f*units))return high;
        return remains(kick,o,.01f*units)?kick:Stop{};
    }
};
} // namespace impact_guard
