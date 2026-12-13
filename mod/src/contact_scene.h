#pragma once
#include "contact_mesh.h"
#include "contact_round_snapshot.h"
#include "contact_shape_snapshot.h"
#include "contact_motion.h"
#include <memory>
#include <cstring>

// Owned immutable collision geometry. Native memory is read only by preparation,
// never by the IK query. The engine adapter supplies verified lifetime, owner
// classification, coverage, timestamp and continuity; none are guessed here.
namespace contact_scene {
using namespace contact_geometry;
using Triangle=contact_solid_mesh::Triangle;
enum class Form { Mesh,Ellipsoid,Capsule };
// Recovery casts from a point inside a solid cost up to 42 tree walks. The
// same start is used by many panel / digit casts and by the IK retries. Cache
// only the exact solid-origin classification during one pose. Retaining the
// immutable snapshot prevents address reuse after a late world replacement.
struct OriginMemo {
    using Tree=contact_shape_snapshot::Snapshot;
    struct Entry {std::shared_ptr<Tree> tree;V from{};Status state{};Touch hit{};};
    inline static thread_local OriginMemo *current=nullptr;
    OriginMemo *previous=current;
    Entry slots[128];
    OriginMemo(){current=this;}
    ~OriginMemo(){current=previous;}
    OriginMemo(const OriginMemo&)=delete;
    Entry &lookup(const Tree *tree,V at) {
        const auto bits=[](float x){uint32_t word;std::memcpy(&word,&x,sizeof word);return word;};
        const auto key=bits(at.x)*73856093u^bits(at.y)*19349663u^bits(at.z)*83492791u;
        return slots[((key>>15)^key^(uintptr_t(tree)>>5))&127u];
    }
};
struct Surface {
    uint64_t id=0;Kind kind=Kind::World;Form form=Form::Mesh;
    contact_material::Kind sound=contact_material::Kind::None;
    unsigned attachedHandMask=0; // bit of the hand that owns this arm
    unsigned parts=3; // bit0 hands, bit1 weapons; own arms must not stop their own hands
    contact_mesh::Mesh mesh;contact_ellipsoid::Ellipsoid ellipsoid;
    std::shared_ptr<contact_shape_snapshot::Snapshot> solidTree;
    uintptr_t roundOwner=0,roundShape=0;int roundRow=-1;
    uintptr_t sceneryOwner()const{return solidTree?solidTree->owner:roundOwner;}
    uintptr_t sceneryShape()const{return solidTree?solidTree->shape:roundShape;}
    int sceneryRow()const{return solidTree?solidTree->sceneryRow:roundRow;}
    bool traceSolid=false,wholeSolidMesh=false;contact_mesh::Bounds traceBounds{};
    std::vector<uint16_t> facePlanes;
    contact_material::Kind soundAt(const Touch &hit)const{
        const unsigned plane=hit.triangleIndex<facePlanes.size()?facePlanes[hit.triangleIndex]:hit.sourcePlane;
        if(solidTree&&plane<solidTree->planeMaterials.size()&&plane<solidTree->planes.size()&&
           std::fabs(dot(solidTree->planes[plane].normal,hit.normal))>=.9999f)
            return contact_material::fromNative(solidTree->planeMaterials[plane],false);
        // A rounded corner can contact two different materials. The collision
        // normal then identifies neither authored face; retain the generic sound.
        return sound;
    }
    V a{},b{};float radius=0;
    // Motion is relative to the fixed scene origin, not camera-relative. The
    // engine adapter must invalidate continuity on a teleport or owner change.
    V velocity{},angularVelocity{},motionCenter{};
    bool moving=false;
    bool bodyHistory=false;uint64_t bodyPreviousTime=0,bodyTime=0;
    V bodyPreviousA{},bodyPreviousB{};float bodyPreviousRadius=0;
    Status solidOrigin(const Sweep &s,Touch &hit)const{
            contact_bsp::Result inside;
            if(contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,solidTree.get(),solidTree->root,
               s.from,s.from,0,inside)!=contact_bsp::ResultCode::Ok)return Status::Invalid;
            if(inside.startsInside){
                // Recover a nearby exterior face only from a certified outside-to-inside crossing.
                // A partition face between two filled leaves cannot qualify.
                float best=.65f;
                bool found=false;
                for(unsigned axis=0;axis<3;++axis)for(float sign:{-1.f,1.f}){
                    for(float reach=.01f;reach<=.641f && reach<=2*best;reach*=2.f){
                        V probe=s.from;probe[axis]+=sign*reach;
                        contact_bsp::Result entry;
                        if(contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,solidTree.get(),solidTree->root,
                            probe,s.from,0,entry)!=contact_bsp::ResultCode::Ok)break;
                        if(entry.startsInside)continue;
                        if(entry.touching && unit(entry.touch.normal)){
                            const float distance=length(sub(entry.touch.point,s.from));
                            if(distance<best){
                                const V outside=add(entry.touch.point,mul(entry.touch.normal,.001f));
                                contact_bsp::Result verify;
                                if(contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,solidTree.get(),solidTree->root,
                                    outside,outside,0,verify)==contact_bsp::ResultCode::Ok&&!verify.startsInside){
                                    best=distance;hit={0,entry.touch.point,entry.touch.normal,~0u,entry.touch.sourcePlane};found=true;
                                }
                            }
                        }
                        break;
                    }
                }
                return found?Status::Hit:Status::Invalid;
            }
            return Status::Miss;
    }
    Status sweep(const Sweep &s,Touch &hit)const{
        if(solidTree){
            float entry=0;
            if(traceSolid ? !contact_mesh::intersects(traceBounds,s.from,s.to,s.radius,1,entry) :
                            !mesh.intersectsPath(s.from,s.to,s.radius))return Status::Miss;
            if(auto *memo=OriginMemo::current){
                auto &slot=memo->lookup(solidTree.get(),s.from);
                if(slot.tree!=solidTree || slot.from.x!=s.from.x || slot.from.y!=s.from.y || slot.from.z!=s.from.z){
                    slot.tree=solidTree;slot.from=s.from;slot.state=solidOrigin(s,slot.hit);
                }
                if(slot.state==Status::Hit)hit=slot.hit;
                if(slot.state!=Status::Miss)return slot.state;
            }else{
                const auto state=solidOrigin(s,hit);
                if(state!=Status::Miss)return state;
            }
            if(traceSolid)return contact_bsp::surfaceSweep(contact_shape_snapshot::Snapshot::readPlane,
                solidTree.get(),solidTree->root,s.from,s.to,s.radius,hit);
            // A solid mesh contains internal BSP partition faces. They are valid
            // for outside first entry, not for choosing a depenetration direction.
        }
        if(form==Form::Mesh)return mesh.sweep(s.from,s.to,s.radius,hit);
        if(form==Form::Ellipsoid)return ellipsoid.sweep(s.from,s.to,s.radius,hit);
        V from=s.from,endA=a,endB=b;
        float collisionRadius=radius;
        if(bodyHistory&&s.fromTime&&s.fromTime!=s.toTime){
            if(!bodyPreviousTime||bodyTime<=bodyPreviousTime||s.fromTime<bodyPreviousTime||
               s.toTime>bodyTime||s.fromTime>s.toTime)return Status::Invalid;
            // IK changes shoulder spacing and torso length. These are articulated
            // proxies, so their swept collision remains meaningful on a gait frame
            // even when the strict rigid-velocity test mutes haptics.
            collisionRadius=std::max(radius,bodyPreviousRadius);
            const float broadRadius=s.radius+collisionRadius+.00001f;
            for(unsigned axis=0;axis<3;++axis){
                const float lo=std::min({a[axis],b[axis],bodyPreviousA[axis],bodyPreviousB[axis]});
                const float hi=std::max({a[axis],b[axis],bodyPreviousA[axis],bodyPreviousB[axis]});
                if(std::max(s.from[axis],s.to[axis])<lo-broadRadius||
                   std::min(s.from[axis],s.to[axis])>hi+broadRadius)return Status::Miss;
            }
            V startA=bodyPreviousA,startB=bodyPreviousB;
            if(s.fromTime!=bodyPreviousTime||s.toTime!=bodyTime){
                // Subdivide the owner's measured joint motion at the same
                // instants as the rotating blade. Applying the whole actor
                // displacement to every slice makes a walking torso sweep
                // through a sword travelling alongside it.
                const double span=double(bodyTime-bodyPreviousTime);
                const float t0=float(double(s.fromTime-bodyPreviousTime)/span),t1=float(double(s.toTime-bodyPreviousTime)/span);
                const V da=sub(a,bodyPreviousA),db=sub(b,bodyPreviousB);
                startA=add(bodyPreviousA,mul(da,t0));startB=add(bodyPreviousB,mul(db,t0));
                endA=add(bodyPreviousA,mul(da,t1));endB=add(bodyPreviousB,mul(db,t1));
            }
            const V da=sub(endA,startA),db=sub(endB,startB);
            if(da.x==db.x&&da.y==db.y&&da.z==db.z)from=add(from,da);
            else return contact_motion::articulatedCapsule(from,s.to,s.radius,startA,startB,endA,endB,collisionRadius,hit);
        }
        return capsule(from,s.to,s.radius,endA,endB,collisionRadius,hit);
    }
    // Prove that a rounded blade panel which was touching this native solid
    // stays in empty space as it leaves. A second face, including another
    // lobe of the same collider, must independently exclude the whole sweep.
    bool clearsDepartingSolid(const Sweep &s,float tolerance)const{
        if(!solidTree||moving||bodyHistory||kind!=Kind::World||!s.patch||!s.oldPatch||
           !std::isfinite(tolerance)||tolerance<=0)return false;
        const auto &old=*s.oldPatch,&next=*s.patch;
        if(!(old.skin>0)||std::fabs(old.skin-next.skin)>.000001f||
           !finite(s.from)||!finite(s.to)||!finite(old.along)||!finite(old.across)||
           !finite(next.along)||!finite(next.across))return false;
        tolerance=std::min({tolerance,.0005f,.5f*old.skin});
        const auto outside=[&](double before,double after,double smallestAdvance){
            if(before>.00002&&after>.00002)return true;
            return before>=-tolerance&&after>tolerance&&after>before+.00001&&smallestAdvance>=-.000002;
        };
        int stack[64]={solidTree->root};
        unsigned count=1,visits=0;
        while(count){
            contact_bsp::Node node;contact_bsp::Plane plane;
            if(++visits>128||!contact_shape_snapshot::Snapshot::readPlane(solidTree.get(),stack[--count],node,plane)||
               !unit(plane.normal)||!std::isfinite(plane.distance))return false;
            const auto n=plane.normal;
            const double a=preciseDot(n,s.from)-plane.distance,b=preciseDot(n,s.to)-plane.distance;
            const double u=preciseDot(n,old.along),v=preciseDot(n,old.across);
            const double w=preciseDot(n,next.along),z=preciseDot(n,next.across);
            const double oldSupport=std::fabs(u)+std::fabs(v)+old.skin;
            const double nextSupport=std::fabs(w)+std::fabs(z)+next.skin;
            // Worst outward motion across the four corresponding material corners.
            const double rotation=std::fabs(w-u)+std::fabs(z-v)+std::fabs(next.skin-old.skin);
            if(!outside(a-oldSupport,b-nextSupport,b-a-rotation)){
                // A missing negative child is solid. A missing positive child is empty.
                if(node.negative<0||count==64)return false;
                stack[count++]=node.negative;
            }
            if(node.positive>=0&&!outside(-a-oldSupport,-b-nextSupport,a-b-rotation)){
                if(count==64)return false;
                stack[count++]=node.positive;
            }
        }
        return true;
    }
    // The BSP can contain bends and adjacent rooms. Its support plane is
    // usable only when no other split intersects the entire swept footprint.
    bool singleBoundary(const Sweep &s,const Touch &hit)const{
        if(!solidTree||!s.patch||!s.oldPatch)return false;
        int stack[64]={solidTree->root};unsigned count=1,visited=0;bool crossed=false;
        while(count){
            const int index=stack[--count];if(index<0)continue;
            contact_bsp::Node node;contact_bsp::Plane plane;
            if(++visited>128||!contact_shape_snapshot::Snapshot::readPlane(solidTree.get(),index,node,plane)||
               !unit(plane.normal)||!std::isfinite(plane.distance))return false;
            const auto support=[&](const Point &p){
                return std::fabs(dot(p.along,plane.normal))+std::fabs(dot(p.across,plane.normal))+p.skin+.00003f;
            };
            const double a=preciseDot(plane.normal,s.from)-plane.distance,b=preciseDot(plane.normal,s.to)-plane.distance;
            const float r0=support(*s.oldPatch),r1=support(*s.patch);
            if(a>r0 && b>r1)stack[count++]=node.positive;
            else if(a< -r0 && b< -r1)stack[count++]=node.negative;
            else {
                if(count+2>64||std::fabs(dot(plane.normal,hit.normal))<.999999f||
                   std::fabs(preciseDot(plane.normal,hit.point)-plane.distance)>.00004)return false;
                crossed=true;stack[count++]=node.negative;stack[count++]=node.positive;
            }
        }
        return crossed;
    }
    bool bendsNear(V localPoint,V normalAtContact,float reach)const{
        if(kind!=Kind::World||moving||bodyHistory)return false;
        if(form!=Form::Mesh)return true;
        if(!solidTree)return mesh.bendsNear(localPoint,normalAtContact,reach);
        Point footprint{};footprint.skin=reach;
        Sweep neighbourhood{localPoint,localPoint,reach,Part::Weapon,0,0,&footprint,&footprint};
        Touch face{0,localPoint,normalAtContact};
        return !singleBoundary(neighbourhood,face);
    }
    V pointVelocity(V point)const{return add(velocity,cross(angularVelocity,sub(point,motionCenter)));}
};
// A worker publication records where its geometry or motion evidence differs
// from the immediately preceding publication. Pose callbacks only test boxes.
struct WorldChanges {
    bool certifiable=true;
    std::vector<contact_mesh::Bounds> regions;
    void include(contact_mesh::Bounds bounds){
        if(!finite(bounds.minimum)||!finite(bounds.maximum)){certifiable=false;return;}
        if(!regions.empty()){
            auto &last=regions.back();
            const bool contained=last.minimum.x<=bounds.minimum.x&&last.minimum.y<=bounds.minimum.y&&last.minimum.z<=bounds.minimum.z&&
                                 last.maximum.x>=bounds.maximum.x&&last.maximum.y>=bounds.maximum.y&&last.maximum.z>=bounds.maximum.z;
            if(contained)return;
            if(regions.size()==128){last=contact_mesh::merge(last,bounds);return;}
        }
        regions.push_back(bounds);
    }
    bool misses(V minimum,V maximum)const{
        for(const auto &b:regions){
            if(maximum.x>=b.minimum.x&&minimum.x<=b.maximum.x&&maximum.y>=b.minimum.y&&minimum.y<=b.maximum.y&&
               maximum.z>=b.minimum.z&&minimum.z<=b.maximum.z)return false;
        }
        return true;
    }
};
struct Scene {
    uint64_t epoch=0,time=0,previousWorldSample=0;bool complete=false;
    V origin{},minimum{},maximum{}; // metres, origin is global; bounds are local
    std::vector<std::shared_ptr<const Surface>> surfaces;
    std::vector<contact_mesh::Bounds> unavailable; // bounded native shapes that could not be prepared
    // Optional per-acquisition motion, aligned with surfaces. This stays outside
    // immutable meshes so a cached BVH never retains last frame's velocity.
    std::vector<contact_motion::Sample> motion;
    std::shared_ptr<const WorldChanges> changes;
    // A local pose can continue existing contact with an observed fixed surface
    // during a worker gap. The prefix is restricted by hand, part and original
    // coverage. It never qualifies as a complete physics publication.
    bool playerOnly=false;
    std::shared_ptr<const Scene> retainedFrom;
    std::vector<unsigned char> retainedMasks;
    bool queryReady()const{return complete!=playerOnly;}
    bool contains(const Sweep &s)const{
        if(!finite(origin)||!finite(minimum)||!finite(maximum)||
           minimum.x>maximum.x||minimum.y>maximum.y||minimum.z>maximum.z||
           !finite(s.from)||!finite(s.to)||!std::isfinite(s.radius)||s.radius<=0||s.radius>.25f||
           (s.part!=Part::Hand&&s.part!=Part::Weapon))return false;
        const V p[]={sub(s.from,origin),sub(s.to,origin)};
        for(auto v:p)if(v.x-s.radius<minimum.x||v.y-s.radius<minimum.y||v.z-s.radius<minimum.z||
                       v.x+s.radius>maximum.x||v.y+s.radius>maximum.y||v.z+s.radius>maximum.z)return false;
        return true;
    }
};
struct HandShape;
struct HandObstacle {
    V a{},b{},previousA{},previousB{};
    float radius=0;
    bool continuous=false;
    uint64_t previousTime=0;
    uint64_t id=0;
    V halfWidth{},previousWidth{};
    bool sheathHardware=false;
    const HandShape *palm=nullptr,*priorPalm=nullptr;
    uint64_t sampleTime=0; // a subdivided grip path can end before the outer solve
};
// The pose job records the local volume it actually tested. A later complete
// snapshot can certify that work only when it covers every swept sphere.
struct SweptBounds {
    bool used=false,observedSurfacesOnly=false;
    V minimum{},maximum{};
    void include(const Sweep &local){
        const V lo{std::min(local.from.x,local.to.x)-local.radius,std::min(local.from.y,local.to.y)-local.radius,
                   std::min(local.from.z,local.to.z)-local.radius};
        const V hi{std::max(local.from.x,local.to.x)+local.radius,std::max(local.from.y,local.to.y)+local.radius,
                   std::max(local.from.z,local.to.z)+local.radius};
        if(!used){minimum=lo;maximum=hi;used=true;return;}
        for(unsigned a=0;a<3;++a){
            minimum[a]=std::min(minimum[a],lo[a]);maximum[a]=std::max(maximum[a],hi[a]);
        }
    }
    bool coveredBy(const Scene &s)const{
        const bool inside=used&&minimum.x>=s.minimum.x&&minimum.y>=s.minimum.y&&minimum.z>=s.minimum.z&&
                          maximum.x<=s.maximum.x&&maximum.y<=s.maximum.y&&maximum.z<=s.maximum.z;
        if(!inside)return false;
        // A visual solve has already checked all the measured surfaces along its
        // path. The exchange also compares their identities and measured motion.
        if(observedSurfacesOnly)return true;
        // A refreshed scene may have a bounded shape with no usable geometry.
        // Contact is still provable if every swept radius stayed outside it.
        for(const auto &box:s.unavailable){
            if(maximum.x<box.minimum.x||minimum.x>box.maximum.x||
               maximum.y<box.minimum.y||minimum.y>box.maximum.y||
               maximum.z<box.minimum.z||minimum.z>box.maximum.z)continue;
            return false;
        }
        return true;
    }
};
// Relative to the tracked palm. The bind envelope is useful for broad
// coverage, but the gaps around posed fingers are not solid grip hardware.
struct HandShape {
    struct Pad { V offset{};float radius=0;int parent=-1; };
    // Two palm pads and every joint and extrapolated tip of up to six digits.
    static constexpr unsigned capacity=38;
    Pad pads[capacity]{};unsigned count=0;float bound=0;
    V palmAxis{},palmAcross{};
    bool materialBasis(V &axis,V &across)const{
        if(length(palmAxis)>.001f&&length(palmAcross)>.001f){axis=palmAxis;across=palmAcross;return true;}
        if(count<2)return false;
        axis=sub(pads[1].offset,pads[0].offset);
        V n;if(!normal(axis,n))return false;
        float span=0;across={};
        for(unsigned i=2;i<count;++i){
            if(pads[i].parent!=1)continue;
            // A knuckle seated on the palm remains fixed when its finger curls.
            // A fingertip on another part of the hand cannot rotate this contact.
            const V delta=sub(pads[i].offset,pads[0].offset);
            const V radial=sub(delta,mul(n,dot(delta,n)));
            const float radius=dot(radial,radial);
            if(radius>span){span=radius;across=radial;}
        }
        return true;
    }
    void addPad(V offset,float radius,int parent=-1){
        if(count<capacity){
            pads[count++]={offset,radius,parent};
            bound=std::max(bound,length(offset)+radius);
        }
    }
    static constexpr float coverError=.0006f;
    template<class F> bool traceLinks(const HandShape &old,F sample)const{
        for(unsigned i=0;i<count;++i){
            const auto &p=pads[i],&was=old.pads[i];
            if(p.parent<0||unsigned(p.parent)>=i||p.parent!=was.parent)continue;
            const auto &base=pads[p.parent],&priorBase=old.pads[p.parent];
            const V nowAxis=sub(p.offset,base.offset),oldAxis=sub(was.offset,priorBase.offset);
            const float span=std::max(length(nowAxis),length(oldAxis));
            const float skin=std::min(base.radius,p.radius);
            if(span<.0001f||!(skin>0))continue;
            // Midpoint spheres cover the entire moving bone, to <= 0.6 mm
            // outward error even on a narrow post between two finger joints.
            const float halfSpacing=std::sqrt(coverError*(2*skin+coverError));
            const unsigned parts=std::max(1u,unsigned(std::ceil(span/(2*halfSpacing))));
            const float r=std::hypot(skin,span/(2*parts));
            for(unsigned j=0;j<parts;++j){
                const float u=(j+.5f)/parts;
                if(!sample(add(priorBase.offset,mul(oldAxis,u)),add(base.offset,mul(nowAxis,u)),r))return false;
            }
        }
        return true;
    }
};
// Sweep the displayed bones of both hands in the opposite palm's moving
// frame. Their enclosing spheres are broad-phase bounds only. An open hand
// can cross the empty space beside a finger without touching that finger.
struct MovingLink {
    V a,b,da,db,lo,hi;
    float radius;
    void set(V a0,V b0,V a1,V b1,float r){
        a=a0;b=b0;da=sub(a1,a0);db=sub(b1,b0);radius=r;
        for(unsigned z=0;z<3;++z){
            lo[z]=std::min({a0[z],b0[z],a1[z],b1[z]})-r;
            hi[z]=std::max({a0[z],b0[z],a1[z],b1[z]})+r;
        }
    }
    bool overlaps(const MovingLink &o)const{
        return lo.x<=o.hi.x&&hi.x>=o.lo.x&&lo.y<=o.hi.y&&hi.y>=o.lo.y&&lo.z<=o.hi.z&&hi.z>=o.lo.z;
    }
};
inline V sampledPosition(V a,V b,float t){return add(a,mul(sub(b,a),t));}
struct ObstacleInterval {
    float start=1,finish=1;
    bool sampled=false;
    ObstacleInterval(const HandObstacle &item,const Sweep &s,uint64_t time){
        if(!item.continuous||time<=item.previousTime||time-item.previousTime>100000000ull||
           s.fromTime<item.previousTime||s.toTime>time||s.fromTime>s.toTime)return;
        const double span=double(time-item.previousTime);
        start=float(double(s.fromTime-item.previousTime)/span);
        finish=float(double(s.toTime-item.previousTime)/span);sampled=true;
    }
};
inline unsigned handLinks(const HandShape *now,const HandShape *old,V from,V to,float fallback,MovingLink *links,
                          float start=0,float finish=1){
    if(!now||!now->count){
        links[0].set(from,from,to,to,fallback);
        return 1;
    }
    if(!old||old->count!=now->count)old=now;
    unsigned count=0;
    for(unsigned i=0;i<now->count;++i){
        const auto &pad=now->pads[i];
        const auto &prior=old->pads[i];
        const V a=add(from,sampledPosition(prior.offset,pad.offset,start)),b=add(to,sampledPosition(prior.offset,pad.offset,finish));
        if(pad.parent>=0&&unsigned(pad.parent)<i&&prior.parent==pad.parent){
            const auto &base=now->pads[pad.parent];
            const auto baseBefore=old->pads[pad.parent].offset;
            links[count++].set(a,add(from,sampledPosition(baseBefore,base.offset,start)),
                               b,add(to,sampledPosition(baseBefore,base.offset,finish)),std::min(pad.radius,base.radius));
            if(pad.radius<=base.radius)continue; // the link already includes this pad
        }
        links[count++].set(a,a,b,b,pad.radius);
    }
    return count;
}
// Return the closest material points on two finite segments. Either segment
// may collapse to a joint. A parallel pair uses the nearest end interval.
inline V closestLinks(V a,V b,V c,V d,float &u,float &v){
    const V ab=sub(b,a),cd=sub(d,c),r=sub(a,c);
    const float aa=dot(ab,ab),cc=dot(cd,cd),ac=dot(ab,cd),ar=dot(ab,r),cr=dot(cd,r);
    u=v=0;
    if(cc<=1e-12f){
        if(aa>1e-12f)u=std::clamp(-ar/aa,0.f,1.f);
    }else{
        const float det=aa*cc-ac*ac;
        if(det>1e-7f*aa*cc)u=std::clamp((ac*cr-ar*cc)/det,0.f,1.f);
        v=std::clamp((ac*u+cr)/cc,0.f,1.f);
        if(aa>1e-12f&&(v==0||v==1))u=std::clamp((ac*v-ar)/aa,0.f,1.f);
    }
    return sub(add(r,mul(ab,u)),mul(cd,v));
}
inline void sweepHands(const HandObstacle &other,const Sweep &s,const HandShape *hand,
                       const HandShape *old,uint64_t time,Hit &best){
    const bool timed=other.continuous&&time>other.previousTime&&time-other.previousTime<=100000000ull;
    const ObstacleInterval interval(other,s,time);
    const auto *prior=interval.sampled?other.priorPalm:other.palm;
    const V otherStart=interval.sampled?sampledPosition(other.previousA,other.a,interval.start):other.a;
    const V otherEnd=interval.sampled?sampledPosition(other.previousA,other.a,interval.finish):other.a;
    const V from=sub(s.from,otherStart),to=sub(s.to,otherEnd);
    const float bound=std::max({s.radius,hand?hand->bound:0,old?old->bound:0})+
                      std::max({other.radius,other.palm->bound,prior?prior->bound:0});
    const V closest=closestSegment({},from,to);
    if(dot(closest,closest)>bound*bound)return;
    MovingLink mine[HandShape::capacity*2],theirs[HandShape::capacity*2];
    const unsigned n=handLinks(hand,old,from,to,s.radius,mine);
    const unsigned m=handLinks(other.palm,prior,{},{},other.radius,theirs,interval.start,interval.finish);
    const V travel=sub(to,from);
    for(unsigned i=0;i<n;++i)for(unsigned j=0;j<m;++j){
        const auto &p=mine[i],&q=theirs[j];
        if(!p.overlaps(q))continue;
        const float radii=p.radius+q.radius;
        float at=0;
        for(unsigned k=0;k<16&&at<=best.fraction;++k){
            float u,v;
            const V separation=closestLinks(add(p.a,mul(p.da,at)),add(p.b,mul(p.db,at)),
                                            add(q.a,mul(q.da,at)),add(q.b,mul(q.db,at)),u,v);
            const float distance=length(separation);
            V axis{};
            if(!normal(separation,axis)&&!normal(from,axis)&&!normal(mul(travel,-1),axis))axis={1,0,0};
            if(distance>radii+.00001f){
                // The current separating plane is safe until an endpoint on
                // each side has closed the gap, even when both hands rotate.
                const float closing=std::max(dot(q.da,axis),dot(q.db,axis))-std::min(dot(p.da,axis),dot(p.db,axis));
                if(closing<=0)break;
                at+=(distance-radii)/closing;
                continue;
            }
            const V mineMotion=add(p.da,mul(sub(p.db,p.da),u));
            const V theirMotion=add(q.da,mul(sub(q.db,q.da),v));
            const V offset=sub(add(add(p.a,mul(sub(p.b,p.a),u)),mineMotion),to);
            const V center=add(otherEnd,add(add(q.a,mul(sub(q.b,q.a),v)),theirMotion));
            const V point=add(center,mul(axis,q.radius));
            const float adjust=p.radius-s.radius-dot(axis,offset);
            if(!best.touching||at<best.fraction||
               (at==best.fraction&&best.surface==other.id&&
                dot(axis,sub(point,s.to))+adjust>dot(best.normal,sub(best.point,s.to))+best.supportAdjust)){
                V velocity=timed?mul(sub(other.a,other.previousA),1e9f/float(time-other.previousTime)):V{};
                if(interval.sampled&&s.toTime>s.fromTime)velocity=add(velocity,mul(theirMotion,1e9f/float(s.toTime-s.fromTime)));
                best={true,at,point,axis,velocity,other.id,Kind::Player,timed,!timed,adjust,sub(mineMotion,travel)};
            }
            break;
        }
    }
}
struct QueryContext {
    const Scene *scene=nullptr;uint64_t epoch=0,time=0;bool hands=false,weapons=false;
    const HandObstacle *heldBlade=nullptr;unsigned bladeCount=0;
    bool externalOnly=false;bool allowArmSeparation=false;bool allowBodySeparation=false;
    SweptBounds *tested=nullptr;
    unsigned handMask=3; // bit 0 left, bit 1 right
    // Visual contact can still stop at an observed surface when an unrelated
    // collider in the same volume has no mesh. Its bounding box never produces
    // a hit normal or feedback. Strict geometry queries keep refusing that path.
    bool observedSurfacesOnly=false;
    bool *crossedUnresolved=nullptr;
    uint64_t departingWorld=0;float departureTolerance=0;
    bool certifyHeldPanel=false;
    bool certifyRoundSection=false; // input chord bounds material curvature to 0.5 mm
    float roundChordError=.0005f;
    const HandShape *handShape=nullptr,*priorShape=nullptr;
    bool shapeOnlyOnSheath=false;
    bool staticWorldOnly=false;
    bool allowRigidPanelDeparture=false;
    bool samePosePresentation=false; // a visual motion against the already sampled body
    unsigned posedWeaponArms=0; // these raw arm capsules are replaced and verified on the final grasp
    // Grip hardware and world surfaces have independent ownership and fallback rules.
    const HandShape *worldHand=nullptr,*priorWorldHand=nullptr;
    const HandShape *supportHand=nullptr,*priorSupportHand=nullptr;
    // Only the first pose that advances from the actual preceding world acquisition
    // may sweep measured native translation. Endpoint/validation queries stay static.
    uint64_t previousWorldSample=0;
    uint64_t releasingWrist=0; // exact id of the just-opened wrist in a posed arm sweep

