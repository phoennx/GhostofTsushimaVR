// C++17, no runtime or graphics device required.
#include "../mod/src/activity_ui.h"
#include <cstdio>
#include <initializer_list>
#include <limits>

namespace {
using namespace activity_ui;
using afwm::Anc;
using afwm::Pose;
constexpr float rad = .01745329252f;
constexpr float wide = 16.f / 9.f;
int checks = 0, failures = 0;
void check(bool ok, const char *what, int line) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL activity_ui_test.cpp:%d %s\n", line, what); }
}
#define VERIFY(x) check((x), #x, __LINE__)

struct V {
    float x, y, z;
    V operator+(V b) const { return {x+b.x,y+b.y,z+b.z}; }
    V operator-(V b) const { return {x-b.x,y-b.y,z-b.z}; }
    V operator*(float s) const { return {s*x,s*y,s*z}; }
    float dot(V b) const { return x*b.x+y*b.y+z*b.z; }
};
V vec(const float *p) { return {p[0],p[1],p[2]}; }
bool near(float a, float b) { return std::fabs(a-b)<.0002f; }
bool near(V a,V b) { return near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z); }
V yaw(V v,float deg) {
    const float c=std::cos(deg*rad), s=std::sin(deg*rad);
    return {c*v.x+s*v.z,v.y,-s*v.x+c*v.z};
}
V pitch(V v,float deg) {
    const float c=std::cos(deg*rad), s=std::sin(deg*rad);
    return {v.x,c*v.y-s*v.z,s*v.y+c*v.z};
}
Pose head(V p,float turn=0,float tilt=0) {
    const float y=turn*rad*.5f, x=tilt*rad*.5f;
    return {{std::cos(y)*std::sin(x),std::sin(y)*std::cos(x),
             -std::sin(y)*std::sin(x),std::cos(y)*std::cos(x)},{p.x,p.y,p.z}};
}
// At zero yaw, XR right, up and back map to game -Y, +Z and -X.
Anc anchor(float deg=0,V origin={0,0,0},float scale=100) {
    const float c=scale*std::cos(deg*rad), s=scale*std::sin(deg*rad);
    return {{origin.x,origin.y,origin.z},{s,0,-c, -c,0,-s, 0,scale,0},true};
}
View camera(float deg=0,float elevation=0,float fov=90) {
    const float c=std::cos(deg*rad), s=std::sin(deg*rad);
    const float a=std::cos(elevation*rad), b=std::sin(elevation*rad);
    return {{a*c,a*s,b},{-b*c,-b*s,a},fov*rad};
}
// Sample the actual quad at normalized screen coordinates, with +Y up.
V at(const Canvas& panel,float x=0,float y=0) {
    float r[3][3];
    afwm::qmat(panel.pose.q,r);
    return vec(panel.pose.p)+V{r[0][0],r[1][0],r[2][0]}*(panel.width*x*.5f)
                            +V{r[0][1],r[1][1],r[2][1]}*(panel.height*y*.5f);
}
bool same(const Canvas& a,const Canvas& b) {
    return near(at(a),at(b)) && near(at(a,1,0),at(b,1,0)) && near(at(a,0,1),at(b,0,1));
}

void targeting() {
    const Pose start=head({.17f,1.54f,-.11f},22);
    const V eye=vec(start.p);
    Canvas panel;
    VERIFY(project(camera(),anchor(),start.p,wide,panel));
    VERIFY(near(at(panel),eye+V{0,0,-8}));
    VERIFY(near(at(panel,1,1),eye+V{8*wide,8,-8}));
    VERIFY(near(panel.width/panel.height,wide));

    // One scenery point. The game moves its text across the texture as the
    // camera turns. The ray through the drawn text must still hit that point.
    const V target{1,-.18f,.14f};
    const V ray{-target.y,target.z,-target.x};
    for(float aspect : {1.f,4.f/3,wide,21.f/9}) {
        Lock lock;
        Context ctx{1,3,4,5,Haiku};
        for(float turn : {0.f,-28.f,16.f,5.f}) {
            const auto view=camera(turn,turn*.55f,76);
            const Pose live=ctx.frame==1 ? start : head({-.27f,1.32f,.4f},61,-15);
            VERIFY(lock.canvas(ctx,live,anchor(),view,aspect,2,60,7,panel));
            const V right{std::sin(turn*rad),-std::cos(turn*rad),0};
            const float depth=target.dot(vec(view.forward));
            const float half=std::tan(view.vertical*.5f)*depth;
            const float x=target.dot(right)/(half*aspect), y=target.dot(vec(view.up))/half;
            VERIFY(std::fabs(x)<1 && std::fabs(y)<1);
            VERIFY(near((at(panel,x,y)-eye)*(depth/8),ray));
            VERIFY(near(panel.width/panel.height,aspect));
            ++ctx.frame;
        }
    }
    // Projection must use the inverse of the room basis even at non-default scale.
    VERIFY(project(camera(37),anchor(37,{25,-4,92},63),start.p,1,panel));
    VERIFY(near(at(panel,1,1),eye+V{8,8,-8}));
    for(float turn : {-180.f,-90.f,90.f,180.f}) {
        VERIFY(project(camera(turn),anchor(),start.p,1,panel));
        VERIFY(near(at(panel,1,1),eye+yaw({8,8,-8},turn)));
    }
}

