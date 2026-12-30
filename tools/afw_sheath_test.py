"""Exercise actual AFW pose publication, room conversion and host pairing offline."""
from pathlib import Path
import argparse
import subprocess

root=Path(__file__).resolve().parents[1]
inc=root/'mod/src'
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--output',type=Path,default=root/'build/afw-sheath-check')
args=p.parse_args()
args.output.mkdir(exist_ok=True,parents=True)
compiler=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler

def between(text,begin,end):
    i=text.index(begin)
    return text[i:text.index(end,i)]

game=(inc/'gotvr.cpp').read_text()
host=(inc/'host.cpp').read_text()
assert 'exitHave || replayRepair ? nullptr : &jobSword' in game
ring=between(game,'namespace afwgrip {','namespace afwanc {')
world=between(game,'static uintptr_t afwHiltSurface(', '    // World matrices above are gameplay;')+'}\n'
grips=between(host,'namespace afw { struct Grips','namespace r3m {')
pair=between(host,'static u64 nGrip = 0, nNoGrip = 0;', '}   // namespace r3m')

cpp=r'''
#include <atomic>
#include <cassert>
#include <cstdio>
#include <limits>
#include "afw_surface.h"
#include "afw_grip_quiet.h"
#include "afw_shader_variant.h"
#include "contact_items.h"
#include "katana_gadget.h"
#include "sword.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
constexpr int JOINT_CAP=655;
static int parents[JOINT_CAP]{};
static std::atomic<u64> rigEpoch{23},g_simTicks{52};
static std::atomic<int> armsReady{1},g_afw{1},parState{1},g_cineCur{0},g_gameCamView{0},gameDrawn{0},g_katanaOnHip{1};
static katana_gadget::Shared katanaShared;
static std::atomic<int> homeOk{0};
static fing::Aff homeX{};
static float g_nativeUnitsPerM=100;
alignas(16) static u8 storage[0x280]{};
static u8* node=storage;
static u8* heroPtr(){return storage;}
static avatar_rig::Owner rigOwner(u8* n,int cnt){return {uintptr_t(n),rigEpoch.load(),cnt};}
struct SwordPoseInput {
    struct {
        int state=sword::S_SHEATHED,blade=592,joint=591,gameBlade=637;
        bool looseBlade=false,carrySheath=false;
        avatar_rig::Owner owner=rigOwner(node,655);
    } value;
    int index=1;
};
struct HidePub {int n=0,idx[3]{592},target=0;};
struct Arm {int hand,el,clav,sh;};
static Arm armsD[2]={{10,11,12,13},{20,21,22,23}};
namespace wipe {
struct SteelAnchor {
    u64 rig=23;int root=637;
    bool sample(const float*,int,float,float* guard,float* tip) const {
        const float a[3]={10,20,30},b[3]={10,20,110};
        memcpy(guard,a,12);memcpy(tip,b,12);return true;
    }
};
}
static void observeWipeArm(u8*,const float*,int,u32,u32,int64_t,const wipe::SteelAnchor*){}
''' + ring + world + r'''
struct Shown {
    GvSurface surface{};
    u32 imgFrame{},imgFlags=GV_SLOT_CUT_VALID,epoch=9,gripOk=3,localOrigin=7;
    bool ancOk=true,handsStill=false;
    u64 guideCutSerial=43;
    GvPose raw{{0,0,0,1},{}},grip[2]{raw,raw};
};
''' + grips + '\nnamespace r3m { static int lastReason=afwm::kMatrix;\n' + pair + r'''
}
static float matrices[16*(JOINT_CAP+1)]{},pose[16*JOINT_CAP]{};
static float* mesh=pose+16*592;
static void rotate(float* m,float t){
    m[0]=1;m[5]=cosf(t);m[6]=sinf(t);m[9]=-m[6];m[10]=m[5];m[15]=1;
}
static Shown frame(u32 id,float units,float t,const SwordPoseInput* owner,const wipe::SteelAnchor* steel=nullptr,
                   const HidePub& hide={},int64_t time=5000){
    Shown a;a.imgFrame=id;
    rotate(mesh,t);mesh[12]=17+15*t;mesh[13]=42;mesh[14]=-28;
    afwgrip::note(id,3,a.grip,false);
    worldFromPose(node,pose,655,hide,id,a.epoch,time,steel,owner);
    afwgrip::G g;
    assert(afwgrip::get(id,g));
    struct Anchor{u32 frame;bool ok;float o[3],L[9];};
    const auto local=fing::fromPose(reinterpret_cast<float*>(node+0x150));
    Anchor anchor{id,true,{},{}};
    for(int i=0;i<3;i++)anchor.o[i]=local.t[i];
    for(int i=0;i<9;i++)anchor.L[i]=units*local.R[i];
    a.surface=afw_surface::local(g.surface,anchor);
    a.surface.renderUs=100000u+14000u*id;
    return a;
}
static afw::Grips make(const Shown& a,const Shown& b){
    afw::Grips g;
    auto f=a.raw,h=b.raw;
    // Distinct rebases in addition to the two rendered grip orientations.
    h.q[1]=sinf(.007f);h.q[3]=cosf(.007f);f.p[1]+=.01f;
    r3m::grips(a,f,b,h,g,false);
    return g;
}
static unsigned rejects=0;
static void absent(const Shown& a,const Shown& b){
    auto g=make(a,b);
    assert(g.material.j[3].h[3]==0 && g.material.j[3].f[3]==0);
    for(int k=0;k<3;k++)assert(g.material.tip[k]==0);
    ++rejects;
}
int main(){
    auto* W=matrices;memcpy(node+0x278,&W,sizeof W);
    rotate(reinterpret_cast<float*>(node+0x150),0);
    for(int i=0;i<655;++i)rotate(pose+16*i,0);
    parents[12]=parents[22]=2;parents[2]=-1;parents[592]=591;parents[591]=5;
    katana_gadget::Seen seen;seen.entity=0xabcd;seen.why=katana_gadget::Found;
    katanaShared.publish(seen,592,false,false,52);
    SwordPoseInput owner;
    const auto b=frame(1,100,0,&owner),a=frame(2,100,.04f,&owner);
    using namespace afw_surface;
    assert(a.surface.mask==(55u|SheathedHilt) && a.surface.root==b.surface.root && a.surface.root!=seen.entity);
    assert(fabsf(b.surface.pose[3].p[2]-(-28+6.68f)*.01f)<.00002f);
    assert(fabsf(b.surface.tip[2]-(-28-19.38f)*.01f)<.00002f);
    unsigned validPairs=0;
    for(float units:{50.f,100.f,200.f})for(int lag=1;lag<=3;lag++)for(int n=-8;n<=8;n++){
        auto held=frame(0u-lag,units,0,&owner);
        for(int f=1;f<lag;++f)frame(0u-lag+f,units,0,&owner);
        auto fresh=frame(0,units,.02f*n,&owner);
        fresh.imgFrame--;fresh.imgFlags|=GV_SLOT_AFW_SECOND;
        auto g=make(fresh,held);
        auto& j=g.material.j[3];
        assert(g.mask==3 && source(g.material,g.mask) && ready(g.material));
        assert(j.h[3]==1 && !j.f[3] && g.material.tip[3]==lag);
        assert(afw_shader::noBlade(true,g.mask,12,0,g.material.j[1].h[3],j.f[3]));
        assert(afw_shader::noBlade(true,g.mask,12,-1,g.material.j[1].h[3],j.f[3]));
        float d[3],r[3],p[3];
        for(int i=0;i<3;i++)d[i]=g.material.tip[i]-j.f[i];
        const float q[4]={0,sinf(.007f),0,cosf(.007f)};
        r3m::qrot(q,held.surface.tip,p);r3m::qrot(j.q,d,r);
        for(int i=0;i<3;i++)assert(fabsf(j.h[i]+r[i]-p[i])<.00002f);
        ++validPairs;
    }
    auto bad=b;
    bad.surface.root++;absent(a,bad);
    bad=b;bad.surface.root=0;absent(a,bad);
    bad=b;bad.surface.mask|=8;absent(a,bad);
    bad=b;bad.surface.mask|=NativePose;absent(a,bad);
    bad=b;bad.surface.tip[2]+=.008f;absent(a,bad);
    bad=b;bad.surface.pose[3].p[1]+=.26f;absent(a,bad);
    bad=b;bad.surface.pose[3].q[2]=.4f;absent(a,bad);
    bad=b;bad.surface.tip[1]=std::numeric_limits<float>::quiet_NaN();absent(a,bad);
    bad=b;bad.surface.mask&=~4u;absent(a,bad);
    bad=b;bad.gripOk=1;absent(a,bad);
    bad=b;bad.localOrigin++;absent(a,bad);
    bad=b;bad.guideCutSerial++;absent(a,bad);
    bad=b;bad.surface.epoch++;absent(a,bad);
    bad=b;bad.surface.rig++;absent(a,bad);
    bad=b;bad.surface.renderUs=0;absent(a,bad);
    bad=b;bad.surface.renderUs=a.surface.renderUs-50001;absent(a,bad);
    bad=b;bad.surface.renderUs=a.surface.renderUs;absent(a,bad);
    bad=b;bad.surface.renderUs=a.surface.renderUs+1;absent(a,bad);
    bad=b;bad.surface.frame=bad.imgFrame=UINT32_MAX-1;absent(a,bad);
    r3m::lastReason=-1;absent(a,b);r3m::lastReason=afwm::kMatrix;
    auto missing=[&](const SwordPoseInput* input){
        auto i=frame(3,100,0,input);
        assert(!(i.surface.mask&(SheathedHilt|8)));absent(i,a);
    };
    for(int state:{sword::S_DRAWN,sword::S_DRAWING,sword::S_SHEATHING}){
        auto changed=owner;changed.value.state=state;missing(&changed);
    }
    auto stale=owner;stale.index=-1;missing(&stale);
    stale=owner;stale.value.owner.epoch++;missing(&stale);
    stale=owner;stale.value.blade=637;missing(&stale);
    stale=owner;stale.value.carrySheath=true;missing(&stale);
    stale=owner;stale.value.looseBlade=true;missing(&stale);
    missing(nullptr);
    parents[592]=5;missing(&owner);parents[592]=591;
    parents[591]=7;missing(&owner);parents[591]=5;
    g_cineCur=1;missing(&owner);g_cineCur=0;
    g_gameCamView=1;missing(&owner);g_gameCamView=0;
    g_katanaOnHip=0;missing(&owner);g_katanaOnHip=1;
    gameDrawn=1;missing(&owner);gameDrawn=0;
    g_simTicks=56;missing(&owner);g_simTicks=52;
    katanaShared.publish(seen,637,false,false,52);missing(&owner);
    katanaShared.publish(seen,592,true,false,52);missing(&owner);
    katanaShared.publish(seen,592,false,true,52);missing(&owner);
    katanaShared.publish({},592,false,false,52);missing(&owner);
    katanaShared.publish(seen,592,false,false,52);
    HidePub hide;hide.n=1;
    auto unobserved=[&](const Shown& image){
        assert(!(image.surface.mask&(SheathedHilt|8)));absent(image,a);
    };
    unobserved(frame(3,100,0,&owner,nullptr,hide));
    unobserved(frame(3,100,0,&owner,nullptr,{},0));
    g_afw=0;unobserved(frame(3,100,0,&owner));g_afw=1;
    armsReady=0;unobserved(frame(3,100,0,&owner));armsReady=1;
    const auto again=frame(3,100,0,&owner);
    absent(again,a); // release followed by a fresh attachment of the same entity
    seen.entity++;katanaShared.publish(seen,592,false,false,52);
    absent(frame(4,100,0,&owner),again);
    const auto hip=frame(5,100,0,&owner);
    auto* hand=pose+16*637;
    auto* seat=pose+16*591;
    katanaShared.publish(seen,637,false,false,52);
    gameDrawn=1;homeOk=1;homeX=fing::fromPose(hand);homeX.t[0]=3.f;
    hand[12]=3.f;seat[13]=hand[13]=-82.f;
    const auto parked=frame(6,100,0,&owner),next=frame(7,100,.01f,&owner);
    absent(parked,hip);
    assert(make(next,parked).material.j[3].h[3]==1);
    absent(frame(9,100,0,&owner),next); // missed the entire pose job at 8
    // Test the actual seat transform under a rotated blade calibration,
    // translated game coordinates and differently oriented local origins.
    float home[16]{};rotate(home,.4f);home[12]=3;home[13]=-11;home[14]=-4;
    homeX=fing::fromPose(home);rotate(seat,-.27f);
    fing::toPose(fing::mul(fing::fromPose(seat),homeX),hand);
    auto* native=reinterpret_cast<float*>(node+0x150);
    native[12]=237619;native[13]=-412840;native[14]=16007;
    float worst=0;
    for(int i=0;i<360;++i){
        const float angle=i*.017453293f;
        rotate(native,angle);
        const auto old=frame(10+2*i,100,0,&owner);
        rotate(native,angle+.031f);
        const auto now=frame(11+2*i,100,.04f,&owner);
        const auto g=make(now,old);
        assert(g.material.j[3].h[3]==1);
        for(int k=0;k<3;k++)worst=fmaxf(worst,fabsf(now.surface.tip[k]-a.surface.tip[k]));
    }
    assert(worst<.0007f);
    printf("360 transformed socket pairs, worst endpoint component error %.3f mm\n",1000.f*worst);
    rotate(native,0);native[12]=native[13]=native[14]=0;
    for(int hidden:{637,591,592}){
        hide.idx[0]=hidden;unobserved(frame(10,100,0,&owner,nullptr,hide));
    }
    homeOk=0;missing(&owner);homeOk=1;
    hand[12]+=1;missing(&owner);hand[12]-=1;
    rotate(hand,.04f);missing(&owner);fing::toPose(fing::mul(fing::fromPose(seat),homeX),hand);
    stale=owner;stale.value.gameBlade=-1;missing(&stale);
    katanaShared.publish(seen,592,false,false,52);gameDrawn=0;
    wipe::SteelAnchor steel;
    const auto one=frame(4,100,0,&owner,&steel),two=frame(5,100,.04f,&owner,&steel);
    auto blade=make(two,one);
    auto& j=blade.material.j[3];
    assert(!j.h[3] && j.f[3]==1 && !afw_shader::noBlade(true,3,12,0,0,j.f[3]));
    absent(one,again);
    printf("AFW sheath OK: %u rebased pairs, %u refused cases, blade and no-blade routing unchanged\n",validPairs,rejects);
}
'''
src=args.output/'afw_sheath.cpp'
exe=src.with_suffix('.exe')
src.write_text(cpp)
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I'+str(inc),str(src),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