    const V *joinedArmSkin=nullptr; // per covering sphere: old radius, new radius, curvature
    // A carried case and its owner moved together since this rig was sampled.
    // Only Jin's shapes are stored in that older frame. World casts retain both original endpoints.
    const V *playerFrameShift=nullptr; // start and end translations since the sampled rig
    void setSupportHand(const HandShape *current,const HandShape *previous){
        supportHand=current&&current->count?current:nullptr;
        priorSupportHand=supportHand&&previous&&previous->count==supportHand->count?previous:supportHand;
    }
    void setWorldHand(const HandShape *current,const HandShape *previous){
        worldHand=current&&current->count?current:nullptr;
        priorWorldHand=worldHand&&previous&&previous->count==worldHand->count?previous:worldHand;
    }
    const HandShape *shapeFor(const HandObstacle &obstacle)const{
        return shapeOnlyOnSheath&&!obstacle.sheathHardware?nullptr:handShape;
    }
};
// A sphere is only a broad-phase bound for a flat section. Intersect both
// faces and the rounded perimeter by sweeping a fine cover of its mid-plane.
// With 4 mm spacing the maximum outward error for a 3 mm skin is 1.2 mm.
// For a previously clasped handle, a sweep starting inside the rounded wrist can
// report a hit even as the two surfaces separate. Require the same side of a
// separating plane for every moving handle corner and both capsule endpoints.
inline bool exitingHeldHardware(const Surface &limb,const Sweep &s){
    const auto *from=s.oldPatch,*to=s.patch;
    if(s.part!=Part::Weapon||!from||!to||!from->gripHardware||!to->gripHardware||from->skin<=0||to->skin<=0||
       limb.kind!=Kind::Player||limb.form!=Form::Capsule||!limb.bodyHistory||
       !s.fromTime||s.fromTime>=s.toTime||s.fromTime<limb.bodyPreviousTime||s.toTime>limb.bodyTime||
       limb.bodyPreviousTime>=limb.bodyTime)return false;
    const double span=double(limb.bodyTime-limb.bodyPreviousTime);
    const float u=float(double(s.fromTime-limb.bodyPreviousTime)/span),v=float(double(s.toTime-limb.bodyPreviousTime)/span);
    const V da=sub(limb.a,limb.bodyPreviousA),db=sub(limb.b,limb.bodyPreviousB);
    const V a0=add(limb.bodyPreviousA,mul(da,u)),b0=add(limb.bodyPreviousB,mul(db,u));
    const V a1=add(limb.bodyPreviousA,mul(da,v)),b1=add(limb.bodyPreviousB,mul(db,v));
    const V old=closestSegment(s.from,a0,b0);
    const float radius=std::max(limb.radius,limb.bodyPreviousRadius);
    if(length(sub(old,b0))>2*radius)return false;
    V n;if(!normal(sub(s.from,old),n))return false;
    const auto extent=[&](const Point &p){return std::fabs(dot(p.along,n))+std::fabs(dot(p.across,n))+p.skin;};
    const float initial=dot(n,s.from)-extent(*from)-std::max(dot(n,a0),dot(n,b0))-radius;
    if(initial<-.5f*radius)return false;
    const float end=dot(n,s.to)-extent(*to)-std::max(dot(n,a1),dot(n,b1))-radius;
    const float reshaping=std::fabs(dot(sub(to->along,from->along),n))+std::fabs(dot(sub(to->across,from->across),n))+std::max(0.f,to->skin-from->skin);
    const float outward=dot(n,sub(s.to,s.from))-reshaping-std::max(dot(n,sub(a1,a0)),dot(n,sub(b1,b0)));
    return outward>.0001f && end>.0005f;
}
// The grid used for an approximate contact covers several neighbouring
// blade samples. A common separating plane at both endpoint poses proves
// the actual rounded blade and the measured moving body remain apart.
inline bool bodyClearsPanel(const Surface &surface,const Sweep &path){
    const auto *start=path.oldPatch,*end=path.patch;
    if(!surface.bodyHistory||surface.form!=Form::Capsule||!start||!end||start->skin<=0||end->skin<=0)return false;
    V a[2]={surface.a,surface.a},b[2]={surface.b,surface.b};
    float limb=surface.radius;
    if(path.fromTime&&path.fromTime!=path.toTime){
        if(!surface.bodyPreviousTime||surface.bodyTime<=surface.bodyPreviousTime||path.fromTime<surface.bodyPreviousTime||
           path.toTime>surface.bodyTime||path.fromTime>path.toTime)return false;
        const double span=double(surface.bodyTime-surface.bodyPreviousTime);
        for(unsigned i=0;i<2;++i){
            const float t=float(double((i?path.toTime:path.fromTime)-surface.bodyPreviousTime)/span);
            a[i]=add(surface.bodyPreviousA,mul(sub(surface.a,surface.bodyPreviousA),t));
            b[i]=add(surface.bodyPreviousB,mul(sub(surface.b,surface.bodyPreviousB),t));
        }
        limb=std::max(limb,surface.bodyPreviousRadius);
    }
    const V center[2]={path.from,path.to};
    const Point *patch[2]={start,end};
    const auto separates=[&](V n){
        const float square=dot(n,n);
        if(!(square>1e-12f)||!std::isfinite(square))return false;
        const float norm=std::sqrt(square);
        bool positive=true,negative=true;
        for(unsigned i=0;i<2;++i){
            const auto &p=*patch[i];const float range=std::fabs(dot(p.along,n))+std::fabs(dot(p.across,n))+
                (limb+p.skin+.00002f)*norm;
            const float lo=dot(sub(a[i],center[i]),n),hi=dot(sub(b[i],center[i]),n);
            positive=positive&&std::min(lo,hi)>range;negative=negative&&std::max(lo,hi)<-range;
        }
        return positive||negative;
    };
    for(unsigned i=0;i<2;++i){
        const auto &p=*patch[i];const V axis=sub(b[i],a[i]);
        if(separates(cross(p.along,p.across))||separates(cross(axis,p.along))||separates(cross(axis,p.across)))return true;
        const V v[4]={sub(sub(center[i],p.along),p.across),add(sub(center[i],p.along),p.across),
                      add(add(center[i],p.along),p.across),sub(add(center[i],p.along),p.across)};
        for(unsigned edge=0;edge<4;++edge){
            float u,t;
            if(separates(closestLinks(a[i],b[i],v[edge],v[(edge+1)%4],u,t)))return true;
        }
        for(V endpoint:{a[i],b[i]}){
            if(separates(sub(endpoint,closestTriangle(endpoint,v[0],v[1],v[2])))||
               separates(sub(endpoint,closestTriangle(endpoint,v[0],v[2],v[3]))))return true;
        }
    }
    return false;
}
// A broad-phase sphere around a round blade or fitting covers the spaces between
// sample stations. Its extra radius is unnecessary when the whole actual moving
// capsule can be separated from the moving body throughout this same interval.
inline bool bodyClearsRoundSection(const Surface &body,const Sweep &s,float chordError=.0005f) {
    const auto *old=s.oldPatch,*now=s.patch;
    if(!old||!now||old->capsuleSkin<=0||now->capsuleSkin<=0||
       body.form!=Form::Capsule||!body.bodyHistory||body.kind!=Kind::Player)return false;
    const V tool0[2]={add(s.from,old->along),add(s.from,old->across)};
    const V tool1[2]={add(s.to,now->along),add(s.to,now->across)};
    V body0[2]={body.a,body.b},body1[2]={body.a,body.b};
    float radius=body.radius;
    if(s.fromTime==s.toTime&&s.toTime&&s.toTime!=body.bodyTime)return false;
    if(s.fromTime!=s.toTime){
        if(!body.bodyPreviousTime||body.bodyTime<=body.bodyPreviousTime||
           s.fromTime<body.bodyPreviousTime||s.toTime>body.bodyTime||s.fromTime>s.toTime)return false;
        const double span=double(body.bodyTime-body.bodyPreviousTime);
        const float t0=float((s.fromTime-body.bodyPreviousTime)/span),t1=float((s.toTime-body.bodyPreviousTime)/span);
        const V previous[]={body.bodyPreviousA,body.bodyPreviousB},current[]={body.a,body.b};
        for(unsigned i=0;i<2;++i){
            const V direction=sub(current[i],previous[i]);
            body0[i]=add(previous[i],mul(direction,t0));body1[i]=add(previous[i],mul(direction,t1));
        }
        radius=std::max(radius,body.bodyPreviousRadius);
    }
    // Keep the measured bound on material curvature and another 0.05 mm for
    // numerical error. Callers without an exact arc use the full 0.5 mm budget.
    if(!std::isfinite(chordError)||chordError<0.f)return false;
    radius+=std::max(old->capsuleSkin,now->capsuleSkin)+chordError+.00005f;
    if(!std::isfinite(radius)||radius<=0)return false;
    const auto lerp=[](V a,V b,float t){return add(a,mul(sub(b,a),t));};
    const auto separates=[&](float lo,float hi){
        const float mid=(lo+hi)*.5f;
        float alongTool,alongBody;
        const V gap=closestLinks(lerp(tool0[0],tool1[0],mid),lerp(tool0[1],tool1[1],mid),
                                 lerp(body0[0],body1[0],mid),lerp(body0[1],body1[1],mid),alongTool,alongBody);
        const float gap2=dot(gap,gap);
        if(!(gap2>radius*radius))return false;
        const float margin=radius*std::sqrt(gap2);
        for(float t:{lo,hi})for(unsigned end=0;end<2;++end)for(unsigned joint=0;joint<2;++joint){
            const V relative=sub(lerp(tool0[end],tool1[end],t),lerp(body0[joint],body1[joint],t));
            if(!(dot(relative,gap)>margin))return false;
        }
        return true;
    };
    if(separates(0,1))return true;
    return separates(0,.5f)&&separates(.5f,1);
}