void locking() {
    const Pose first=head({.02f,1.67f,-.06f},35,24), moved=head({-.25f,1.55f,.12f},-37,-10);
    Canvas original, shifted, now;
    VERIFY(place(first,2,90,10,wide,original));
    VERIFY(near(original.width,4) && near(original.height,4/wide));
    VERIFY(near(at(original),vec(first.p)+yaw({0,-2*std::tan(10*rad),-2},35)));
    VERIFY(near(at(original,0,1)-at(original),V{0,2/wide,0}));
    VERIFY(place(head(vec(first.p),35,90),2,90,10,wide,now) && same(now,original));
    VERIFY(place(moved,2,90,10,wide,shifted) && !same(shifted,original));

    const Context entry{100,11,8,9,Spring};
    auto render=[&](Lock& lock,Context id,const Pose& user,const Anc& map) {
        return lock.canvas(id,user,map,camera(-60,17),wide,2,90,10,now);
    };
    Lock held;
    VERIFY(render(held,entry,first,anchor()) && same(now,original));
    Context next=entry; next.frame+=4;
    VERIFY(render(held,next,moved,anchor()) && same(now,original));
    // A recenter, level change, new tracking space or five missed frames
    // must independently re-place the spring choices from the current head.
    for(int change=0;change<4;++change) {
        Lock lock=held;
        Context id=next; ++id.frame;
        if(change==0)++id.recenter;
        if(change==1)++id.epoch;
        if(change==2)++id.origin;
        if(change==3)id.frame+=4;
        VERIFY(render(lock,id,moved,anchor()) && same(now,shifted));
    }
    // The spring is fixed in OpenXR LOCAL. Body animation, camera pans,
    // full camera cuts and a temporarily absent map must all leave the
    // panel at its entry position and orientation, including its corners.
    for(int i=0;i<48;++i) {
        ++next.frame;
        const auto map=i%7==3 ? Anc{} : anchor(25.f+i*4,{10.f+i*6,20.f+i,5.f-i});
        const auto view=camera(-35.f+i*3,i*.7f-17,20.f+i);
        VERIFY(held.canvas(next,moved,map,view,wide,2,90,10,now) && same(now,original));
    }
    ++next.frame;
    VERIFY(render(held,next,moved,anchor(0,{110,0,0})) && same(now,original));
    held.clear();
    VERIFY(render(held,next,moved,{}) && same(now,shifted));
    ++next.frame;
    VERIFY(render(held,next,first,anchor(-130,{-210,50,-9})) && same(now,shifted));
    next.kind=Off;
    VERIFY(!render(held,next,first,anchor()));
    next.kind=Spring;
    VERIFY(render(held,next,first,anchor()) && same(now,original));
    next.origin=UINT32_MAX;
    VERIFY(!render(held,next,moved,anchor()));
    next.origin=entry.origin;
    VERIFY(render(held,next,moved,anchor()) && same(now,shifted));
    // Bad camera data falls back to a level panel at the new activity entry.
    next.kind=Haiku;
    VERIFY(held.canvas(next,first,anchor(),{},wide,2,90,10,now) && same(now,original));
    ++next.frame;
    VERIFY(held.canvas(next,moved,{},camera(),wide,2,90,10,now) && same(now,original));

    ++next.frame;
    VERIFY(held.canvas(next,moved,anchor(),camera(31,10),wide,2,90,10,now));
    Canvas prior=now; ++next.frame;
    VERIFY(held.canvas(next,moved,{},camera(31,10),wide,2,90,10,now) && same(now,prior));
    ++next.frame;
    VERIFY(held.canvas(next,moved,anchor(),{},wide,2,90,10,now) && same(now,prior));

    // A haiku still uses the world basis. Translating and rotating the game
    // camera anchor must transform its scenery panel in the opposite direction.
    held.clear(); ++next.frame;
    VERIFY(held.canvas(next,first,anchor(),camera(),wide,2,90,10,prior));
    ++next.frame;
    VERIFY(held.canvas(next,moved,anchor(25,{10,20,5}),camera(),wide,2,90,10,now));
    for(float x : {-1.f,1.f}) {
        VERIFY(near(at(now,x,1),yaw(at(prior,x,1)-V{-.2f,.05f,-.1f},-25)));
    }
    ++next.frame;
    VERIFY(held.canvas(next,moved,anchor(0,{110,0,0}),camera(),wide,2,90,10,now));
    VERIFY(near(at(now),vec(moved.p)+V{0,0,-8}));

    // Same-frame stereo repeats and frame counter rollover are continuous.
    // Tracking loss clears the lock even when the next pose is one frame away.
    next={UINT32_MAX,11,8,9,Spring};
    VERIFY(render(held,next,first,anchor()) && same(now,original));
    VERIFY(render(held,next,moved,anchor()) && same(now,original));
    next.frame=0;
    VERIFY(render(held,next,moved,anchor()) && same(now,original));
    VERIFY(!render(held,next,{},anchor()));
    ++next.frame;
    VERIFY(render(held,next,moved,anchor()) && same(now,shifted));
    held.clear();
    VERIFY(render(held,next,first,anchor()) && same(now,original));
}

