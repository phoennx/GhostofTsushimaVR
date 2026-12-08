"""Run the actual native velocity and shadow hooks against isolated eye resources."""
from pathlib import Path
import argparse,re,subprocess
repo=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--source',type=Path,default=repo/'mod/src/gotvr.cpp')
p.add_argument('--output',type=Path,default=repo/'build/shadow-route-integration-check')
a=p.parse_args();s=a.source.read_text();a.output.mkdir(parents=True,exist_ok=True)
def body(signature,end):
    at=s.index(signature+' {')
    return s[at:s.index(end,at)].rstrip()
helper='static bool privateMotionCurrent('
helper=s[s.index(helper):s.index('\n}',s.index(helper))+2] if helper in s else ''
velocity=body('static void hVelDo(u8 *aa, u8 *ctx, u8 *cam)','// 0.19.53 (owner')
shadow=body('static void hP25Do(u8 *obj, u8 *ctx, u8 *ctx2, u8 *cam)','typedef void (*FnRes)')
counter_names=set(re.findall(r'\b(p25\w+)(?:\+\+|\.load\(|\.fetch_add\()',shadow))
counter_names.update(['p25Runs','p25Compute','p25Skip','p25Saves','p25FSaves','p25Restores',
                     'p25FRestores','p25CutBanked','p25CutRuns','p25FMissing','p25EngVel',
                     'p25VelSwaps','p25NativeMotion','p25FreshApplied','p25Mixed','p25CbCaught',
                     'p25CbSameEye','p25CbPatched','p25CbMismatch'])
