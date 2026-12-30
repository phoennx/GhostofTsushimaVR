"""Exercise production host candidate discovery/selection and real image leases."""
from pathlib import Path
import argparse
import subprocess

from pathlib import Path
import argparse,hashlib,json,subprocess
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True,help='clang++ executable or its bin directory')
p.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[1])
p.add_argument('--source-root',type=Path,help='optional alternate mod/src directory for review')
p.add_argument('--out',type=Path)
p.add_argument('--source',type=Path,help='optional host.cpp for before/after review')
a=p.parse_args();root=a.root.resolve();candidate=(a.source_root or root/'mod/src').resolve()
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
w=a.out or root/'build/xr-local-origin-check';w.mkdir(parents=True,exist_ok=True)
a.source=a.source or candidate/'host.cpp';source=a.source.read_text()
overlay={'version':0,'case-sensitive':'false','roots':[{'type':'file','name':str(root/'mod/src'/f.name).replace('\\','/'),'external-contents':str(f).replace('\\','/')} for f in candidate.iterdir() if f.suffix in ('.h','.cpp','.inc')] if candidate!=root/'mod/src' else []}
vfs=w/'admission-overlay.json';vfs.write_text(json.dumps(overlay))
shown=next(line for line in source.splitlines() if line.startswith('struct Shown {'))
begin=source.index('    Shown cand[2][3];')
end=source.index('    for(int e=0;e<2;e++) if(shown[e].valid)',begin)
discover=source[begin:end]
begin=source.index('    if (afwWant) {} else if (S->mode == 4) {')
end=source.index('    // A world0-only',begin) if '    // A world0-only' in source[begin:] else source.index('    for(const auto &p:pick)',begin)
if '    // AFW -> theatre.' in source[begin:end]:end=source.index('    // AFW -> theatre.',begin)
select=source[begin:end]
if '    if(afwWant || S->mode!=4)' in source:
    begin=source.index('    if(afwWant || S->mode!=4)')
    independent=source[begin:source.index('    if (afwWant) {',begin)]
else:
    aer=next(line.split('} else ',1)[1] for line in source.splitlines() if '} else for (int e = 0; e < 2; e++) for (int b = 0; b < 3; b++) if (cand[e][b].valid' in line)
    afw=next(line.strip() for line in source.splitlines() if 'for (int e = 0; e < 2; e++) for (int b = 0; b < 3; b++) if (afw_history::prefer' in line)
    independent='if(afwWant){'+afw+'}else{'+aer+'}'
