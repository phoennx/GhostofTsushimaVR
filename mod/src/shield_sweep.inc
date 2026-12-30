// Inside melee. Resolve first contact before spending the owner's pass.
// Both surfaces see the same blade, trim, sample interval and rotation.
namespace shield_sweep {
struct Pose {
    Shield plate{};
    V3 a{}, b{};
    int owner=-1;
    float bodyRadius=0;
    uint64_t clearFrom=0;
};
struct Contact {
    float time=2, along=0;
    V3 point{};
    V3 normal{};
    float bodyTime=2.f;
    bool bodyFirst=false;
    bool clear=false; // continuous plate, no strike in this interval
};
inline V3 mix(V3 a,V3 b,float f){return add(a,mul(sub(b,a),f));}

// Clip a segment to the plate depth, then to its elliptical rim. A box
// around a round shield would block cuts through the four empty corners.
inline bool plateEntry(V3 a,V3 b,V3 r,float margin,float& along){
    const V3 d=sub(b,a);
    const float half=r.x+margin;
    float lo=0,hi=1;
    if(fabsf(d.x)<1.e-5f){
        if(fabsf(a.x)>half)return false;
    }else{
        const float p=(-half-a.x)/d.x,q=(half-a.x)/d.x;
        lo=fmaxf(0.f,fminf(p,q));hi=fminf(1.f,fmaxf(p,q));
        if(lo>hi)return false;
    }
    const float y=a.y/r.y,z=a.z/r.z,dy=d.y/r.y,dz=d.z/r.z;
    const float aa=dy*dy+dz*dz,ab=y*dy+z*dz;
    const float radial=1.f+margin/fminf(r.y,r.z);
    const float cc=y*y+z*z-radial*radial;
    if((aa*lo+2*ab)*lo+cc<=0.f){along=lo;return true;}
    if(!(aa>1.e-10f))return false;
    const float discriminant=ab*ab-aa*cc;
    if(!(discriminant>=0.f))return false;
    const float entry=(-ab-sqrtf(discriminant))/aa;
    if(!(entry>=lo && entry<=hi))return false;
    along=entry;
    return true;
}
inline bool contact(const Shield& s,V3 start,V3 tip,float margin,float& along){
    const V3 a=s.local(start),b=s.local(tip);
    bool hit=plateEntry(a,b,s.radius,margin,along);
    if(s.spike>0.f){
        // Only the central boss protrudes to the full depth of a spiked
        // shield. Do not turn that protrusion into a second full plate.
        const V3 offset{s.radius.x+s.spike*.5f,0,0};
        const float radius=fminf(s.radius.y,s.radius.z)*.15f;
        float u;
        if(plateEntry(sub(a,offset),sub(b,offset),{s.spike*.5f,radius,radius},margin,u)
           && (!hit || u<along)){hit=true;along=u;}
    }
    return hit;
}
struct Path {
    Edge p{},q{};
    V3 axis{},tangent{};
    float angle=0,length=0,delta=0,skip=0,speed=0;
    Path(const Edge& a,const Edge& b,const Cfg& cfg):p(a),q(b),skip(cfg.bladeSkipCm){
        const V3 u=sub(a.tip,a.guard),v=sub(b.tip,b.guard);
        const float l=len(u),r=len(v);
        speed=fmaxf(len(sub(a.guard,b.guard)),len(sub(a.tip,b.tip)));
        if(!(l>skip && r>skip && l>1.f && r>1.f && fabsf(l-r)<.125f))return;
        const float cosine=dot(u,v)/(l*r);
        if(!(cosine>-.999f && cosine<.999999f))return;
        axis=mul(u,1.f/l);
        const auto t=sub(v,mul(axis,dot(axis,v)));
        const float size=len(t);
        if(!(size>1.e-4f))return;
        tangent=mul(t,1.f/size);angle=acosf(cosine);length=l;delta=r-l;
        speed=len(sub(a.guard,b.guard))+angle*fmaxf(l,r)+fabsf(l-r);
    }
    void sample(float f,V3& start,V3& tip) const {
        const V3 pivot=mix(p.guard,q.guard,f);
        if(angle>0 && f>0 && f<1){
            const auto dir=add(mul(axis,cosf(angle*f)),mul(tangent,sinf(angle*f)));
            start=add(pivot,mul(dir,skip));tip=add(pivot,mul(dir,length+delta*f));
        }else{
            tip=mix(p.tip,q.tip,f);
            const V3 dir=sub(tip,pivot);
            start=add(pivot,mul(dir,skip/fmaxf(1.f,len(dir))));
        }
    }
};
// Conservative interval bounds prune the empty parts of a sweep. Only
// a zero-margin test may produce a contact, including at the endpoints.
template<class Probe>
inline bool first(const Probe& test,float speed,Contact& hit) {
    if(test(0.f,0.f,hit))return true;
    if(!(speed>0.001f && std::isfinite(speed)))return test(1.f,0.f,hit);
    // The plate and capsule have independent motion bounds. Comparing
    // their first coarse samples can reverse the order of a close cross.
    // Refine each actual entry within its own last missed interval.
    const auto refine=[&](float a,float b){
        for(int i=0;i<9;++i){
            const float mid=.5f*(a+b);
            if(test(mid,0.f,hit))b=mid;
            else a=mid;
        }
        return true;
    };
    struct Span {float a,b;};
    Span stack[16]={{0,1}};
    int count=1;
    for(int checks=0;count && checks<192;++checks){
        const auto w=stack[--count];
        const float mid=(w.a+w.b)*.5f,bound=(w.b-w.a)*.5f*speed;
        Contact discard{};
        if(!test(mid,bound,discard))continue;
        if(bound<.06f || w.b-w.a<=1.f/4096.f){
            if(test(mid,0.f,hit))return refine(w.a,mid);
            if(test(w.b,0.f,hit))return refine(mid,w.b);
        }else{
            stack[count++]={mid,w.b};
            stack[count++]={w.a,mid};
        }
    }
    // A near-parallel graze can exhaust the subdivision budget before
    // reaching a later crossing. Cover the remaining path in order and
    // refine the first actual overlap. Never accept a padded probe.
    if(count){
        const float start=stack[count-1].a;
        float left=start;
        for(int i=1;i<=256;++i){
            float right=start+(1.f-start)*(float(i)/256.f);
            if(test(right,0.f,hit))return refine(left,right);
            left=right;
        }
        return false;
    }
    return test(1.f,0.f,hit);
}
inline Shield poseAt(const Shield& p,const Shield& q,float f){
    if(f>=1)return q;
    if(f<=0)return p;
    Shield out=q;out.center=mix(p.center,q.center,f);
    // Keep a rigid frame during a turn. Normalizing the three axes
    // independently would shear a rim during combined yaw and pitch.
    for(int i=0;i<3;++i){
        auto x=mix(p.axis[i],q.axis[i],f);
        for(int j=0;j<i;++j)x=sub(x,mul(out.axis[j],dot(x,out.axis[j])));
        out.axis[i]=mul(x,1.f/len(x));
    }
    return out;
}
// For translation, a blade entirely to one side of the plate cannot
// reach it. In particular, a parallel near miss needs no subdivisions.
inline bool depthMiss(const Shield& p,const Shield& q,const Edge& a,const Edge& b){
    const float d0=dot(sub(a.guard,p.center),p.axis[0]),d1=dot(sub(a.tip,p.center),p.axis[0]);
    const float d2=dot(sub(b.guard,q.center),q.axis[0]),d3=dot(sub(b.tip,q.center),q.axis[0]);
    return fmaxf(fmaxf(d0,d1),fmaxf(d2,d3))< -fmaxf(p.radius.x,q.radius.x) ||
           fminf(fminf(d0,d1),fminf(d2,d3))>fmaxf(p.radius.x+p.spike,q.radius.x+q.spike);
}
// Point a rim strike out of the actual elliptical side. A face strike
// can clip at the very edge too, so the cap keeps its normal at a seam.
inline V3 surfaceNormal(const Shield& s,V3 point,V3 cap){
    const auto p=s.local(point);
    const bool boss=s.spike>0.f && p.x>s.radius.x;
    const float depth=boss?s.radius.x+s.spike-p.x:s.radius.x-fabsf(p.x);
    if(!(depth>.005f))return cap;
    const float r=fminf(s.radius.y,s.radius.z)*.15f;
    const float y=boss?r:s.radius.y,z=boss?r:s.radius.z;
    const float dy=p.y/(y*y),dz=p.z/(z*z);
    if(!(p.y*dy+p.z*dz>.998f))return cap;
    const auto n=add(mul(s.axis[1],dy),mul(s.axis[2],dz));
    return mul(n,1.f/len(n));
}
// A padding-only body hit cannot clear an observed plate. Conversely,
// for an actual plate crossing, testing only the body's end pose misses
// a moving actor that already crossed the blade and moved clear.
inline bool beforeBody(const Target& t,const Pose& previous,const Edge* prior,
                       const Edge& current,const Cfg& cfg,bool bodyHit,Contact& hit){
    hit={};
    // Interpolate about this actor. At open-world coordinates an absolute
    // float step can span several of the sub-samples near first contact.
    const V3 origin=t.a;
    const auto local=[&](Edge e){e.guard=sub(e.guard,origin);e.tip=sub(e.tip,origin);return e;};
    const auto edge=local(current),oldEdge=prior?local(*prior):edge;
    const auto *prev=prior?&oldEdge:nullptr;
    auto s=t.shield,old=previous.plate;
    s.center=sub(s.center,origin);old.center=sub(old.center,origin);
    const bool pair=prev && (cfg.sweepMs==1 || cfg.sweepMs==0);
    const bool tipOnly=pair && !cfg.sweepMs;
    bool continuous=pair && previous.owner==t.id &&
        s.item==old.item && s.definition==old.definition && s.slot==old.slot &&
        len(sub(old.center,s.center))<100.f && len(sub(s.radius,old.radius))<.5f;
    float rotation=0;
    if(continuous)for(int i=0;i<3;++i){
        const float turn=len(sub(old.axis[i],s.axis[i]));
        if(!(turn<1.f)){continuous=false;break;}
        rotation+=turn*turn;
    }
    const Path path(pair?*prev:edge,edge,cfg);
    const bool miss=continuous && rotation==0 && !path.angle && depthMiss(old,s,*prev,edge);
    if(miss && !bodyHit){hit.clear=true;return false;}
    const auto blade=[&](float f,V3& a,V3& b){
        // The legacy no-sweep setting still checks the tip's chord and
        // the current edge. Give the plate exactly those same samples.
        if(tipOnly && f<1.f)a=b=mix(prev->tip,edge.tip,f);
        else path.sample(f,a,b);
    };
    const float relative=continuous?len(sub(old.center,s.center))+
        1.2f*sqrtf(rotation)*(len(s.radius)+s.spike):0.f;
    const auto shield=[&](float f,float margin,Contact& c){
        V3 a,b;blade(f,a,b);
        float k;
        const auto plate=continuous?poseAt(old,s,f):s;
        if(!contact(plate,a,b,margin,k))return false;
        if(tipOnly && f<1.f)k=1.f;
        c={f,k,mix(a,b,k)};
        // Use the actual side and orientation at the swept impact. At the
        // end of the tick even the hilt can be behind a moving plate.
        if(margin==0.f){
            const auto axis=plate.axis[0];
            const float depth=dot(sub(c.point,plate.center),axis);
            const float side=fabsf(depth)>.06f?depth:dot(sub(a,plate.center),axis);
            c.normal=mul(axis,side<0.f?-1.f:1.f);
        }
        return true;
    };
    // An item change only proves the final endpoint. Preserve a body
    // crossing earlier in the sample even if the new plate now overlaps.
    const bool struck=!miss && (continuous?first(shield,path.speed+relative,hit):shield(1.f,0.f,hit));
    hit.clear=continuous && !struck;
    const V3 platePoint=hit.point;
    if(struck){
        hit.normal=surfaceNormal(continuous?poseAt(old,s,hit.time):s,platePoint,hit.normal);
        hit.point=add(platePoint,origin);
    }
    const float motion=continuous?fmaxf(len(sub(previous.a,t.a)),len(sub(previous.b,t.b))):0;
    const bool observed=continuous && previous.bodyRadius==t.r && motion<100.f;
    // Reclassify only an otherwise blocked, tracked cut. Leave stationary,
    // assisted, limited and discontinuous samples under their prior rules.
    if(!bodyHit && !(struck && observed && motion>0.f && !tipOnly && t.stroke &&
       t.owner<0 && !t.shieldPending && !edge.limited && !prev->limited))return struck;
    if(!continuous && !struck)return false;
    const auto a0=sub(previous.a,origin),b0=sub(previous.b,origin),b1=sub(t.b,origin);
    const auto body=[&](float f,float margin,Contact& c){
        V3 a,b;blade(f,a,b);
        const auto u=continuous?mix(a0,{},f):V3{};
        const auto v=continuous?mix(b0,b1,f):b1;
        // A generous near-miss margin helps a body hit register. It is
        // not physical armor and cannot precede a struck shield.
        const float r=t.r+margin;
        float k,m;
        if(segSeg(a,b,u,v,k,m)>r*r)return false;
        c={f,k,mix(a,b,k)};return true;
    };
    Contact flesh{};
    if(!first(body,path.speed+motion,flesh))return struck;
    hit.bodyTime=flesh.time;
    if(!bodyHit){
        if(!(flesh.time>0.f && flesh.time+1.e-6f<hit.time))return true;
        hit.bodyFirst=true;
        hit.point=add(flesh.point,origin);
        hit.along=flesh.along;
        hit.normal={};
        return false;
    }
    bool firstPlate=struck && hit.time<flesh.time;
    if(struck && (!pair || fabsf(hit.time-flesh.time)<=1.e-6f)){
        // Both already overlap or entered together. Compare the segment
        // from the first cutting station to the plate, not to the tip.
        V3 a,b;blade(hit.time,a,b);
        const auto u=continuous?mix(a0,{},hit.time):V3{};
        const auto v=continuous?mix(b0,b1,hit.time):b1;
        float k,m;
        firstPlate=segSeg(a,platePoint,u,v,k,m)>t.r*t.r;
    }
    // A missing sample, equipment handoff or a changing body proxy does
    // not authorize an exception to normal enemy guard decisions.
    hit.bodyFirst=!firstPlate && observed;
    return firstPlate;
}
}