void publication() {
    Canvas source;
    const auto a=anchor(-12,{100,200,300}), b=anchor(28,{130,155,310});
    const auto raw=head({.05f,1.6f,-.03f},34), published=head({-.2f,1.8f,.09f},0,-23);
    VERIFY(project(camera(17,13),a,raw.p,wide,source));
    for(bool afw : {false,true}) {
        Canvas drawn=source;
        VERIFY(toScene(source,a,b,raw,afw?published:raw,drawn.pose));
        // Independent reference in room coordinates. Check all corners as
        // well as the center so missing a rotation of the axes is visible.
        for(float x : {-1.f,0.f,1.f})for(float y : {-1.f,0.f,1.f}) {
            const V original=yaw(at(source,x,y),-12);
            const V native=yaw(original-V{.45f,.10f,-.30f},-28);
            const V expected=afw ? vec(published.p)+pitch(yaw(native-vec(raw.p),-34),-23) : native;
            VERIFY(near(at(drawn,x,y),expected));
        }
    }
}

void lifetime() {
    VERIFY(choose(false,true,true)==Off && choose(true,false,false)==Off);
    VERIFY(choose(true,true,true)==Haiku && choose(true,false,true)==Spring);
    VERIFY(current(13,10) && current(10,13) && !current(10,14) && !current(14,10));
    VERIFY(current(1,UINT32_MAX) && !current(2,UINT32_MAX-1));
    const uint64_t mark=(uint64_t(500)<<32)|71;
    VERIFY(question(mark,71,500) && question(mark,73,620));
    VERIFY(!question(mark,74,501) && !question(mark,72,621));
    VERIFY(!question(0,0,0) && !question(mark,70,501) && !question(mark,71,499));
    const uint64_t wrap=(uint64_t(UINT32_MAX-59)<<32)|UINT32_MAX;
    VERIFY(question(wrap,1,60) && !question(wrap,1,61) && !question(wrap,2,60));
}

void invalid() {
    Canvas out;
    const Pose valid=head({0,1.6f,0});
    const float nan=std::numeric_limits<float>::quiet_NaN();
    Pose bad=valid; bad.q[3]=2;
    Pose corrupt=valid; corrupt.p[0]=nan;
    VERIFY(!usable({}) && !usable(bad) && !usable(corrupt));
    VERIFY(!place(bad,2,60,0,wide,out) && !place(valid,.3f,60,0,wide,out));
    VERIFY(!place(valid,2,170,0,wide,out) && !place(valid,2,60,nan,wide,out));
    View parallel=camera(); parallel.up[0]=1; parallel.up[2]=0;
    VERIFY(!project(parallel,anchor(),valid.p,wide,out));
    VERIFY(!project(camera(0,0,0),anchor(),valid.p,wide,out));
    VERIFY(!project(camera(nan),anchor(),valid.p,wide,out));
    for(float aspect : {0.f,5.f,nan}) {
        VERIFY(!project(camera(),anchor(),valid.p,aspect,out));
        VERIFY(!place(valid,2,60,0,aspect,out));
    }
    Canvas source;
    VERIFY(place(valid,2,60,0,wide,source));
    Anc mirror=anchor(), shear=anchor();
    mirror.L[2]*=-1; shear.L[1]=30;
    for(Anc a : {Anc{},anchor(0,{},0),mirror,shear}) {
        VERIFY(!project(camera(),a,valid.p,wide,out));
        VERIFY(!toScene(source,a,anchor(),valid,valid,out.pose));
        VERIFY(!toScene(source,anchor(),a,valid,valid,out.pose));
    }
    VERIFY(!toScene(source,anchor(),anchor(),bad,valid,out.pose));
    VERIFY(!toScene(source,anchor(),anchor(),valid,corrupt,out.pose));
    VERIFY(!toScene(source,anchor(),anchor(0,{nan,0,0}),valid,valid,out.pose));
    VERIFY(!toScene({},anchor(),anchor(),valid,valid,out.pose));
    Lock lock;
    VERIFY(!lock.canvas({3,1,2,3,Spring},corrupt,anchor(),camera(),wide,2,60,0,out));
}
} // namespace

int main() {
    targeting();
    locking();
    publication();
    lifetime();
    invalid();
    std::printf("activity_ui_test: %d/%d passed\n",checks-failures,checks);
    return failures ? 1 : 0;
}
