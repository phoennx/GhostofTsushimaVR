// Portable AFW capture and RGB-only lighting regression. No XR runtime.
#include "../mod/src/afwseed.h"
#include "afw_capture_tail.h"
#include <cstdio>
#include <limits>

using namespace afwref;
using afw_surface::Pair;
static int failures=0;
static void check(bool ok,const char* what) {
    if(!ok){++failures;std::printf("FAIL %s\n",what);}
}
static Pair rig() {
    Pair p{};
    p.tip[3]=1;
    p.j[0].h[3]=11.f;
    auto place=[&](int i,float x,float dx) {
        auto& j=p.j[i];j.q[3]=j.f[3]=1;
        j.f[0]=x;j.h[0]=x+dx;j.h[2]=j.f[2]=-.5f;
    };
    place(0,0,.0625f);place(4,-.25f,.125f);place(2,0,-.0625f);
    place(3,-.125f,.03125f);p.tip[0]=.375f;p.tip[2]=-.5f;
    return p;
}
static void tails() {
    using namespace afwcap;
    constexpr int n=2;
    std::vector<CapRef> refs(n);
    for(auto& r:refs){r.W=3;r.H=2;r.hasB=1;r.reserved[0]=3;}
    refs[0].fmt=28;refs[1].fmt=10;
    const size_t start=7;
    std::vector<uint8_t> bytes(start+6*(4+8));
    auto append=[&](const auto& obj) {
        const auto* b=reinterpret_cast<const uint8_t*>(&obj);
        bytes.insert(bytes.end(),b,b+sizeof obj);
    };
    auto read=[&](){return readTail(bytes,start,refs);};
    check(read().records.empty(),"no trailer");
    CapTrailer rc{};std::memcpy(rc.magic,"GVCAPRC2",8);rc.nRef=n;rc.ver=1;
    append(rc);
    CapRefX x{};append(x);x.gripMask=3;x.reserved[3]=1;append(x);
    auto legacy=read();
    check(legacy.records.size()==n && legacy.records[1].reserved[3] && legacy.material.empty(),"legacy grips and still state");
    const size_t tailAt=bytes.size();
    CapMaterial h{};std::memcpy(h.magic,"GVAFWS01",8);h.nRef=n;h.pairBytes=sizeof(Pair);
    append(h);append(Pair{});append(rig());
    auto full=read();
    Pair out{};
    auto valid=[&](const char* age=nullptr){return restoreMaterial(full,1,refs[1],age,out);};
    check(full.records.size()==n && full.material.size()==n && valid() && out.j[0].h[3]==11,"matching RC2 and material records");
    check(!restoreMaterial(full,0,refs[0],nullptr,out) && out.tip[3]==0,"missing rig clears previous state");
    auto& p=full.material.at(1);
    for(float bad:{0.f,-1.f,50.001f,1000.f,std::numeric_limits<float>::quiet_NaN()}) {
        p.j[0].h[3]=bad;check(!valid(),"missing, reversed or expired timestamp");
    }
    p.j[0].h[3]=0;
    check(valid("33.33") && out.j[0].h[3]>33.f && !valid("33ms") && !valid("nan"),"explicit diagnostic age");
    p=rig();p.j[0].h[3]=50;p.tip[3]=3;
    check(valid(),"upper timing boundaries");
    for(float bad:{0.f,-1.f,2.1f,4.f}){p.tip[3]=bad;check(!valid(),"frame age");}
    p={};p.j[0].h[3]=11;p.tip[3]=1;
    check(!valid(),"clocks without matching joints");
    p=rig();p.j[0].f[3]=0;
    check(valid(),"timing independent of left hand");
    p.j[2].q[3]=std::numeric_limits<float>::infinity();
    check(!valid(),"invalid joint");
    p=rig();refs[1].reserved[1]=1;
    check(!valid(),"independent native layer");
    refs[1].reserved[1]=0;
    bytes.push_back(0x77);
    check(read().material.size()==n,"forward-compatible tail");
    bytes.pop_back();
    for(int field:{0,8,12}) {
        bytes[tailAt+field]^=1;
        auto bad=read();
        check(bad.records.size()==n && bad.material.empty(),"invalid optional header preserves RC2");
        bytes[tailAt+field]^=1;
    }
    bytes.pop_back();
    check(read().records.size()==n && read().material.empty(),"short optional tail preserves RC2");
    bytes.resize(tailAt-1);
    check(read().records.empty(),"short RC2");
    refs[1].W=refs[1].H=UINT32_MAX;
    check(read().records.empty(),"oversized display");
}
static void mirror() {
    constexpr int W=64,N=W*W;
    constexpr float nearM=.1f,z=.5f;
    auto depth=[](u32 bits,float meters=.5f){return (asU(nearM/meters)&~63u)|bits;};
    std::vector<u32> da(N),db(N);
    std::vector<float> ca(3*N),cb(3*N);
    for(int i=0;i<N;++i){ca[3*i]=1;cb[3*i+1]=1;}
    Src a{{W,W,ca.data()},{W,W,da.data()}},b{{W,W,cb.data()},{W,W,db.data()}};
    float kk[88]{};
    for(int i=0;i<3;++i) {
        float* p=kk+i*20;
        p[3]=nearM;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    for(int i=60;i<68;++i)kk[i]=W;
    kk[70]=kk[75]=kk[78]=1;
    K k{kk};
    afwseed::SrcCam f{&a,CA_,W,W,nearM,true,.6f},h{&b,CB_,W,W,nearM,true,.6f};
    afwseed::Cand c{};c.ok=true;c.su={.5f,.5f};c.err=0;c.sz=z;
    Pair p=rig();
    auto plane=[&](u32 bits) {
        c.fg=(bits&32u)!=0;
        std::fill(da.begin(),da.end(),depth(bits));db=da;
    };
    f2 uv{};float strength=0;
    auto lit=[&](bool still=false,bool tracked=false){return afwseed::lighting(k,f,h,c,p,still,tracked,uv,strength);};
    auto tilt=[&](int joint,int axis,float turn) {
        float* q=p.j[joint].q;
        q[0]=q[1]=q[2]=0;q[axis]=sqrtf(turn);q[3]=sqrtf(1-turn);
    };
    auto close=[](float a,float b){return fabsf(a-b)<1e-5f;};
    plane(32);
    check(lit() && uv.x==.5f && !lit(true),"still armor and both-hands idle");
    c.err=.351f;check(!lit(),"poor fresh reprojection");c.err=0;
    const int center=(W/2)*W+W/2;
    db[center+W]=depth(32,.6f);
    check(!lit(),"all four neighbors on armor");
    plane(33);check(!lit(),"covered armor");
    plane(48);check(lit() && uv.x==.5625f,"moving hand carries only the lighting");
    p.j[1]=p.j[0];p.j[5]=p.j[4];check(!lit(),"ambiguous arm");
    p=rig();p.j[0].f[3]=0;
    check(lit() && uv.x==.4375f,"moving chest with invalid hand");
    p=rig();tilt(0,2,.0007f);
    check(lit() && strength==1,"low angular motion");
    tilt(0,2,.00116f);check(lit() && close(strength,.5f),"armor mid-fade");
    tilt(0,2,.00159f);check(lit() && strength>0 && strength<.001f,"armor fade approaches zero");
    tilt(0,2,.00161f);check(!lit(),"armor rotation guard");
    // The carried point can remain visible while the unmoved comparison
    // approaches or crosses the held camera. Never project that point.
    p=rig();
    for(float dist:{.026f,.024f,0.f,-.01f}) {
        kk[22]=-z+dist;p.j[0].h[2]=kk[22]-z;
        check(lit()==(dist>=.025f),"unmoved sample must be in front");
    }
    kk[22]=0;
    p=rig();db[center+4]=depth(48,.501f);
    check(!lit(),"unmoved surface fits better");
    plane(0);
    check(lit(true) && uv.x==.53125f && strength==1,"still unmarked attachment");
    tilt(3,2,.0000055f);check(lit(true) && close(strength,.9375f),"soft stationary-angle transition");
    tilt(3,2,.0003f);check(lit(true) && close(strength,.875f),"turning attachment with steady hands");
    tilt(3,2,.0052f);check(lit() && close(strength,.675f) && uv.y<.49f,"attachment mid-fade and tilted UV");
    // A tilt out of the image plane moves both the UV and the tested depth.
    tilt(3,1,.0052f);
    check(!lit(),"tilted attachment rejects the previous flat depth");
    const float dz=.25f*p.j[3].q[1]*p.j[3].q[3];
    std::fill(db.begin(),db.end(),depth(0,z+dz));
    check(lit() && close(strength,.675f) && uv.x<.53125f,"tilted attachment matches new depth");
    p=rig();plane(0);
    p.j[3].f[3]=0;check(!lit(),"unmarked world");
    p=rig();plane(19);check(lit(),"moving attachment with low coverage");
    db[center+2+W]=depth(0,.7f);check(lit(),"three supported attachment neighbors");
    db[center+2-W]=depth(0,.7f);check(!lit(),"two unsupported neighbors");
    plane(16);db[center+2-1]=depth(32);check(!lit(),"mixed neighboring ownership");
    plane(16);h.jitter={1.f/W,0};db[center+3]=depth(16,.6f);
    check(!lit(),"held subpixel phase affects depth lookup");
    h.jitter={};plane(20);check(!lit(),"high attachment coverage");
    plane(16);c.su.x=.25f;check(!lit(),"outside attachment segment");c.su.x=.5f;

    // Near the guard the old 4.5 percent cutoff split continuous steel.
    // Only track an opaque moving blade with agreeing depth and ownership.
    auto guard=[&](float along=.041f,float z0=.25f,u32 bits=16u) {
        p=rig();c.fg=false;c.sz=z0;
        p.j[3].f[0]=-.5f*along;p.j[3].h[0]=p.j[3].f[0]+.03125f;
        p.tip[0]=p.j[3].f[0]+.5f;
        p.j[3].f[2]=p.j[3].h[2]=p.tip[2]=-z0;
        std::fill(da.begin(),da.end(),depth(bits,z0));db=da;
    };
    guard();check(lit() && close(strength,.875f) && close(uv.x,.5625f),"moving blade at guard");
    check(lit(true) && strength<=1.f,"bounded attachment highlight");
    check(!lit(false,true),"tracked still area at guard");
    guard(-.02f);check(!lit(),"hilt remains outside blade");
    guard(.041f,.59f);check(!lit(),"distant blade at guard");
    guard();p.j[3].f[1]=p.tip[1]=.048f;check(!lit(),"off-axis material");
    for(float age:{0.f,-1.f,51.f}) {
        guard();p.j[0].h[3]=age;check(!lit(),"stale or unavailable guard attachment");
    }
    guard();p.j[1].h[3]=1;check(!lit(),"animation over guard attachment");
    guard();kk[75]=0;check(!lit(),"unavailable transparent coverage");kk[75]=1;
    for(u32 bits:{0u,17u,32u,48u}) {
        guard(.041f,.25f,bits);check(!lit(),"fresh guard ownership");
        guard();db[center+4]=depth(bits,.25f);check(!lit(),"held guard ownership");
        for(int d:{-1,1,-W,W}) {
            guard();db[center+4+d]=depth(bits,.25f);check(!lit(),"guard ring ownership");
        }
    }
    guard();db[center+4+W]=depth(16,.36f);check(!lit(),"guard depth step");
    p=rig();c.sz=z;plane(16);

    afwseed::SCfg cfg;
    cfg.heldMoveBit=true;cfg.movingHandsOwn=false;cfg.freshFirst=true;
    cfg.material=&p;cfg.surfaceAgeMs=p.j[0].h[3];
    afwseed::GripT grips;grips.mask=3;
    for(auto& q:grips.q)q[3]=1;
    auto compose=[&](bool enabled) {
        cfg.ownership=enabled?8:0;
        afwseed::SStats st;Out out;
        afwseed::warpS(kk,a,b,true,true,cfg,out,st,nullptr,0,&grips);
        check((st.relit>0)==enabled,"composition activation");
        return out;
    };
    for(bool still:{false,true}) {
        plane(0);cfg.handsStill=still;
        const Out original=compose(false),corrected=compose(true);
        check(original.d==corrected.d && original.src==corrected.src,"RGB only");
        check(original.c[center*3]==1 && corrected.c[center*3+1]==(still?1.f:.875f),"attachment color weight");
    }
    tilt(3,2,.0052f);
    for(bool still:{false,true}) {
        cfg.handsStill=still;
        const Out original=compose(false),corrected=compose(true);
        check(original.d==corrected.d && original.src==corrected.src,"tilted motion preserves depth and class");
        check(close(corrected.c[center*3],.325f) && close(corrected.c[center*3+1],.675f),"tilted RGB mix");
    }
}
static void unmarked() {
    // The held eye sees a surface at the same depth as the tracked segment.
    // A stripe two pixels to the right makes spurious UV changes observable.
    constexpr int W=256,H=80,N=W*H,mid=(H/2)*W+W/2;
    constexpr float nearM=.1f;
    constexpr int wide=(W+32)/64;
    float kk[88]{};
    for(int i=0;i<3;++i) {
        float* p=kk+i*20;
        p[3]=nearM;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    for(int i=60;i<68;i+=2){kk[i]=W;kk[i+1]=H;}
    kk[70]=kk[75]=kk[78]=1;
    K k{kk};
    std::vector<u32> da(N),db(N);
    std::vector<float> ca(3*N),cb(3*N);
    for(int i=0;i<N;++i)cb[3*i+1]=i%W>=W/2+2?1.f:0.f;
    Src a{{W,H,ca.data()},{W,H,da.data()}},b{{W,H,cb.data()},{W,H,db.data()}};
    afwseed::SrcCam f{&a,CA_,W,H,nearM,true,.6f},h{&b,CB_,W,H,nearM,true,.6f};
    afwseed::Cand c{};c.ok=true;c.su={.5f,.5f};c.err=0;c.sz=.5f;
    Pair p=rig();
    auto shift=[&](float px){p.j[3].h[0]=p.j[3].f[0]+px/W;};
    shift(2);
    f2 uv{};float strength=0;
    auto lit=[&](bool tracked=true){return afwseed::lighting(k,f,h,c,p,false,tracked,uv,strength);};
    auto wall=[&](float slope) {
        for(int y=0;y<H;++y)for(int x=0;x<W;++x)
            da[y*W+x]=db[y*W+x]=asU(.2f*(1.f+slope*((x-W/2)-.5f*(y-H/2))))&~63u;
    };
    afwseed::SCfg cfg;
    cfg.heldMoveBit=true;cfg.material=&p;cfg.surfaceAgeMs=p.j[0].h[3];
    afwseed::GripT grips;grips.mask=3;
    for(auto& q:grips.q)q[3]=1;
    auto compose=[&](bool enabled) {
        cfg.ownership=enabled?8:0;
        afwseed::SStats st;Out out;
        afwseed::warpS(kk,a,b,true,true,cfg,out,st,nullptr,0,&grips);
        return out;
    };
    for(float slope:{0.f,.002f,-.002f}) {
        wall(slope);
        check(lit(false) && !lit(),"coplanar unmarked world remains static");
        const Out before=compose(false),after=compose(true);
        check(before.src[mid]==1 && before.c==after.c,"flat or angled wall retains held color");
    }
    wall(0);
    for(int i=mid+wide*W-W/2;i<N;++i)db[i]=asU(.1f)&~63u;
    const Out before=compose(false),after=compose(true);
    check(before.src[mid]==1 && before.d==after.d && before.src==after.src,"stationary class and depth");
    check(before.c[mid*3+1]==0 && fabsf(after.c[mid*3+1]-.875f)<.0001f,"sub-threshold motion corrects the stripe");
    check(lit() && strength==.875f,"supported stationary attachment");
    db[mid+2]|=16;check(!lit(),"held motion flag veto");db[mid+2]&=~16u;
    p.j[3].f[1]=p.j[3].h[1]=p.tip[1]=.037f;
    check(lit(false) && !lit(),"narrower radius for unmarked history");
    p=rig();
    shift(.20f);check(!lit(),"unobservable correction");
    shift(.5f);check(lit() && strength>0 && strength<.1f,"partial subpixel support");
    shift(6.f);check(lit() && strength==.875f,"maximum full support");
    shift(8.f);check(lit() && strength>0 && strength<.4f,"partial long shift");
    shift(9.1f);check(!lit(),"motion outside still band");
    shift(2.f);wall(0);
    kk[20]=-.48f;
    check(!lit(),"plane near right boundary");
    db[mid+124-wide]=asU(.1f)&~63u;
    check(lit(),"right boundary tests inward depth");
}
int main() {
    tails();
    mirror();
    unmarked();
    std::printf("AFW material capture and lighting %s (%d failed)\n",failures?"FAIL":"PASS",failures);
    return failures?1:0;
}