cpp=r'''
#include <cwchar>
#include <cstdio>
#include <cstring>
#include "gotvr_shared.h"
#include "wait_trace.h"
#include "native_pair_lease.h"
#include "native_candidate_lease.h"
#include "render_policy.h"
#include "afw_history.h"
using u32=uint32_t;using u64=uint64_t;
static GvShared storage{},*S=&storage;static LONG texGen=1;
static struct {u64 predictedDisplayTime=1;bool shouldRender=true;}fs;
static wait_trace::Monitor copyMonitor;
static constexpr u64 sampleTick=1000,frameWaitDone=1,lastHostDone=0;
static constexpr bool useGame=true,gameFresh=true,focused=true,headOk=true;
static constexpr int beginResult=XR_SUCCESS,waitResult=XR_SUCCESS;
struct Fence{u64 completed=1000;u64 GetCompletedValue(){return completed;}} gpu,game;
static Fence *ownFence=&gpu,*gameFence=&game;static int tex[GV_TEXCOUNT]={1,1,1,1,1,1};
#include "host_image_leases.inc"
namespace render_bridge{static bool active=true;struct C{int frameGen=3;bool guided(){return frameGen==2||frameGen==3;}}cfg;static u32 previousFrame[2]={100,100};}
static void logf(const char*,...){}
template<class...T>static void leadNote(T...){}
''' + shown + r'''
static int failures;
static void check(bool ok,const char *name){if(!ok){++failures;std::printf("FAIL: %s\n",name);}}
static void seed(){
    std::memset(S,0,sizeof(*S));S->texGen=1;S->renderEpoch=7;S->mode=4;
    for(auto &e:borrowed_images::entries)e={};gpu.completed=1000;
    render_bridge::active=true;render_bridge::cfg.frameGen=3;
    render_bridge::previousFrame[0]=render_bridge::previousFrame[1]=100;
    for(int e=0;e<2;++e)for(int b=0;b<3;++b){auto &s=S->slot[e][b];
        s.tex=e*3+b;s.gen=1;s.frame=100+2*b;s.fence=10+b;s.flags=GV_SLOT_NATIVE;S->slotEpoch[e][b]=7;
    }
}
static void production(int mode,int race=0){
    seed();render_bridge::active=mode!=0;render_bridge::cfg.frameGen=mode;
    const LONG imageEpoch=7;const bool afwWant=false;
    Shown shown[2]{},pick[2]{};
''' + discover + r'''
    if(!race){
        int readers=0;for(unsigned i=0;i<6;++i)readers+=borrowed_images::owns(i);
        GvNativePairWrite pair;GvWriteLease write(S);const int admitted=pair.first(write,0,7,106);
        std::printf("mode%d discovery readers=%d first-copy-slot=%d\n",mode,readers,admitted);
        check(admitted>=0,"metadata discovery must not block first-eye admission with unused GPU-complete storage");
        pair.cancel();
    } else if(race==1) {
        // Mutate the preferred snapshot after discovery, before selected-pair
        // borrowing. The actual selector must refuse it and try another pair.
        const int b=mode<=1?2:1;auto &slot=S->slot[1][b];
        gvWriteBegin(&slot.seq);slot.frame=108;gvWriteEnd(&slot.seq);
    } else {
        // Existing displayed sources remain owned while all candidate metadata
        // changes. Bounded retries must keep those immutable pixels available.
        shown[0]=pick[0]=cand[0][0];shown[1]=pick[1]=cand[1][0];
        check(borrowed_images::take(0)&&borrowed_images::take(3),"fallback source ownership");
        borrowed_images::use(0,true);borrowed_images::use(3,true);borrowed_images::submitted(1200);
        for(auto &eye:S->slot)for(auto &slot:eye){gvWriteBegin(&slot.seq);gvWriteEnd(&slot.seq);}
    }
''' + select + r'''
    check(pick[0].valid&&pick[1].valid,"bounded selection finds an available complete pair");
    check(pick[0].frame==pick[1].frame,"selected eyes remain paired");
    if(race==2){check(pick[0].frame==100,"all raced candidates retain previously shown pair");
        check(borrowed_images::owns(0)&&borrowed_images::owns(3),"fallback still owns unfinished GPU sources");}
    else if(race)check(pick[0].frame==(mode<=1?102u:104u),"raced candidate rejected; bounded alternative selected");
    else check(pick[0].frame==(mode<=1?104u:102u),"guided earliest continuation and optical/FG-off newest policy preserved");
}
static void independentRoute(int kind,int race){
    seed();if(kind==0)S->afwOn=1;else S->mode=2;
    const bool afwWant=kind==0;const LONG imageEpoch=7;Shown pick[2]{};
    for(int b=0;b<3;++b)S->slot[1][b].frame++; // no simultaneous pair in this mode
    if(race>=5)for(int e=0;e<2;++e){
        auto &s=S->slot[e][2];auto &x=S->slotX[e][2];
        s.flags=GV_SLOT_CUT_VALID;s.ticket=5;s.dFrame=s.frame;s.dW=s.dH=64;s.dNear=.1f;
        x.ancOk=1;x.rebFrame=s.frame;x.guideCutSerial=1;
        if(race==20)s.seq=-2;
        if(race==21)s.flags|=GV_SLOT_NATIVE;
        if(race==22)s.flags|=GV_SLOT_THEATER;
        if(race==23)s.flags|=GV_SLOT_FLAT;
        if(race==24)s.flags=0;
        if(race==25)x.ancOk=0;
    }
''' + discover + r'''
    int readers=0;for(unsigned i=0;i<6;++i)readers+=borrowed_images::owns(i);
    check(readers==0,"AER/AFW metadata discovery must not monopolize copy destinations");
    if(race==1){for(int e=0;e<2;++e){gvWriteBegin(&S->slot[e][2].seq);S->slot[e][2].frame+=2;gvWriteEnd(&S->slot[e][2].seq);}}
    if(race>=2){
        for(int e=0;e<2;++e){pick[e]=cand[e][race==4?2:0];check(borrowed_images::take(pick[e].tex),"independent prior source ownership");borrowed_images::use(pick[e].tex,true);}
        borrowed_images::submitted(1200);
        if(race==2)for(auto &row:S->slot)for(auto &slot:row){gvWriteBegin(&slot.seq);gvWriteEnd(&slot.seq);}
        if(race==3)S->renderEpoch=8;
        if(race==4)for(int e=0;e<2;++e){pick[e].rebFrame=1;cand[e][2].rebFrame=9;}
        if(race>=5)for(int e=0;e<2;++e){
            auto &s=S->slot[e][2];auto &x=S->slotX[e][2];
            gvWriteBegin(&s.seq);
            ++x.rebFrame;s.pose.p[1]=4;
            switch(race){
            case 6: ++x.guideCutSerial;break;
            case 7: ++s.ticket;break;
            case 8: ++s.dFrame;break;
            case 9: ++S->slotLocalOrigin[e][2];break;
            case 10: s.flags|=GV_SLOT_NATIVE;break;
            case 11: ++S->slotEpoch[e][2];break;
            case 12: --s.tex;break;
            case 13: ++s.gen;break;
            case 14: ++s.frame;break;
            case 15: ++s.fence;break;
            case 16: x.rebFrame+=8;break;
            case 17: continue; // writer in flight
            case 18: --x.rebFrame;break;
            case 19: x.ancOk=0;break;
            case 26: ++s.dW;break;
            case 27: ++s.dH;break;
            case 28: s.dNear=1;break;
            case 29: --x.rebFrame;--x.rebFrame;break;
            }
            gvWriteEnd(&s.seq);
            if(race==30){gvWriteBegin(&s.seq);gvWriteEnd(&s.seq);}
        }
    }
''' + independent + r'''
    check(pick[0].valid&&pick[1].valid,"independent routes retain a usable image per eye");
    check(pick[0].frame+1==pick[1].frame,"independent eye times are not forced into a fake simultaneous pair");
    const bool restored=afwWant && (race==5 || race==20);
    const u32 expected=race>=5?(restored?104:102):race==1?102:race==2||race==3?100:104;
    if(restored)for(int e=0;e<2;++e) {
        const auto &p=pick[e];
        check(p.rebFrame==p.imgFrame+1 && p.pose.p[1]==4 && p.imgPose.p[1]==4 &&
              p.source.seq==u32(S->slot[e][2].seq),"AFW rebase admits only the complete revalidated snapshot");
    }
    check(pick[0].frame==expected,"independent route newest/retry/owned fallback selection");
    check(borrowed_images::owns(pick[0].tex)&&borrowed_images::owns(pick[1].tex),"every selected independent source is owned");
    if(race==4)check(pick[0].rebFrame==(afwWant?9u:1u),"AFW equal-fence anchor refresh and ordinary strict-newer preference retained");
    for(const auto &p:pick)borrowed_images::use(p.tex,true);
    borrowed_images::retire();
    readers=0;for(unsigned i=0;i<6;++i)readers+=borrowed_images::owns(i);
    if(race>=5) {
        check(readers==4,"in-flight prior images stay claimed until GPU completion");
        gpu.completed=1200;borrowed_images::begin();
        for(const auto &p:pick)borrowed_images::use(p.tex,true);
        borrowed_images::retire();readers=0;
        for(unsigned i=0;i<6;++i)readers+=borrowed_images::owns(i);
    }
    check(readers==2,"unselected independent sources do not retain CPU inspection claims");
    std::printf("%s independent admission case%d checked\n",afwWant?"AFW":"AER",race);
}
static void snapshots(native_candidate::Snapshot (&p)[2],int b=0){
    check(native_candidate::read(S,0,b,p[0])&&native_candidate::read(S,1,b,p[1]),"snapshot read");
}
static bool borrow(const native_candidate::Snapshot (&p)[2]){
    return native_candidate::borrowPair(S,1,p,borrowed_images::take,borrowed_images::owns,borrowed_images::dropUnread);
}
int main(){
    for(int mode:{0,1,2,3}){production(mode);if(@DEFERRED@){production(mode,1);production(mode,2);}}
    for(int kind=0;kind<2;++kind)for(int race=0;race<31;++race)independentRoute(kind,race);
    for(int field=0;field<6;++field){seed();native_candidate::Snapshot p[2];snapshots(p);auto &slot=S->slot[1][0];
        switch(field){case 0:slot.seq+=2;break;case 1:slot.gen++;break;case 2:S->slotEpoch[1][0]++;break;
        case 3:slot.frame+=2;break;case 4:slot.fence++;break;case 5:slot.tex=4;break;}
        check(!borrow(p),"seq/gen/epoch/frame/fence/tex mutation rejected");
        check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"new unused claims released after refusal");
    }
    {seed();native_candidate::Snapshot p[2];snapshots(p);int calls=0;
        const auto take=[&](unsigned i){const bool ok=borrowed_images::take(i);if(++calls==1){auto &s=S->slot[1][0];gvWriteBegin(&s.seq);s.frame+=2;gvWriteEnd(&s.seq);}return ok;};
        check(!native_candidate::borrowPair(S,1,p,take,borrowed_images::owns,borrowed_images::dropUnread),"writer race between selected eye acquisitions rejected");
        check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"race leaves no CPU reader claim");
    }
    for(bool previouslyOwned:{false,true}){
        seed();native_candidate::Snapshot p[2];snapshots(p);
        if(previouslyOwned){check(borrow(p),"prior pair acquired before epoch transition");
            borrowed_images::use(0,true);borrowed_images::use(3,true);borrowed_images::submitted(1200);borrowed_images::begin();}
        int calls=0;
        const auto take=[&](unsigned i){const bool ok=borrowed_images::take(i);if(++calls==1)++S->renderEpoch;return ok;};
        check(!native_candidate::borrowPair(S,1,p,take,borrowed_images::owns,borrowed_images::dropUnread),
            "global render epoch transition between eye claims rejects unchanged old slot snapshots");
        native_candidate::Snapshot after[2];snapshots(after);
        check(native_candidate::same(p[0],after[0])&&native_candidate::same(p[1],after[1])&&S->texGen==1,
            "epoch race changes only global epoch, not slot sequence or generation");
        check(borrowed_images::owns(0)==previouslyOwned&&borrowed_images::owns(3)==previouslyOwned,
            "epoch rejection returns only new CPU claims and preserves prior GPU leases");
        if(previouslyOwned){gpu.completed=1200;borrowed_images::retire();
            check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"prior epoch GPU leases retire only at completion");}
    }
    {seed();native_candidate::Snapshot p[2];snapshots(p);GvLeaseAtomic right{&S->imageLease[3]};
        check(image_lease::claim(right,1,image_lease::Writer),"writer acquired right");
        check(!borrow(p)&&!borrowed_images::owns(0),"partial admission rolls back only new CPU claim");
        check(right.load()==image_lease::token(1,image_lease::Writer),"writer reservation preserved");
    }
    {seed();native_candidate::Snapshot p[2];snapshots(p);check(borrow(p),"complete source borrowed");
        borrowed_images::use(0,true);borrowed_images::use(3,true);borrowed_images::submitted(1200);borrowed_images::begin();
        S->slot[1][0].frame+=2;check(!borrow(p),"changed snapshot rejected while older GPU work lives");
        borrowed_images::dropUnread(0);borrowed_images::dropUnread(3);
        check(borrowed_images::owns(0)&&borrowed_images::owns(3),"existing GPU leases never released by rejection");
        gpu.completed=1200;borrowed_images::retire();check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"GPU leases retire only at completion");
    }
    {seed();S->slot[1][0].tex=0;native_candidate::Snapshot p[2];snapshots(p);
        check(borrow(p),"flat transition may share one texture in both eye slots");
    }
    std::printf("native candidate admission: %d failures\n",failures);return failures?1:0;
}
'''
# All executed host selection/discovery text above is copied unchanged.
cpp=cpp.replace('@DEFERRED@','true' if 'deferNativeBorrow' in discover or 'borrowed_images::take(reservedTex)' not in discover else 'false')
out=w