cpp=r'''
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "game_layout.h"
#include "native_motion_history.h"
#include "shadow_pair_policy.h"
#include "aer_camera_cut.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
struct Desc {unsigned width=4;};
struct ID3D12Resource {int owner=-1;Desc GetDesc(){return {};}};
struct ID3D12GraphicsCommandList {void CopyResource(ID3D12Resource *d,ID3D12Resource *s){d->owner=s->owner;}};
enum {D3D12_RESOURCE_STATE_COPY_SOURCE=1,D3D12_RESOURCE_STATE_COPY_DEST=2};
static int failures=0,caseFailures=0;
static void check(bool ok,const char *why){if(!ok){++failures;++caseFailures;std::printf("FAIL: %s\n",why);}}
static void logf(const char*,...){}
static bool readable(const void *p,size_t){return p!=nullptr;}
static void EnterCriticalSection(int*){}static void LeaveCriticalSection(int*){}
static int bcs=0;
static u8 *g_base=nullptr;
static const u32 RVA_CAMA=0x100,RVA_FRAMECTR=0x200,RVA_AA_OBJ=0x1000;
static u8 camera[0x1000]{},context[64]{},maskRecord[64]{},partnerObject[256]{},frameSet[0x70]{};
static struct {int xr=4;}g_cfg;
static std::atomic<int> g_zPhase{0},g_afw{0},g_dlssEyeChain{1},on{1},velSkip{1};
static bool g_dlssShadowsPerEye=true,g_afwIni=false,g_depthLayer=false;
static int eye=0,render=0,g_p25Exp=2;static float g_p25Mix=0,velDiffMax=0;
static bool companionMissing=false;static int expectedInput=-2;
struct Rep {int eye=0;alignas(float)u8 r2c0[192]{},r400[48]{};aer_jitter::ViewSample stamp{};};
static Rep currentRep;
static int cutBankEye(const u8*,const Rep&,int){std::abort();}  // repFor always succeeds here
static bool repFor(u8*,Rep &r){r=currentRep;r.eye=eye;return true;}
static u8 *fakeCam(u8 *c,const Rep&){return c;}
static ID3D12Resource mask,companion,motion,storage[8];
struct TexSet {ID3D12Resource *src=nullptr,*t[2]{};bool ok[2]{};Desc desc;};
static TexSet p25H,p25F,velo;
static std::atomic<u64> recreations{0},velSame{0},velDiff{0},velSkipped{0},velFix{0},velSplit{0};
static native_motion_history::Stamp nativeVelocity,privateVelocity;
static bool sameShape(Desc,Desc){return true;}
static bool ensureSet(TexSet &t,ID3D12Resource *r){t.src=r;return r!=nullptr;}
static u8 *p26Rt(int){return maskRecord;}
static ID3D12Resource *nativeOf(u8 *p){
    if(p==maskRecord)return &mask;
    if(p==partnerObject+0x88)return companionMissing?nullptr:&companion;
    if(p==g_base+RVA_AA_OBJ+0xEA90)return &motion;
    return nullptr;
}
static ID3D12GraphicsCommandList list;
static ID3D12GraphicsCommandList *listOf(u8 *p){return p?&list:nullptr;}
static void engTrans(u8*,u8*,int){}static void barrier(ID3D12GraphicsCommandList*,ID3D12Resource*,int,int){}
namespace shadow_history {
static void save(ID3D12GraphicsCommandList *l,ID3D12Resource *d,ID3D12Resource *s){l->CopyResource(d,s);}
static void restore(ID3D12GraphicsCommandList *l,ID3D12Resource *d,ID3D12Resource *s){l->CopyResource(d,s);}
}
namespace dlss {static bool active(){return true;}static bool velWanted(){return true;}}
namespace ob {static bool isV2Ctx(u8*){return false;}static void noteVelV2(){}}
namespace render_addons {static struct {bool guided(){return false;}}cfg;}
namespace cap {static void onVel(u8*,u8*,u8*){}}
namespace dep {static void onVel(u8*,u8*,u8*){}}
static bool gvDepthLayerBits(bool,bool){return false;}static bool gvDepthChains(bool){return false;}
static void oVel(u8*,u8*,u8*){motion.owner=eye;}
static bool perEyeShadows(){return true;}static bool p25OwnVel(){return true;}static bool p25PatchCam(){return false;}
static void p25ResCount(ID3D12Resource *const[],int){}
static int p25Last=-1;
static bool oFalloc=false,tl_p25Gate=false;static u8 *tl_p25Block=nullptr;
static void oP25(u8*,u8*,u8*,u8*){
    if(render>=2 && !companionMissing)check(mask.owner==companion.owner,"mask and companion must come from the same eye before native pass");
    if(expectedInput!=-2)check(mask.owner==expectedInput&&companion.owner==expectedInput,"history input ownership matches the proved producer or remains untouched on refusal");
}
''' + ''.join('static std::atomic<u64> '+n+'{0};\n' for n in sorted(counter_names))+helper+velocity+shadow+r'''
static void reset(int m){
    g_zPhase=m<3?0:-1;g_afw=m==4;g_cfg.xr=4;eye=render=0;caseFailures=0;
    mask.owner=companion.owner=-1;p25Last=-1;p25H={};p25F={};velo={};companionMissing=false;expectedInput=-2;
    p25H.src=&mask;p25F.src=&companion;velo.src=&motion;
    p25H.t[0]=&storage[0];p25H.t[1]=&storage[1];p25F.t[0]=&storage[2];p25F.t[1]=&storage[3];
    velo.t[0]=&storage[4];velo.t[1]=&storage[5];nativeVelocity.clear();privateVelocity.clear();
    *(u8**)(g_base+RVA_CAMA)=camera;*(u8**)(g_base+GV_RVA(0x33761E0))=frameSet;*(u8**)(frameSet+0x50)=partnerObject;
}
int main(){
    g_base=(u8*)std::calloc(1,0x33a0000);if(!g_base)return 2;
    const char *names[]={"native no FG","guided OFXR","optical OFXR","AER","AFW"};
    for(int m=0;m<5;++m){
        reset(m);*(u32*)(g_base+RVA_FRAMECTR)=12;
        hVelDo(g_base+RVA_AA_OBJ,context,camera);
        check(nativeVelocity.matches((uintptr_t)&motion,12,eye,currentRep.r2c0,currentRep.r400),"matching native velocity needs the same producer proof in every mode");
        std::printf("%s native motion: %s\n",names[m],caseFailures?"FAIL":"PASS");
        reset(m);velSkip=0;
        for(render=0;render<8;++render){
            eye=render&1;if(m<3)g_zPhase=eye;
            *(u32*)(g_base+RVA_FRAMECTR)=render;
            hVelDo(g_base+RVA_AA_OBJ,context,camera);
            check(privateVelocity.matches((uintptr_t)&motion,render,eye,currentRep.r2c0,currentRep.r400),"private velocity was produced for this frame and eye");
            hP25Do(nullptr,context,nullptr,camera);
            mask.owner=companion.owner=eye; // native pass30 completes this eye
        }
        check(p25H.ok[0]&&p25H.ok[1]&&p25F.ok[0]&&p25F.ok[1],"both complete eye histories prime");
        // A verified native result must be usable without a duplicate velocity
        // pass; absence of matching motion must be checked before either copy.
        velSkip=1;eye=0;render=8;*(u32*)(g_base+RVA_FRAMECTR)=render;
        hVelDo(g_base+RVA_AA_OBJ,context,camera);expectedInput=0;
        const u64 nativeBefore=p25NativeMotion.load();hP25Do(nullptr,context,nullptr,camera);
        check(p25NativeMotion.load()==nativeBefore+1,"shadow consumes verified native motion in every mode");
        mask.owner=companion.owner=0;
        eye=1;render=9;*(u32*)(g_base+RVA_FRAMECTR)=render;
        nativeVelocity.clear();velo.ok[0]=true;expectedInput=0;
        privateVelocity.record((uintptr_t)&motion,8,0,currentRep.r2c0,currentRep.r400);
        const u64 restoreBefore=p25Restores.load();hP25Do(nullptr,context,nullptr,camera);
        check(p25Restores.load()==restoreBefore,"missing motion cannot replace history before rejecting the private reprojection");
        mask.owner=companion.owner=1;
        eye=0;render=10;*(u32*)(g_base+RVA_FRAMECTR)=render;
        hVelDo(g_base+RVA_AA_OBJ,context,camera);companionMissing=true;expectedInput=1;
        hP25Do(nullptr,context,nullptr,camera);
        check(!p25H.ok[0]&&!p25H.ok[1]&&!p25F.ok[0]&&!p25F.ok[1],"missing companion invalidates pair without a partial restore");
        companionMissing=false;expectedInput=-2;
        g_dlssShadowsPerEye=false;render=0;hP25Do(nullptr,context,nullptr,camera);g_dlssShadowsPerEye=true;
        check(!p25H.ok[0]&&!p25H.ok[1]&&!p25F.ok[0]&&!p25F.ok[1]&&p25Last==-1,"skipped producer invalidates both histories in every mode");
        velSkip=1;std::printf("%s history route: %s\n",names[m],caseFailures?"FAIL":"PASS");
    }
    std::free(g_base);std::printf("Actual shadow/velocity route integration: %d failures\n",failures);return failures?1:0;
}
'''
src=a.output/'test.cpp';exe=a.output/'test.exe';src.write_text(cpp)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(cc),'-std=c++17','-O2','-static','-I'+str(repo/'mod/src'),str(src),'-o',str(exe)],check=True)
result=subprocess.run([str(exe)],capture_output=True,text=True)
(a.output/'result.txt').write_text(result.stdout+result.stderr)
print(result.stdout+result.stderr,end='');raise SystemExit(result.returncode)