// A round handle is covered by overlapping broad-phase spheres. Their extra
// radius can reach a floor or post even when the true swept capsule is clear.
// The convex hull of the two axis segments, expanded by the physical radius
// and the measured rotational chord error, contains the complete motion.
inline bool worldClearsRoundSection(const Surface &surface,const Sweep &path,float chordError,const Touch &broad){
    if(surface.kind!=Kind::World||surface.form!=Form::Mesh||surface.moving||surface.bodyHistory||
       surface.traceSolid||!path.oldPatch||!path.patch||!std::isfinite(chordError)||chordError<0.f)return false;
    const auto &old=*path.oldPatch,&now=*path.patch;
    if(old.capsuleSkin<=0.f||now.capsuleSkin<=0.f)return false;
    // A witnessed point already reached by the true material cannot be
    // separated. Avoid walking the mesh repeatedly during sustained pressure.
    const V a0=add(path.from,old.along),b0=add(path.from,old.across);
    const V a1=add(path.to,now.along),b1=add(path.to,now.across);
    const float core=std::min(old.capsuleSkin,now.capsuleSkin)-chordError;
    if(core>0.f)for(float t:{0.f,broad.fraction,1.f}){
        const V a=add(a0,mul(sub(a1,a0),t)),b=add(b0,mul(sub(b1,b0),t));
        const V delta=sub(contact_geometry::closestSegment(broad.point,a,b),broad.point);
        if(dot(delta,delta)<=core*core)return false;
    }
    Point a{},b{};
    a.along=mul(sub(old.across,old.along),.5f);b.along=mul(sub(now.across,now.along),.5f);
    a.skin=b.skin=std::max(old.capsuleSkin,now.capsuleSkin)+chordError+.00005f;
    Sweep hull=path;
    hull.from=add(path.from,mul(add(old.along,old.across),.5f));
    hull.to=add(path.to,mul(add(now.along,now.across),.5f));
    hull.oldPatch=&a;hull.patch=&b;
    if(!surface.mesh.clearRoundedPanel(hull))return false;
    if(!surface.solidTree)return true;
    // A connected capsule can lie completely inside an enclosed BSP cell.
    // Once exterior faces are excluded, verify which side its center starts on.
    contact_bsp::Result origin;
    return contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,surface.solidTree.get(),
                                  surface.solidTree->root,hull.from,hull.from,0,origin)==contact_bsp::ResultCode::Ok&&
           !origin.startsInside;
}
inline Status panelSweep(const Surface &surface,const Sweep &path,Touch &best,float &adjust,V &offsetDelta,bool certifyHeldPanel=false,bool certifyRoundSection=false,float chordError=.0005f,float departureTolerance=0,bool staticRoundWorld=false){
    best={};adjust=0;offsetDelta={};
    const auto *p=path.patch,*old=path.oldPatch;
    if(!p||!old||p->skin<=0){
        const Status broad=surface.sweep(path,best);
        if(broad==Status::Hit&&certifyRoundSection&&
           (bodyClearsRoundSection(surface,path,chordError)||(staticRoundWorld&&worldClearsRoundSection(surface,path,chordError,best))))return Status::Miss;
        return broad;
    }
    Touch broad;const auto outer=surface.sweep(path,broad);
    if(outer==Status::Miss)return outer;
    if(outer==Status::Hit&&broad.fraction<=.00001f&&departureTolerance>0&&certifyHeldPanel&&
       surface.form==Form::Mesh&&surface.kind==Kind::World&&!surface.moving){
        const bool clear=surface.solidTree?surface.clearsDepartingSolid(path,departureTolerance):
                                          surface.mesh.clearRoundedPanel(path,departureTolerance);
        if(clear)return Status::Miss;
    }
    if(certifyHeldPanel&&surface.kind==Kind::Player&&bodyClearsPanel(surface,path))return Status::Miss;
    const float a=std::max(length(old->along),length(p->along)),b=std::max(length(old->across),length(p->across));
    if(!std::isfinite(a+b)||a>.09f||b>.12f||!std::isfinite(p->skin))return Status::Invalid;
    // Use an exact support plane for flat faces when its witness is inside
    // the face. Otherwise sample the rounded footprint, including all edges.
    if(outer==Status::Hit && !surface.bodyHistory && (surface.form!=Form::Mesh||surface.mesh.supportsPlaneNormal(broad.normal)||surface.singleBoundary(path,broad))){
        const V n=broad.normal;
        const float oldU=dot(old->along,n),newU=dot(p->along,n);
        const float oldV=dot(old->across,n),newV=dot(p->across,n);
        const auto support=[&](const Point &q,float u,float v){
            return add(mul(q.along,u),mul(q.across,v));
        };
        const auto side=[](float a,float b){return (a!=0?a:b)>0?-1.f:1.f;};
        const float u=side(newU,oldU),v=side(newV,oldV);
        const V before=support(*old,u,v),after=support(*p,u,v);
        const float start=dot(n,sub(path.from,broad.point))-std::fabs(oldU)-std::fabs(oldV)-p->skin;
        const float end=dot(n,sub(add(path.to,after),broad.point))-p->skin;
        if(start>.00005f&&end>.00005f)return Status::Miss;
        // A resting rounded corner can be tens of microns on either side of a
        // single flat face in a copied skeleton. The minimum of the moving
        // corner distances is concave on this linear substep. Starting within
        // surface precision and ending farther outside cannot cross the plane.
        if(certifyHeldPanel&&surface.kind==Kind::World&&surface.form==Form::Mesh&&
           !surface.solidTree&&!surface.moving&&surface.mesh.supportsPlaneNormal(n)&&
           std::fabs(p->skin-old->skin)<.000001f&&start>=-.00005f&&
           end>std::max(.00005f,start+.000001f))return Status::Miss;
        Sweep line=path;line.patch=line.oldPatch=nullptr;line.radius=p->skin;
        line.from=add(path.from,before);line.to=add(path.to,after);
        Touch t;const auto s=surface.sweep(line,t);
        if(s==Status::Hit && dot(n,t.normal)>.99999f && std::fabs(dot(n,sub(t.point,broad.point)))<.00005f &&
           oldU*newU>=0 && oldV*newV>=0){
            // One material corner supported this plane throughout. If the
            // support switches sides, the footprint below follows each point.
            adjust=p->skin-path.radius-dot(t.normal,after);best=t;offsetDelta=sub(after,before);return Status::Hit;
        }
    }
    // A prepared native solid has the same finite exterior triangles as terrain.
    // Its cell partitions can also contain interior faces. When the connected
    // blade panel starts wholly outside, the first contact must be an exterior
    // face or edge. Keep native inside recovery for an embedded or unknown start.
    bool outsideSolid=false;
    if(surface.solidTree&&!surface.traceSolid&&surface.form==Form::Mesh&&surface.kind==Kind::World){
        Sweep atStart=path;atStart.to=atStart.from;
        Point core=*old;core.skin=std::min(.00001f,p->skin);
        atStart.oldPatch=atStart.patch=&core;
        contact_bsp::Result center;
        outsideSolid=surface.mesh.clearRoundedPanel(atStart)&&
            contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,surface.solidTree.get(),
                                   surface.solidTree->root,path.from,path.from,0,center)==contact_bsp::ResultCode::Ok&&
            !center.startsInside;
    }
    if(surface.form==Form::Mesh && (!surface.solidTree||outsideSolid)){
        Status result;
        if(surface.mesh.panelFaces(path,result,best,adjust,offsetDelta))return result;
        // A broad sphere can touch a bevel while every point of the blade
        // is clear. Certify separation before launching the grid of sweeps.
        if(surface.mesh.clearRoundedPanel(path))return Status::Miss;
        offsetDelta={};
        if(surface.mesh.sweepRoundedPanel(path,result,best,adjust,offsetDelta))return result;
        best={};adjust=0;
    }
    const unsigned nx=std::max(1u,unsigned(std::ceil(2*a/.004f))),ny=std::max(1u,unsigned(std::ceil(2*b/.004f)));
    const float r=std::sqrt(p->skin*p->skin+a*a/(nx*nx)+b*b/(ny*ny));
    if(surface.solidTree && !surface.traceSolid){
        // Every grid ray starts in this connected rounded panel. When the
        // entire swept panel misses every face, one point outside the native
        // solid certifies all its rays. Preserve native recovery inside solids.
        Point p0=*old,p1=*p;p0.skin=p1.skin=r;
        Sweep full=path;full.oldPatch=&p0;full.patch=&p1;
        full.radius=std::max(path.radius,a+b+r);
        if(surface.mesh.clearRoundedPanel(full)){
            contact_bsp::Result inside;
            if(contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,surface.solidTree.get(),
                                      surface.solidTree->root,path.from,path.from,0,inside)==contact_bsp::ResultCode::Ok &&
               !inside.startsInside) return Status::Miss;
        }
    }
    bool found=false;
    for(unsigned i=0;i<=nx;++i)for(unsigned j=0;j<=ny;++j){
        const float u=2.f*i/nx-1,v=2.f*j/ny-1;
        const V before=add(mul(old->along,u),mul(old->across,v));
        const V offset=add(mul(p->along,u),mul(p->across,v));
        Sweep line=path;line.patch=line.oldPatch=nullptr;line.radius=r;
        line.from=add(line.from,before);line.to=add(line.to,offset);
        Touch t;const auto result=surface.sweep(line,t);
        if(result==Status::Invalid)return result;
        if(result==Status::Hit){
            const float depth=r-path.radius-dot(t.normal,offset);
            if(!found||t.fraction<best.fraction||(t.fraction==best.fraction&&
                dot(t.normal,sub(t.point,path.to))+depth>dot(best.normal,sub(best.point,path.to))+adjust)){
                best=t;adjust=depth;offsetDelta=sub(offset,before);found=true;
            }
        }
    }
    return found?Status::Hit:Status::Miss;
}
// The bind sphere selects nearby scenery. Contact and its velocity come from
// the posed wrist, palm and connected finger bones, including a rotating fingertip.
inline Status handSweep(const Surface &surface,const Sweep &path,const HandShape &hand,
                        const HandShape &old,Touch &best,float &adjust,V &offsetDelta){
    Sweep envelope=path;
    envelope.radius=std::max({path.radius,hand.bound+HandShape::coverError,old.bound+HandShape::coverError});
    Point sphere{};sphere.skin=envelope.radius;
    envelope.oldPatch=envelope.patch=&sphere;
    Touch broad;
    const auto broadStatus=surface.sweep(envelope,broad);
    if(broadStatus==Status::Miss)return Status::Miss;

    const auto trace=[&](V before,V after,float radius,Touch &hit){
        Sweep line=path;line.oldPatch=line.patch=nullptr;line.radius=radius;
        line.from=add(path.from,before);line.to=add(path.to,after);
        return surface.sweep(line,hit);
    };
    const auto keep=[&](const Touch &hit,V before,V after,float radius){
        best=hit;adjust=radius-path.radius-dot(hit.normal,after);offsetDelta=sub(after,before);
    };
    // On a certified single face, the first pad reaching its plane is also
    // first for every connecting capsule (each is no wider than either end).
    // Verify the witness lies on the actual face, including near its edges.
    if(broadStatus==Status::Hit&&!surface.bodyHistory&&
       (surface.form!=Form::Mesh||(!surface.solidTree&&surface.mesh.supportsPlaneNormal(broad.normal))||
        surface.singleBoundary(envelope,broad))){
        const float start=dot(broad.normal,sub(path.from,broad.point));
        const float end=dot(broad.normal,sub(path.to,broad.point));
        unsigned witness=hand.count;
        float earliest=2.f,deepest=0;
        for(unsigned i=0;i<hand.count;++i){
            const auto &p=hand.pads[i];
            const float a=start+dot(broad.normal,old.pads[i].offset)-p.radius;
            const float b=end+dot(broad.normal,p.offset)-p.radius;
            if(a>.00003f&&b>.00003f)continue;
            const float t=a<=.00003f?0.f:(a>b?std::clamp(a/(a-b),0.f,1.f):1.f);
            if(t<earliest||(t==earliest&&b<deepest)){witness=i;earliest=t;deepest=b;}
        }
        if(witness==hand.count)return Status::Miss;
        const auto &p=hand.pads[witness];
        const V was=old.pads[witness].offset;
        Touch hit;
        if(trace(was,p.offset,p.radius,hit)==Status::Hit&&
           dot(hit.normal,broad.normal)>.99999f&&std::fabs(dot(broad.normal,sub(hit.point,broad.point)))<.00004f&&
           std::fabs(hit.fraction-earliest)<.0001f){
            keep(hit,was,p.offset,p.radius);return Status::Hit;
        }
    }

    bool found=false,invalid=false;
    float deepest=0;
    const auto sample=[&](V before,V after,float radius){
        Touch hit;
        const auto status=trace(before,after,radius,hit);
        if(status==Status::Invalid){invalid=true;return;}
        if(status!=Status::Hit)return;
        const float depth=dot(hit.normal,sub(hit.point,add(path.to,after)))+radius;
        if(!found||hit.fraction<best.fraction||(hit.fraction==best.fraction&&depth>deepest)){
            keep(hit,before,after,radius);deepest=depth;found=true;
        }
    };
    for(unsigned i=0;i<hand.count;++i){
        const auto &p=hand.pads[i],&was=old.pads[i];
        sample(was.offset,p.offset,p.radius);
    }
    hand.traceLinks(old,[&](V before,V after,float radius){sample(before,after,radius);return true;});
    return found?Status::Hit:(invalid?Status::Invalid:Status::Miss);
}
// A measured convex limb can advance into the previous palm. Each initially
// overlapping fingertip and link must move outward and end clear of that limb.
// New intersections and all scenery continue to obstruct the candidate path.
inline bool leavingMovedArm(const Surface &surface,const Sweep &path,const HandShape &hand,const HandShape &old,bool torsoOrLeg=false){
    if((!surface.attachedHandMask&&!torsoOrLeg)||surface.kind!=Kind::Player||!surface.bodyHistory||surface.form!=Form::Capsule||path.fromTime>=path.toTime||length(sub(path.to,path.from))<.00001f)return false;
    const auto separated=[&](V before,V after,float radius){
        Sweep move=path;move.oldPatch=move.patch=nullptr;move.radius=radius;
        move.from=add(path.from,before);move.to=add(path.to,after);
        Touch hit;
        const auto original=surface.sweep(move,hit);
        if(original==Status::Miss)return true;
        if(original!=Status::Hit)return false;
        if(torsoOrLeg && surface.bodyPreviousTime && surface.bodyTime>surface.bodyPreviousTime &&
           move.fromTime>=surface.bodyPreviousTime && move.toTime<=surface.bodyTime){
            const double span=double(surface.bodyTime-surface.bodyPreviousTime);
            const float t0=float(double(move.fromTime-surface.bodyPreviousTime)/span);
            const float t1=float(double(move.toTime-surface.bodyPreviousTime)/span);
            const auto deltaA=sub(surface.a,surface.bodyPreviousA),deltaB=sub(surface.b,surface.bodyPreviousB);
            const V a0=add(surface.bodyPreviousA,mul(deltaA,t0)),b0=add(surface.bodyPreviousB,mul(deltaB,t0));
            const V a1=add(surface.bodyPreviousA,mul(deltaA,t1)),b1=add(surface.bodyPreviousB,mul(deltaB,t1));
            const V closest=contact_geometry::closestSegment(move.from,a0,b0);
            V normal;
            if(contact_geometry::normal(sub(move.from,closest),normal)){
                const float r0=surface.bodyPreviousRadius+(surface.radius-surface.bodyPreviousRadius)*t0;
                const float r1=surface.bodyPreviousRadius+(surface.radius-surface.bodyPreviousRadius)*t1;
                const float startGap=std::min(dot(sub(move.from,a0),normal),dot(sub(move.from,b0),normal))-r0-radius;
                const float endGap=std::min(dot(sub(move.to,a1),normal),dot(sub(move.to,b1),normal))-r1-radius;
                // Each endpoint's projection is linear. The smaller projection
                // stays at or above the chord, including while the capsule rotates.
                if(endGap>=.00004f && (startGap>=.00004f ||
                   (endGap>startGap+.00004f && length(sub(move.to,move.from))>.00001f)))return true;
            }
        }
        Sweep start=move;start.fromTime=start.toTime=surface.bodyTime;start.to=start.from;
        Touch was;
        if(surface.sweep(start,was)!=Status::Hit||dot(was.normal,sub(move.to,move.from))<.000001f)return false;
        Sweep end=start;end.from=end.to=move.to;
        return surface.sweep(end,hit)==Status::Miss;
    };
    for(unsigned i=0;i<hand.count;++i)if(!separated(old.pads[i].offset,hand.pads[i].offset,hand.pads[i].radius))return false;
    bool clear=true;
    hand.traceLinks(old,[&](V a,V b,float r){if(!separated(a,b,r))clear=false;return clear;});
    return clear;
}
inline bool query(void *opaque,const Sweep *sweeps,unsigned count,Hit *out){
    if(!opaque)return false;
    const auto &ctx=*static_cast<QueryContext*>(opaque);const auto *scene=ctx.scene;
    if(!scene||!scene->queryReady()||scene->epoch!=ctx.epoch||!scene->time||ctx.time<scene->time||
       ctx.time-scene->time>100000000ull||!sweeps||!out||!count||count>contact_constraints::State::capacity||
       (!scene->motion.empty()&&scene->motion.size()!=scene->surfaces.size()))return false;
    // Surface metadata does not change between the hand and blade sweeps in this batch.
    for(size_t index=0;index<scene->surfaces.size();++index){
        const auto &surface=scene->surfaces[index];
        if(!surface||!surface->id||
           (surface->kind!=Kind::World&&surface->kind!=Kind::Player&&surface->kind!=Kind::Living&&surface->kind!=Kind::Other&&surface->kind!=Kind::ActorAttachment)||
           (surface->form!=Form::Mesh&&surface->form!=Form::Ellipsoid&&surface->form!=Form::Capsule)||
           !finite(surface->velocity)||!finite(surface->angularVelocity)||!finite(surface->motionCenter)||surface->parts>3)return false;
        if(scene->playerOnly&&surface->kind!=Kind::Player&&
           (surface->kind!=Kind::World||!scene->retainedFrom||index>=scene->retainedMasks.size()))return false;
    }
    for(unsigned i=0;i<count;++i){
        out[i]={};const auto &s=sweeps[i];
        const bool support=s.patch&&s.patch->supportPalm;
        const auto *hand=s.part==Part::Hand&&s.patch?(support?ctx.supportHand:ctx.worldHand):nullptr;
        const auto *prior=support?ctx.priorSupportHand:ctx.priorWorldHand;
        const auto *old=hand&&(s.fromTime!=s.toTime)&&prior?prior:hand;
        auto coverage=s;
        if(hand)coverage.radius=std::max({s.radius,hand->bound+HandShape::coverError,old->bound+HandShape::coverError});
        // The requested controller target can be beyond the last acquisition.
        // The reachable part of the sweep ends at its first measured contact.
        // Require full coverage for a miss and for all strict geometry queries.
        const bool covered=scene->contains(coverage);
        if(!covered){
            if(!ctx.observedSurfacesOnly || !finite(s.to))return false;
            auto start=coverage;start.to=start.from;
            if(!scene->contains(start))return false;
        }
        const Sweep local{sub(s.from,scene->origin),sub(s.to,scene->origin),s.radius,s.part,s.fromTime,s.toTime,s.oldPatch,s.patch};
        for(size_t index=0;index<scene->surfaces.size();++index){const auto &surface=scene->surfaces[index];
            if(scene->playerOnly&&surface->kind!=Kind::Player){
                const unsigned part=s.part==Part::Hand?1u:2u;
                const unsigned allowed=((ctx.handMask&1)?part:0)|((ctx.handMask&2)?part<<2:0);
                if(!(scene->retainedMasks[index]&allowed)||!scene->retainedFrom->contains(coverage))continue;
            }
            if(ctx.staticWorldOnly&&(surface->kind!=Kind::World||surface->moving||surface->bodyHistory))continue;
            if(ctx.externalOnly&&surface->kind==Kind::Player)continue;
            // Only the primary handle against its own lower arm, and only
            // for the moving sample. Upper arm, opposite arm and chest stay solid.
            if(s.part==Part::Weapon&&s.patch&&s.patch->gripHardware&&s.patch->swingForearm&&
               surface->kind==Kind::Player&&surface->attachedHandMask==s.patch->swingForearm&&
               (surface->id&31u)==(s.patch->swingForearm==2?6u:2u))continue;
            if(s.part==Part::Hand&&(surface->attachedHandMask&ctx.handMask))continue;
            if(s.part==Part::Weapon&&(surface->attachedHandMask&ctx.posedWeaponArms))continue;
            if(!(surface->parts&(s.part==Part::Hand?1u:2u))||!accepts(s.part,surface->kind,ctx.hands,ctx.weapons))continue;
            Touch touch;float adjustment=0;V offsetDelta;
            Sweep path=local;
            const auto *playerShift=surface->kind==Kind::Player?ctx.playerFrameShift:nullptr;
            if(playerShift){path.from=sub(path.from,playerShift[0]);path.to=sub(path.to,playerShift[1]);}
            if(scene->complete && ctx.previousWorldSample && ctx.previousWorldSample!=scene->time &&
               ctx.previousWorldSample==scene->previousWorldSample && s.fromTime && s.fromTime<s.toTime &&
               s.toTime==ctx.time && surface->kind!=Kind::Player && !surface->bodyHistory &&
               !scene->motion.empty() && scene->motion[index].translates){
                if(ctx.staticWorldOnly)continue;
                // Express the previous hand/blade in the current collider's coordinates.
                // Both shapes were measured. Never predict once this world pose was used.
                const V move=scene->motion[index].translation;
                auto shifted=coverage;shifted.from=add(shifted.from,move);
                if(scene->contains(shifted)){
                    path.from=add(local.from,move);
                    if(ctx.tested){auto measured=path;measured.radius=coverage.radius;ctx.tested->include(measured);}
                }
            }
            // Recoil rotates within a single posed skeleton. Preserve the
            // spatial sweep, but use that same body sample at both ends.
            if(ctx.samePosePresentation && surface->bodyHistory && surface->kind==Kind::Player)
                path.fromTime=path.toTime=surface->bodyTime;
            float departure=0;
            const bool mayDepart=!hand&&ctx.departureTolerance>0&&surface->id==ctx.departingWorld;
            const bool round=!hand&&ctx.certifyRoundSection&&path.patch&&path.patch->capsuleSkin>0&&surface->kind==Kind::World;
            bool staticRoundWorld=round&&scene->motion.empty()&&
                                  dot(surface->velocity,surface->velocity)==0&&dot(surface->angularVelocity,surface->angularVelocity)==0;
            if(mayDepart||round){
                bool stationary=scene->motion.empty();
                if(!stationary){
                    const auto &sample=scene->motion[index];
                    stationary=sample.known&&!sample.translates&&dot(sample.atOrigin,sample.atOrigin)==0;
                    for(const auto &axis:sample.gradient)stationary=stationary&&dot(axis,axis)==0;
                    // A station bounds only its own broad sphere. A recrop can
                    // still change a different part of the whole handle axis.
                    staticRoundWorld=round&&stationary;
                    // A terrain recrop outside this panel's path can change other triangles.
                    if(mayDepart&&!stationary&&sample.stationaryFaces&&scene->changes&&scene->changes->certifiable){
                        SweptBounds region;region.include(local);
                        stationary=scene->changes->misses(region.minimum,region.maximum);
                    }
                }
                if(stationary&&mayDepart)departure=ctx.departureTolerance;
            }
            const auto status=hand?handSweep(*surface,path,*hand,*old,touch,adjustment,offsetDelta):
                                   panelSweep(*surface,path,touch,adjustment,offsetDelta,ctx.certifyHeldPanel,ctx.certifyRoundSection,ctx.roundChordError,
                                              departure,staticRoundWorld);
            if(status==Status::Invalid){
                if(!ctx.observedSurfacesOnly)return false;
                if(ctx.crossedUnresolved)*ctx.crossedUnresolved=true;
                continue;
            }

            if(status==Status::Hit&&ctx.joinedArmSkin&&path.part==Part::Hand&&!hand&&!path.patch&&
               scene->complete&&surface->kind==Kind::World&&surface->form==Form::Mesh&&!surface->traceSolid&&
               !surface->moving&&!surface->bodyHistory&&dot(surface->velocity,surface->velocity)==0&&
               dot(surface->angularVelocity,surface->angularVelocity)==0){
                bool fixed=scene->motion.empty();
                if(!fixed){
                    const auto &m=scene->motion[index];fixed=m.known&&!m.translates&&dot(m.atOrigin,m.atOrigin)==0;
                    for(V gradient:m.gradient)fixed=fixed&&dot(gradient,gradient)==0;
                }
                if(fixed&&surface->solidTree){
                    contact_bsp::Result inside{};
                    fixed=contact_bsp::candidate(contact_shape_snapshot::Snapshot::readPlane,surface->solidTree.get(),
                              surface->solidTree->root,path.from,path.from,0,inside)==contact_bsp::ResultCode::Ok&&!inside.startsInside;
                }
                const V skin=ctx.joinedArmSkin[i];
                if(fixed){
                    Touch blocked{};float support=0;
                    if(surface->mesh.leavesArmSkin(path,skin.x,skin.y,skin.z,blocked,support))continue;
                    if(unit(blocked.normal)){touch=blocked;adjustment=support;}
                }
            }
            if(status==Status::Hit&&ctx.releasingWrist&&surface->id==ctx.releasingWrist&&
               touch.fraction<=.00001f&&exitingHeldHardware(*surface,path))continue;
            if(status==Status::Hit&&ctx.allowArmSeparation&&hand&&surface->kind==Kind::Player&&leavingMovedArm(*surface,path,*hand,*old,ctx.allowBodySeparation))continue;
            if(status==Status::Hit&&ctx.allowRigidPanelDeparture&&touch.fraction==0&&path.oldPatch&&path.patch){
                // A seated sheath may already graze the hip. Every corner of
                // this section must be stationary or leaving its contact
                // plane. Other colliders along the cast are still tested.
                const auto &a=*path.oldPatch,&b=*path.patch;
                const float approach=dot(sub(path.to,path.from),touch.normal)
                    -std::fabs(dot(sub(b.along,a.along),touch.normal))
                    -std::fabs(dot(sub(b.across,a.across),touch.normal));
                if(approach>=-.000001f)continue;
            }
            if(status==Status::Hit&&(!out[i].touching||touch.fraction<out[i].fraction)){
                V velocity=surface->pointVelocity(touch.point);bool known=true;
                if(!scene->motion.empty())known=scene->motion[index].velocity(touch.point,velocity,touch.triangleIndex);
                // A terrain recrop may retain stationary evidence on only part
                // of a tile. A held constraint can continue on those exact faces.
                if(scene->playerOnly&&surface->kind==Kind::World&&!known){
                    if(ctx.crossedUnresolved)*ctx.crossedUnresolved=true;
                    if(!ctx.observedSurfacesOnly)return false;
                    continue;
                }
                V point=add(touch.point,scene->origin);
                if(playerShift)point=add(point,add(playerShift[0],mul(sub(playerShift[1],playerShift[0]),touch.fraction)));
                out[i]={true,touch.fraction,point,touch.normal,
                        velocity,surface->id,surface->kind,known,
                        !scene->motion.empty() && scene->motion[index].awaitingSecondSample,adjustment,offsetDelta,surface->soundAt(touch)};
            }
        }
        if(s.part==Part::Hand && ctx.heldBlade){
            for(unsigned k=0;k<ctx.bladeCount;++k){
                const auto &blade=ctx.heldBlade[k];
                const uint64_t itemTime=blade.sampleTime?blade.sampleTime:ctx.time;
                if(blade.palm && (blade.palm->count || hand)){
                    sweepHands(blade,s,hand,old,itemTime,out[i]);
                    continue;
                }
                const auto *shape=ctx.shapeFor(blade);
                const bool posed=shape&&shape->count;
                const auto *prior=posed&&ctx.priorShape&&ctx.priorShape->count==shape->count&&
                    s.fromTime!=s.toTime?ctx.priorShape:shape;
                if(posed){
                    // All pads fit this moving AABB. Reject distant grip
                    // hardware before sweeping every finger segment.
                    const float margin=std::max(shape->bound,prior->bound)+HandShape::coverError+blade.radius+
                                       std::max(length(blade.halfWidth),length(blade.previousWidth));
                    bool apart=false;
                    for(unsigned axis=0;axis<3;++axis){
                        float lo=std::min(blade.a[axis],blade.b[axis]),hi=std::max(blade.a[axis],blade.b[axis]);
                        if(blade.continuous){
                            lo=std::min(lo,std::min(blade.previousA[axis],blade.previousB[axis]));
                            hi=std::max(hi,std::max(blade.previousA[axis],blade.previousB[axis]));
                        }
                        if(std::min(s.from[axis],s.to[axis])>hi+margin || std::max(s.from[axis],s.to[axis])<lo-margin){apart=true;break;}
                    }
                    if(apart)continue;
                }
                const ObstacleInterval interval(blade,s,itemTime);
                const V a0=interval.sampled?sampledPosition(blade.previousA,blade.a,interval.start):blade.a;
                const V b0=interval.sampled?sampledPosition(blade.previousB,blade.b,interval.start):blade.b;
                const V w0=interval.sampled?sampledPosition(blade.previousWidth,blade.halfWidth,interval.start):blade.halfWidth;
                const V a1=interval.sampled?sampledPosition(blade.previousA,blade.a,interval.finish):blade.a;
                const V b1=interval.sampled?sampledPosition(blade.previousB,blade.b,interval.finish):blade.b;
                const V w1=interval.sampled?sampledPosition(blade.previousWidth,blade.halfWidth,interval.finish):blade.halfWidth;
                V x0,x1,y0,y1;
                const bool twisting=blade.continuous && length(blade.previousWidth)>.001f && length(w1)>.001f &&
                    normal(sub(blade.previousB,blade.previousA),x0) && normal(sub(b1,a1),x1) &&
                    normal(sub(blade.previousWidth,mul(x0,dot(blade.previousWidth,x0))),y0) &&
                    normal(sub(w1,mul(x1,dot(w1,x1))),y1);
                const auto rotate=[](V p,V oldX,V oldY,V newX,V newY){
                    return add(mul(newX,dot(p,oldX)),add(mul(newY,dot(p,oldY)),mul(cross(newX,newY),dot(p,cross(oldX,oldY)))));
                };
                const auto testMaterial=[&](V offsetOld,V offsetNow,float radius){
                    const V from=add(s.from,offsetOld),to=add(s.to,offsetNow);
                    Touch hit;Status result;
                    if(interval.sampled&&interval.start<interval.finish)
                        result=contact_motion::movingPanel(from,to,radius,a0,b0,w0,a1,b1,w1,blade.radius,hit);
                    else result=roundedPanel(from,to,radius,a1,b1,w1,blade.radius,hit);
                    // A stationary fingertip exactly on a capsule axis has no
                    // unique outward normal. Recover its side from the posed
                    // palm instead of invalidating every other finger's contact.
                    if(posed&&result==Status::Invalid&&length(sub(to,from))<.00001f &&
                       length(offsetNow)>.0001f && finite(to)){
                        result=roundedPanel(s.to,to,radius,a1,b1,w1,blade.radius,hit);
                        if(result!=Status::Hit)return false;
                        hit.fraction=0;
                    }
                    if(result==Status::Invalid)return false;
                    if(result==Status::Miss)return true;
                    const auto &previous=out[i];
                    const float support=radius-s.radius-dot(hit.normal,offsetNow);
                    const bool deeper=previous.touching&&previous.surface==blade.id&&hit.fraction==previous.fraction&&
                        dot(hit.normal,sub(hit.point,s.to))+support>dot(previous.normal,sub(previous.point,s.to))+previous.supportAdjust;
                    if(!previous.touching||hit.fraction<previous.fraction||deeper){
                        V velocity{};
                        const bool timed=blade.continuous && itemTime>blade.previousTime && itemTime-blade.previousTime<=100000000ull;
                        if(timed && twisting && (!interval.sampled||interval.finish>1e-5f)){
                            const V offset=sub(hit.point,a1);
                            const V previousOffset=rotate(offset,x1,y1,x0,y0);
                            const V delta=add(sub(a1,blade.previousA),sub(offset,previousOffset));
                            const float fraction=interval.sampled?interval.finish:1.f;
                            velocity=mul(delta,(1e9f/float(itemTime-blade.previousTime))/fraction);
                        }else if(timed){
                            const V ab=sub(b1,a1);
                            const float tt=dot(ab,ab)>1e-10f?std::clamp(dot(sub(hit.point,a1),ab)/dot(ab,ab),0.f,1.f):0.f;
                            const V da=sub(blade.a,blade.previousA),db=sub(blade.b,blade.previousB);
                            velocity=mul(add(da,mul(sub(db,da),tt)),1e9f/float(itemTime-blade.previousTime));
                        }
                        out[i]={true,hit.fraction,hit.point,hit.normal,velocity,blade.id?blade.id:(uint64_t(1)<<62)+k,Kind::Player,timed,!timed};
                        out[i].supportAdjust=support;
                        out[i].contactOffsetDelta=sub(offsetNow,offsetOld);
                    }
                    return true;
                };
                if(posed){
                    for(unsigned pad=0;pad<shape->count;++pad)
                        if(!testMaterial(prior->pads[pad].offset,shape->pads[pad].offset,shape->pads[pad].radius))return false;
                    if(!shape->traceLinks(*prior,testMaterial))return false;
                }else if(!testMaterial({},{},s.radius))return false;
            }
        }
        // Only the path up to the first verified contact is reachable. A
        // partly decoded collider behind that point cannot erase the wall.
        // Keep the entire radius and reject unknown space up to and including
        // the hit, even if the two surfaces meet at the same fraction.
        const float until=out[i].touching?out[i].fraction:1.f;
        if(!covered){
            if(!out[i].touching)return false;
            auto reached=coverage;
            reached.to=add(s.from,mul(sub(s.to,s.from),until));
            if(!scene->contains(reached))return false;
        }
        for(const auto &box:scene->unavailable){
            float first;
            if(contact_mesh::intersects(box,local.from,local.to,coverage.radius,until,first)){
                if(!ctx.observedSurfacesOnly)return false;
                if(ctx.crossedUnresolved)*ctx.crossedUnresolved=true;
            }
        }
        if(ctx.tested){
            ctx.tested->observedSurfacesOnly=ctx.observedSurfacesOnly;
            auto reached=local;reached.radius=coverage.radius;
            reached.to=add(local.from,mul(sub(local.to,local.from),until));
            ctx.tested->include(reached);
        }
    }
    return true;
}
inline V worldPoint(V p,const float *world,V originNative,float units){
    // Subtract the large map translation before scaling; collision math remains
    // near the player without mutating engine/camera coordinates.
    const auto component=[&](unsigned i,float origin){
        return float((double(p.x)*world[i]+double(p.y)*world[4+i]+double(p.z)*world[8+i]+
                      double(world[12+i])-origin)/units);
    };
    return {component(0,originNative.x),component(1,originNative.y),component(2,originNative.z)};
}
inline bool solid(const contact_shape_snapshot::Snapshot &snapshot,V originNative,float units,Surface &out,const V *region=nullptr){
    if(!std::isfinite(units)||units<=0||!finite(originNative)||!snapshot.collider)return false;
    // BSP clipping in native centimeters loses precision on thin polygons;
    // compile in local metres, then carry the triangles through the full affine.
    auto model=snapshot;
    model.minimum=mul(model.minimum,1/units);model.maximum=mul(model.maximum,1/units);
    const V completeMinimum=model.minimum,completeMaximum=model.maximum;
    if(region){
        const auto *w=snapshot.world;
        const V r[3]={{w[0],w[1],w[2]},{w[4],w[5],w[6]},{w[8],w[9],w[10]}};
        const double det=preciseDot(r[0],cross(r[1],r[2]));
        if(!std::isfinite(det)||std::fabs(det)<1e-12)return false;
        const V inv[3]={mul(cross(r[1],r[2]),float(1/det)),mul(cross(r[2],r[0]),float(1/det)),mul(cross(r[0],r[1]),float(1/det))};
        V lo{},hi{};
        for(unsigned corner=0;corner<8;++corner){
            V v{region[(corner&1)!=0].x-w[12],region[(corner&2)!=0].y-w[13],region[(corner&4)!=0].z-w[14]};
            for(unsigned k=0;k<3;++k){
                const float x=float(preciseDot(v,inv[k])/units);
                if(!corner)lo[k]=hi[k]=x;else{lo[k]=std::min(lo[k],x);hi[k]=std::max(hi[k],x);}
            }
        }
        for(unsigned k=0;k<3;++k){model.minimum[k]=std::max(model.minimum[k],lo[k]);model.maximum[k]=std::min(model.maximum[k],hi[k]);}
    }
    for(auto &plane:model.planes)plane.distance/=units;
    std::vector<Triangle> triangles;
    std::vector<uint16_t> facePlanes;
    struct Sink{std::vector<Triangle> *triangles;const float *world;V origin;float units;std::vector<uint16_t> &facePlanes;};
    Sink sink{&triangles,snapshot.world,originNative,units,facePlanes};
    const contact_solid_mesh::NotePlane note=snapshot.planeMaterials.empty()?nullptr:
        +[](void *p,unsigned part){
            static_cast<Sink*>(p)->facePlanes.push_back(part<65535?uint16_t(part):uint16_t(65535));
        };
    const auto emit=[](void *p,const Triangle &t){auto &s=*static_cast<Sink*>(p);
        s.triangles->push_back({worldPoint(mul(t.a,s.units),s.world,s.origin,s.units),
            worldPoint(mul(t.b,s.units),s.world,s.origin,s.units),worldPoint(mul(t.c,s.units),s.world,s.origin,s.units)});return true;};
    const auto result=contact_solid_mesh::build(contact_shape_snapshot::Snapshot::readPlane,&model,model.root,
        model.minimum,model.maximum,emit,&sink,note);
    if(result==contact_solid_mesh::BuildResult::Invalid)return false;
    out=contact_scene::Surface();out.id=snapshot.collider;out.form=Form::Mesh;
    auto tree=std::make_shared<contact_shape_snapshot::Snapshot>(snapshot);
    out.traceSolid=result!=contact_solid_mesh::BuildResult::Ok||triangles.empty()||
                   !out.mesh.build(triangles.data(),unsigned(triangles.size()));
    out.wholeSolidMesh=!out.traceSolid;
    for(unsigned dim=0;dim<3;++dim)
        out.wholeSolidMesh=out.wholeSolidMesh&&model.minimum[dim]==completeMinimum[dim]&&model.maximum[dim]==completeMaximum[dim];
    if(!out.traceSolid)out.facePlanes=std::move(facePlanes);
    if(out.traceSolid){
        // The native box also clips the tree. Add its six true local faces
        // before the inverse-transpose below, preserving rotated/scaled objects.
        if(tree->root<0||size_t(tree->root)>=tree->nodes.size()||
           tree->nodes.size()+6>=32767||tree->planes.size()+6>=65535)return false;
        for(unsigned axis=0;axis<3;++axis){
            if(!(snapshot.maximum[axis]>snapshot.minimum[axis]))return false;
            for(float sign:{-1.f,1.f}){
                V normal{};normal[axis]=sign;
                const auto plane=static_cast<uint16_t>(tree->planes.size());
                tree->planes.push_back({normal,sign*(sign<0?snapshot.minimum[axis]:snapshot.maximum[axis])});
                tree->nodes.push_back({plane,static_cast<int16_t>(tree->root),-1});
                tree->root=int(tree->nodes.size())-1;
            }
        }
        for(unsigned i=0;i<8;++i){
            V p{i&1?snapshot.maximum.x:snapshot.minimum.x,i&2?snapshot.maximum.y:snapshot.minimum.y,
                i&4?snapshot.maximum.z:snapshot.minimum.z};
            p=worldPoint(p,snapshot.world,originNative,units);if(!finite(p))return false;
            const contact_mesh::Bounds point{p,p};
            out.traceBounds=i?contact_mesh::merge(out.traceBounds,point):point;
        }
    }
    const auto *w=snapshot.world;
    const V row[3]={{w[0],w[1],w[2]},{w[4],w[5],w[6]},{w[8],w[9],w[10]}};
    const double det=preciseDot(row[0],cross(row[1],row[2]));if(!std::isfinite(det)||std::fabs(det)<1e-12)return false;
    const V reciprocal[3]={mul(cross(row[1],row[2]),float(1/det)),mul(cross(row[2],row[0]),float(1/det)),mul(cross(row[0],row[1]),float(1/det))};
    const V translation{w[12]-originNative.x,w[13]-originNative.y,w[14]-originNative.z};
    for(auto &plane:tree->planes){
        const V transformed=add(add(mul(reciprocal[0],plane.normal.x),mul(reciprocal[1],plane.normal.y)),mul(reciprocal[2],plane.normal.z));
        const float scale=length(transformed);if(!std::isfinite(scale)||scale<1e-10f)return false;
        plane.distance=float((plane.distance+preciseDot(transformed,translation))/(units*scale));plane.normal=mul(transformed,1/scale);
    }
    out.solidTree=std::move(tree);return true;
}
inline bool round(const contact_round_snapshot::Snapshot &snapshot,V originNative,float units,Surface &out){
    out=contact_scene::Surface();out.id=snapshot.collider;out.form=Form::Ellipsoid;
    out.roundOwner=snapshot.owner;out.roundShape=snapshot.shape;out.roundRow=snapshot.sceneryRow;
    return snapshot.collider&&contact_round_snapshot::prepare(snapshot,originNative,units,out.ellipsoid);
}
// A terrain patch is prepared once for a coverage region, not during wrist IK.
// The caller caches it until a resource/LOD/attribute identity or region changes.
inline bool terrain(contact_terrain_snapshot::Read read,void *reader,uintptr_t manager,
                    const contact_terrain_snapshot::Layout &layout,uint32_t flags,
                    uint64_t id,const float world[16],V originNative,float units,
                    int minX,int minY,int maxX,int maxY,Surface &out){
    out=contact_scene::Surface();if(!id||!world||!std::isfinite(units)||units<=0||minX>maxX||minY>maxY||
       minX<-16384||maxX>16383||minY<-32768||maxY>32767||
       uint64_t(maxX-minX+1)*uint64_t(maxY-minY+1)>4096)return false;
    std::vector<Triangle> triangles;
    struct Key{int x,y,lod;unsigned half;};std::vector<Key> seen;
    for(int y=minY;y<=maxY;++y)for(int x=minX;x<=maxX;++x)for(unsigned half=0;half<2;++half){
        const uint32_t triangleId=uint32_t(uint16_t(y))<<16|uint32_t(x+0x4000)<<1|half;
        contact_terrain_snapshot::Triangle t;
        if(contact_terrain_snapshot::load(read,reader,manager,layout,triangleId,flags,t)!=contact_terrain_snapshot::Status::Ok)return false;
        bool duplicate=false;for(const auto &k:seen)if(k.x==t.gridX&&k.y==t.gridY&&k.lod==t.lod&&k.half==t.half){duplicate=true;break;}
        if(duplicate)continue;seen.push_back({t.gridX,t.gridY,t.lod,t.half});
        triangles.push_back({worldPoint(t.vertex[0],world,originNative,units),worldPoint(t.vertex[1],world,originNative,units),worldPoint(t.vertex[2],world,originNative,units)});
    }
    if(triangles.empty())return false;out.id=id;out.form=Form::Mesh;
    return out.mesh.build(triangles.data(),unsigned(triangles.size()));
}
}