cpp=cpp.replace('#include "gotvr_shared.h"','#include "gotvr_shared.h"\n#include "xr_local_origin.h"')
cpp=cpp.replace('static int failures;','static int failures;static u32 displayOrigin=0;static bool originTimeValid=true;static Shown shown[2]{};')
cpp=cpp.replace('std::memset(S,0,sizeof(*S));','displayOrigin=0;originTimeValid=true;std::memset(S,0,sizeof(*S));')
extra=r"""
static void originDiscovery(int route,bool flat,bool invalid){
    seed();displayOrigin=1;originTimeValid=!invalid;
    S->mode=route==4?2:4;S->afwOn=route==5;render_bridge::active=route>=1&&route<=3;
    render_bridge::cfg.frameGen=route>=1&&route<=3?route:0;
    for(int e=0;e<2;++e)for(int b=0;b<3;++b){S->slotLocalOrigin[e][b]=b==0?0:1;if(flat)S->slot[e][b].flags=GV_SLOT_FLAT;}
    Shown shown[2]{};
"""+discover+r"""
    for(int e=0;e<2;++e){check(cand[e][0].valid==flat,"old-origin image refused on every spatial route; flat preserved");
        check(cand[e][1].valid==(flat||!invalid),"matching origin admitted only with known presentation timeline");}
}
static void restartedMapping(){
    seed();for(int e=0;e<2;++e)for(int b=0;b<3;++b)S->slotLocalOrigin[e][b]=7;
    native_candidate::Snapshot p[2];snapshots(p);check(borrow(p),"pre-restart pair claimed");
    borrowed_images::use(0,true);borrowed_images::use(3,true);borrowed_images::submitted(1200);borrowed_images::begin();
    xr_local_origin::Timeline timeline;timeline.reset((XrSession)(uintptr_t)1,7,true);
    XrTime target=0;check(timeline.select(1000,1010,target,displayOrigin)&&displayOrigin==8&&target==1000,"existing mapping reserves distinct current-display origin");
    Shown shown[2]{};
"""+discover+r"""
    for(auto &eye:cand)for(auto &slot:eye)check(!slot.valid,"pre-session spatial capture refused");
    borrowed_images::retire();check(borrowed_images::owns(0)&&borrowed_images::owns(3),"new session does not prematurely free unfinished prior GPU reads");
    gpu.completed=1200;borrowed_images::retire();check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"prior GPU leases released only after completion");
}
static void originRace(bool held){
    seed();for(int e=0;e<2;++e)S->slotLocalOrigin[e][0]=1;
    native_candidate::Snapshot p[2];snapshots(p);
    if(held){check(borrow(p),"prior origin lease acquired");borrowed_images::use(0,true);borrowed_images::use(3,true);borrowed_images::submitted(1200);borrowed_images::begin();}
    int calls=0;const auto take=[&](unsigned i){bool ok=borrowed_images::take(i);if(++calls==1)++S->slotLocalOrigin[1][0];return ok;};
    check(!native_candidate::borrowPair(S,1,p,take,borrowed_images::owns,borrowed_images::dropUnread),"origin-only mutation between eye claims refused");
    check(borrowed_images::owns(0)==held&&borrowed_images::owns(3)==held,"origin refusal preserves old GPU leases, drops only new claims");
    if(held){gpu.completed=1200;borrowed_images::retire();check(!borrowed_images::owns(0)&&!borrowed_images::owns(3),"origin's prior GPU leases retire only at fence completion");}
}
"""
cpp=cpp.replace('int main(){',extra+'\nint main(){\n for(int route=0;route<6;++route)for(bool flat:{false,true})for(bool invalid:{false,true})originDiscovery(route,flat,invalid);originRace(false);originRace(true);restartedMapping();')

name=a.source.stem;src,exe=out/(name+'.cpp'),out/(name+'.exe');src.write_text(cpp)
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-ivfsoverlay',str(vfs),'-I'+str(candidate),'-I'+str(root/'mod/src'),'-I'+str(root/'deps/openxr/include'),str(src),'-o',str(exe)],check=True)
r=subprocess.run([str(exe)],capture_output=True,text=True)
(out/(name+'.log')).write_text(r.stdout+r.stderr);print(r.stdout+r.stderr,end='')
raise SystemExit(r.returncode)
