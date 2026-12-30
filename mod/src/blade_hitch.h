#pragma once
#include "gotvr_shared.h"
#include "melee.h"
#include "attack.h"
#include "grip_relative.h"
#include "draw_visual.h"

// Contact geometry only, never a source of input events, timing, damage,
// pass ownership or assistance. The game thread supplies both fitted
// edges in one unchanged tracking space. No filtering of normal ticks.
namespace blade_hitch {
using melee::V3;
struct Frame {
    melee::Edge edge{};
    int64_t sample=0;
    uint32_t origin=0,epoch=0,center=0;
    float basis[16]{};                // identity controller composed in the game
    float units=100.f;                // world units / metre
    bool two=false;
    float steer=1.f;                  // existing two-hand steer gain
    V3 primary{0,0,-1};              // calibrated independent tip axis, grip space
    float gripCm=9.f,gripOff=.3f,tipCm=72.f;
    grip_relative::Calibration calibration{};
};
struct Sample {
    melee::Edge edge{};
    int64_t time=0;
    V3 hand{},station{},tip{};        // right/forward/up, head-relative cm
    float handSpeed=0,stationSpeed=0; // last observed interval, m/s
    float handTravel=0,stationTravel=0; // net in preceding <=150 ms, cm
    V3 headShift{};                  // LOCAL right/forward/up cm since first packet
};
struct Path {
    uint32_t count=0;
    Sample poses[GV_BLADE_HISTORY]{};
};

namespace detail {
inline bool finite(V3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline V3 point(const float* p){return {p[0],p[1],p[2]};}
inline V3 vec(atk::V3 v){return {v.x,v.y,v.z};}
inline V3 relative(const GvPose& p,const GvPose& head){return vec(atk::relativeGrip(p.p,head.p));}
inline V3 blend(V3 a,V3 b,float w){return add(a,mul(sub(b,a),w));}
inline V3 cross(V3 a,V3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline bool normalize(V3& v){
    const float d=len(v);
    if(!(d>.001f && std::isfinite(d)))return false;
    v=mul(v,1.f/d);return true;
}
inline bool unit(V3 v){return fabsf(dot(v,v)-1.f)<.02f;}
inline bool pose(const GvPose& p){
    float n=0;
    for(float q:p.q)n+=q*q;
    for(float x:p.p)if(!(fabsf(x)<10000.f))return false;
    return fabsf(n-1.f)<.02f;
}
inline bool same(const grip_relative::Trim& a,const grip_relative::Trim& b){
    return a.pitch==b.pitch && a.yaw==b.yaw && a.roll==b.roll &&
           a.back==b.back && a.up==b.up && a.side==b.side;
}
inline bool same(const Frame& a,const Frame& b){
    return a.origin==b.origin && a.epoch==b.epoch && a.center==b.center && a.two==b.two &&
           // The fitted trim includes the blade length measured in the
           // world this tick. Allow the same rounding tolerance as
           // the fitted edge, not a new grip, scale or reach setting.
           a.steer==b.steer && a.units==b.units && fabsf(a.gripCm-b.gripCm)*a.units*.01f<=.125f &&
           a.gripOff==b.gripOff &&
           a.tipCm==b.tipCm && len(sub(a.primary,b.primary))<.01f &&
           a.calibration.relative==b.calibration.relative && same(a.calibration.base,b.calibration.base) &&
           same(a.calibration.current,b.calibration.current);
}
struct Basis {
    V3 forward,left,up;
    explicit Basis(const Frame& f):forward(point(f.basis)),left(point(f.basis+4)),up(point(f.basis+8)){}
    bool valid()const{
        return unit(forward) && unit(left) && unit(up) &&
               fabsf(dot(forward,left))<.02f && len(sub(cross(forward,left),up))<.035f;
    }
    V3 world(V3 p)const{
        // LOCAL -> right/forward/up comes from atk. The game's rows are
        // forward/LEFT/up. Looking around must not change this mapping.
        return add(add(mul(left,-p.x),mul(forward,p.y)),mul(up,p.z));
    }
};
inline bool valid(const Frame& f){
    return f.sample>0 && (!f.edge.poseNs || f.edge.poseNs==f.sample) && !f.edge.limited &&
        finite(f.edge.guard) && finite(f.edge.tip) && std::isfinite(f.edge.rail) &&
        f.units>1 && f.units<=10000 && f.steer>=0 && f.steer<=1 &&
        f.gripOff>=0 && f.gripOff<=1 && f.gripCm>=0 && f.gripCm<=80 &&
        f.tipCm>=10 && f.tipCm<=160 && unit(f.primary);
}
inline bool valid(const GvBladeSample& x,const Frame& f){
    const auto required=GV_BLADE_VALID|GV_BLADE_RIGHT|(f.two?GV_BLADE_LEFT:0u);
    if((x.flags&required)!=required || (x.flags&~7u) || x.origin!=f.origin ||
       x.epoch!=f.epoch || x.center!=f.center || !pose(x.head) ||
       !(x.trigger>=0 && x.trigger<=1) || !(x.squeeze[1]>=f.gripOff && x.squeeze[1]<=1))return false;
    if(f.two && !(x.squeeze[0]>=.35f && x.squeeze[0]<=1))return false;
    for(int i=f.two?0:1;i<2;++i)
        if(!pose(x.grip[i]) || !(len(relative(x.grip[i],x.head))<=220.f))return false;
    return true;
}
// Both hands have to come from this sample. Use the same trims and soft
// steering curve as the real katana, without updating any live filter.
inline GvPose trim(GvPose p,const Frame& f,int side){
    if(!f.calibration.relative)return p;
    GvHand h{};h.grip=p;
    grip_relative::adjust(h,side,f.calibration.base,f.calibration.current);
    return h.grip;
}
struct Physical { V3 wrist,axis; };
inline bool measure(const GvBladeSample& x,const Frame& f,float stationCm,Physical& p,Sample& s){
    const auto grip=trim(x.grip[1],f,1);
    if(!pose(grip))return false;
    p.wrist=relative(grip,x.head);
    const float base[]={f.primary.x,f.primary.y,f.primary.z};
    float axis[3];
    grip_relative::rotate({grip.q[0],grip.q[1],grip.q[2],grip.q[3]},base,axis);
    p.axis={axis[0],-axis[2],axis[1]};
    if(!normalize(p.axis))return false;
    if(f.two){
        const auto left=trim(x.grip[0],f,0);
        V3 line=sub(p.wrist,relative(left,x.head));
        const float sep=len(line);
        if(!(sep>=4.f && sep<=90.f) || !normalize(line))return false;
        const float cosine=fmaxf(-1.f,fminf(1.f,dot(line,p.axis)));
        const float angle=acosf(cosine),soft=.96f,span=1.57f-soft;
        const float turn=angle<=soft?angle:soft+span*(1.f-expf(-(angle-soft)/span));
        const float k=f.steer*fminf(1.f,(sep-4.f)*.5f)*
            (f.edge.source==melee::Edge::Fitted?draw_visual::supportGain(cosine):1.f);
        if(cosine<.999999f && turn*k>.0001f){
            auto tangent=sub(line,mul(p.axis,cosine));
            if(!normalize(tangent))return false;
            p.axis=add(mul(p.axis,cosf(turn*k)),mul(tangent,sinf(turn*k)));
        }
    }
    s.time=x.time;
    s.hand=relative(x.grip[1],x.head);
    s.tip=vec(atk::relativeTip(x.grip[1].p,x.grip[1].q,x.head.p,f.tipCm));
    s.station=add(p.wrist,mul(p.axis,stationCm));
    return finite(s.tip) && finite(s.station);
}
inline bool step(const GvBladeSample& a,const GvBladeSample& b,bool two,float dt){
    // XR may report the opposite quaternion sign for the same grip.
    const auto validTurn=[&](const GvPose& x,const GvPose& y,float limit){
        float p=0,m=0,n=0;
        for(int k=0;k<4;k++){p+=x.q[k]*y.q[k];m+=x.q[k]*x.q[k];n+=y.q[k]*y.q[k];}
        return fabsf(p)>=sqrtf(m*n)*cosf(.5f*fminf(1.82f,.085f+limit*dt));
    };
    if(len(sub(point(b.head.p),point(a.head.p)))>.04f+4.5f*dt || !validTurn(a.head,b.head,16.f))return false;
    for(int i=two?0:1;i<2;++i){
        const auto& x=a.grip[i]; const auto& y=b.grip[i];
        if(len(sub(point(x.p),point(y.p)))>.055f+9.f*dt || !validTurn(x,y,32.f))return false;
    }
    return true;
}
} // detail

inline bool reconstruct(const GvBladePath& history,const Frame& from,const Frame& to,Path& out){
    using namespace detail;
    out.count=0;
    if(history.count<3 || history.count>GV_BLADE_HISTORY || !valid(from) || !valid(to) || !same(from,to))return false;
    const auto span=to.sample-from.sample;
    if(span<100000000 || span>225000000)return false;
    const Basis first(from),last(to);
    if(!first.valid() || !last.valid() || dot(first.forward,last.forward)<.94f ||
       dot(first.up,last.up)<.94f || dot(first.left,last.left)<.94f)return false;
    V3 axis0=sub(from.edge.tip,from.edge.guard),axis1=sub(to.edge.tip,to.edge.guard);
    const float scale=from.units*.01f, length=len(axis0);
    if(!(length>=15.f*scale && length<=160.f*scale && fabsf(length-len(axis1))<=.125f &&
         fabsf(from.edge.rail-to.edge.rail)<=.125f) || !normalize(axis0) || !normalize(axis1))return false;
    const auto at=[&](uint32_t i)->const GvBladeSample& {
        return history.poses[(history.sequence-history.count+i)%GV_BLADE_HISTORY];
    };
    // No nearest packet, extrapolation, sparse endpoint bridge, or tail
    // newer than this tick. Either boundary missing means normal miss.
    uint32_t begin=history.count,end=history.count;
    for(uint32_t i=0;i<history.count;++i){
        if(at(i).time==from.sample)begin=i;
        if(at(i).time==to.sample)end=i;
    }
    if(end>=history.count || begin+2u>end)return false;
    Physical motion[GV_BLADE_HISTORY];
    const float station=from.gripCm+.7f*length/scale;
    const uint32_t count=end-begin+1u;
    uint32_t tail=0;
    for(uint32_t i=0;i<count;++i){
        auto& cur=out.poses[i];cur={};
        const auto& x=at(begin+i);
        if(x.time<from.sample || x.time>to.sample || x.flags!=at(begin).flags ||
           !valid(x,from) || !measure(x,from,station,motion[i],cur))return false;
        cur.headShift=relative(x.head,at(begin).head);
        if(!i)continue;
        const auto& prev=out.poses[i-1];
        const auto ns=x.time-prev.time;
        if(ns<1000000 || ns>60000000)return false;
        const float dt=float(ns)*1.e-9f;
        if(!step(at(begin+i-1),x,from.two,dt) ||
           dot(motion[i].axis,motion[i-1].axis)<cosf(fminf(1.82f,.115f+32.f*dt)))return false;
        const float hand=len(sub(cur.hand,prev.hand)),along=len(sub(cur.station,prev.station));
        if(hand>5.5f+900.f*dt || along>9.f+2800.f*dt ||
           len(sub(cur.tip,prev.tip))>10.f+3500.f*dt)return false;
        cur.handSpeed=hand*.01f/dt;cur.stationSpeed=along*.01f/dt;
        while(tail<i && cur.time-out.poses[tail].time>150000000)++tail;
        cur.handTravel=len(sub(cur.hand,out.poses[tail].hand));
        cur.stationTravel=len(sub(cur.station,out.poses[tail].station));
    }
    // Measure root motion separately. It can transport a physical cut,
    // never increase the hand or station travel/speed reported above.
    const auto anchor=[&](const Frame& f,const Basis& b,const Physical& p,V3 axis){
        return sub(f.edge.guard,mul(add(b.world(p.wrist),mul(axis,f.gripCm)),scale));
    };
    const auto origin0=anchor(from,first,motion[0],axis0);
    const auto origin1=anchor(to,last,motion[count-1],axis1);
    if(len(sub(origin1,origin0))>from.units*(.12f+6.f*float(span)*1.e-9f))return false;
    auto raw0=first.world(motion[0].axis),raw1=last.world(motion[count-1].axis);
    if(!normalize(raw0) || !normalize(raw1) || dot(raw0,axis0)<.85f || dot(raw1,axis1)<.85f)return false;
    // Only the rig's measured fit residual and anchor change between
    // observations. Apply the endpoint residual as a minimal turn, keeping
    // the entire controller-measured arc, including an out-and-back path.
    const auto residual=[](V3 raw,V3 fitted,V3 v){
        const auto k=cross(raw,fitted),q=cross(k,v);
        return add(add(v,q),mul(cross(k,q),1.f/(1.f+dot(raw,fitted))));
    };
    for(uint32_t i=0;i<count;++i){
        auto& cur=out.poses[i];
        if(!i)cur.edge=from.edge;
        else if(i+1==count)cur.edge=to.edge;
        else {
            const float w=float(cur.time-from.sample)/float(span);
            const auto& p=motion[i];
            auto f=blend(first.forward,last.forward,w),u=blend(first.up,last.up,w);
            auto l=cross(u,f);
            if(!normalize(f) || !normalize(l))return false;
            u=cross(f,l);
            const auto world=[&](V3 v){return add(add(mul(l,-v.x),mul(f,v.y)),mul(u,v.z));};
            const auto raw=world(p.axis);
            auto axis=blend(residual(raw0,axis0,raw),residual(raw1,axis1,raw),w);
            if(!normalize(axis))return false;
            const auto wrist=add(blend(origin0,origin1,w),mul(world(p.wrist),scale));
            cur.edge=from.edge;
            cur.edge.guard=add(wrist,mul(axis,from.gripCm*scale));
            cur.edge.tip=add(cur.edge.guard,mul(axis,length));
            if(!finite(cur.edge.guard) || !finite(cur.edge.tip))return false;
        }
        cur.edge.poseNs=cur.time;
    }
    out.count=count;
    return true;
}

// A duck, lean or recoil can produce an apparent sweep in head-relative
// coordinates while both physical controllers remain in place. Corroborate
// both the current approach and the cut in LOCAL. Check the same point on
// both paths, so a wrist rotation works even with a fixed hilt.
inline bool localMotion(const Sample& first,const Sample& prev,const Sample& cur,const melee::Cfg& cfg){
    if(first.time<=0 || prev.time<first.time || cur.time<=prev.time ||
       cur.time-prev.time>60000000 || cur.time-first.time>225000000 ||
       !(cfg.minSpeed>0 && cfg.minTravelCm>0) || !detail::finite(first.headShift) ||
       !detail::finite(prev.headShift) || !detail::finite(cur.headShift))return false;
    const float dt=float(cur.time-prev.time)*1.e-9f;
    const auto backed=[](V3 relative,V3 head,float minimum){
        const V3 local=add(relative,head);
        const float r=len(relative),l=len(local);
        // The full speed/travel threshold remains on the normal contact
        // path. A partial independent witness permits stepping with a cut.
        return r>=minimum && l>=minimum && dot(relative,local)>.25f*r*l;
    };
    const auto point=[&](V3 a,V3 b,V3 c){
        return backed(sub(c,b),sub(cur.headShift,prev.headShift),cfg.minSpeed*50.f*dt) &&
               backed(sub(c,a),sub(cur.headShift,first.headShift),cfg.minTravelCm*.5f);
    };
    return point(first.station,prev.station,cur.station) || point(first.tip,prev.tip,cur.tip);
}
} // blade_hitch
