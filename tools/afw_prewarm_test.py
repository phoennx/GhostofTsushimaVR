"""Exercise AFW menu startup and guarded first-world admission without an XR session or GPU."""
import argparse
from pathlib import Path
import subprocess

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',required=True,type=Path)
p.add_argument('--output',required=True,type=Path)
p.add_argument('--source',type=Path,default=Path(__file__).resolve().parents[1]/'mod/src')
a=p.parse_args()
src=a.source
a.output.mkdir(parents=True,exist_ok=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
host=(src/'host.cpp').read_text(encoding='utf8')
warp=(src/'xrafw.h').read_text(encoding='utf8')

def part(s,left,right):
    i=s.index(left)
    return s[i:s.index(right,i)]

worker=part(host,'namespace first_afw {','static bool buildFirstPairPipelines(')
schedule=part(host,'    if(!first_afw::device && warmTheatre','    // 1 means optical active')
selector=part(host,'    const bool afwPreparing=','    if (afwWant && g_eyeBlit)')
match=part(host,'        int bl = -1, br = -1;','        // Prefer the earliest available native pair')
permit=part(warp,'static bool prewarmTarget(', 'static bool preparePipelines(')
pipeline=part(warp,'static bool preparePipelines(','static bool init(DXGI_FORMAT rtFmt,')
init=part(warp,'static bool init(DXGI_FORMAT rtFmt,','    if (!srv) { D3D12_DESCRIPTOR_HEAP_DESC')
for forbidden in ('S->','queue->','CreateDescriptorHeap','CreateQueryHeap','CreateCommittedResource',
                  'gpuIdle(','->Map(','WaitForSingleObject','xrWaitFrame'):
    assert forbidden not in worker+pipeline, forbidden
    if forbidden!='S->':assert forbidden not in schedule+selector
assert 'if(prewarm && (!dev || !(depthFlags&2L) || !prewarmTarget(rtFmt,pqSource) || !verified))return false;' in pipeline
assert pipeline.index('if(prewarm)') < pipeline.index('FAILED(comp(')
assert 'if(prewarm){preparedFmt=rtFmt;preparedPq=pqSource;}' in pipeline
assert host.index('    bool warpResourcesAvailable=firstPairPipelines.available();') < host.index(selector) < host.index(schedule)
assert host.index('const bool warmTheatre =') < host.index(schedule)
assert host.index('    if(afwWant || S->mode!=4)') > host.index(selector)
assert '&& warpResourcesAvailable' in part(host,'const bool lateAllowed=', '    Shown cand[2][3];')
cpp=r'''
#include "host_pipeline_startup.h"
#include "gotvr_shared.h"
#include <dxgiformat.h>
#include <cstdio>
#include <cassert>
using u32=uint32_t;using u64=uint64_t;
constexpr auto screen=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
constexpr auto direct=DXGI_FORMAT_R10G10B10A2_UNORM;
DXGI_FORMAT fmt=screen;
constexpr int XR_SUCCESS=0;
struct ID3D12Device{} d;
static ID3D12Device* dev=&d;
static bool queue=true,gameFence=true,dtex[1]={true},views=true;
static void logf(const char*,...) {}
namespace render_bridge {static bool active=false,requested=false;}
static GvShared state{},*S=&state;
static HANDLE entered,release;
static unsigned builds=0,allocs=0,normal=0;
static bool failure=false,initialActive=false,refusedWorker=false;
static DXGI_FORMAT texFmt=DXGI_FORMAT_R10G10B10A2_UNORM;
namespace eyeblit {bool tenBit(DXGI_FORMAT f){return f==DXGI_FORMAT_R10G10B10A2_UNORM;}}
namespace afw {
struct Cache {bool ok;} lastKey[2]{};
bool tried=false,ready=false,psoPq=true,preparedPq=true,canDrain=true;
bool gpuIdle(){return canDrain;}
static DXGI_FORMAT psoFmt=DXGI_FORMAT_UNKNOWN,preparedFmt=DXGI_FORMAT_UNKNOWN;
bool srgbTarget(DXGI_FORMAT f){return f==screen || f==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;}
''' + permit + r'''
static bool preparePipelines(ID3D12Device* dev,DXGI_FORMAT rtFmt,bool active,long depthFlags,bool prewarm,bool pqSource){
    if(!prewarm){++normal;return true;}
    assert(dev==&d && rtFmt==fmt && active==initialActive && depthFlags==3 && prewarmTarget(rtFmt,pqSource));
    ++builds;SetEvent(entered);
    assert(WaitForSingleObject(release,5000)==WAIT_OBJECT_0);
    if(failure)return false;
    preparedFmt=rtFmt;preparedPq=pqSource;return true;
}
''' + init + r'''
    ++allocs;ready=true;return true;
}
}
host_pipeline_startup::Once firstPairPipelines;
''' +worker + r'''
struct Eye { struct {u32 gen=6;} source; bool valid=true;u32 epoch=7,frame=45,flags=GV_SLOT_FLAT|GV_SLOT_THEATER; };
static bool useGame=true,gameFresh=true,afwColorReady=true;
static LONG imageEpoch=7,texGen=6;
static void schedule(unsigned fault){
    Eye shown[2]{};
    struct Chain {DXGI_FORMAT fmt; } eyeSc[2]={{fmt},{fmt}};
    bool warmTheatre=true,warpResourcesAvailable=firstPairPipelines.available(),focused=true;
    bool headsetListQueued=true,eyeReleased[2]={true,true};int endResult=0,beginResult=0,waitResult=0;
    S->mode=4;S->depthLayer=3;S->depthOn=1;S->imagesOk=1;S->texGen=6;
    auto saved=texFmt;
    switch(fault){
    case 1:warmTheatre=false;break;case 2:warpResourcesAvailable=false;break;
    case 3:afw::tried=true;break;case 4:S->mode=0;break;case 5:S->mode=2;break;
    case 6:S->depthLayer=1;break;case 7:S->depthOn=0;break;case 8:S->imagesOk=0;break;
    case 9:S->texGen=7;break;case 10:focused=false;break;case 11:endResult=-1;break;
    case 12:useGame=false;break;case 13:gameFresh=false;break;case 14:render_bridge::active=true;break;
    case 15:headsetListQueued=false;break;case 16:eyeReleased[0]=false;break;case 17:eyeReleased[1]=false;break;
    case 18:shown[0].valid=false;break;case 19:shown[1].valid=false;break;case 20:shown[1].epoch++;break;
    case 21:shown[0].epoch=shown[1].epoch=6;break;case 22:shown[1].frame++;break;
    case 23:shown[1].flags=GV_SLOT_THEATER;break;case 24:shown[1].flags=GV_SLOT_FLAT;break;
    case 25:dev=nullptr;break;case 26:queue=false;break;case 27:gameFence=false;break;
    case 28:dtex[0]=false;break;case 29:afwColorReady=false;break;
    case 30:eyeSc[1].fmt=DXGI_FORMAT_UNKNOWN;break;case 31:eyeSc[0].fmt=eyeSc[1].fmt=DXGI_FORMAT_UNKNOWN;break;
    case 32:S=nullptr;break;case 33:beginResult=-1;break;case 34:waitResult=-1;break;
    case 35:render_bridge::requested=true;break;case 36:shown[0].source.gen++;break;case 37:shown[1].source.gen++;break;
    case 38:texFmt=DXGI_FORMAT_R8G8B8A8_UNORM;eyeSc[0].fmt=eyeSc[1].fmt=direct;break;
    case 39:eyeSc[0].fmt=eyeSc[1].fmt=DXGI_FORMAT_R10G10B10A2_TYPELESS;break;
    }
''' +schedule+ r'''
    texFmt=saved;S=&state;assert(first_afw::device==(fault?nullptr:&d));dev=&d;
    useGame=gameFresh=afwColorReady=queue=gameFence=dtex[0]=true;
    render_bridge::requested=render_bridge::active=afw::tried=false;
}
static void admit(bool fixed,bool world,bool native,bool missingLeft,bool missingRight){
    const bool warpResourcesAvailable=firstPairPipelines.available();
    S->mode=4;S->afwOn=world;S->afwDebug=fixed?16:0;S->depthLayer=0;
    Eye cand[2][3]{};
    cand[0][0].valid=!missingLeft;cand[1][0].valid=!missingRight;
    for(int i=0;i<2;++i){
        auto& v=cand[i][1];v.frame=50;v.flags=i?GV_SLOT_AFW_SECOND:0;
        if(i && fixed)v.valid=false;
        auto& n=cand[i][2];n.frame=48;n.valid=native;n.flags=GV_SLOT_NATIVE;
    }
''' +selector+ r'''
    assert(!warpResourcesAvailable && !afwWant);
''' +match+ r'''
    const int expected=native?2:(missingLeft||missingRight?-1:0);
    assert(bl==expected && br==bl);
}
int main(int argc,char**argv){
    const char* test=argc>1?argv[1]:"first menu";
    initialActive=!strcmp(test,"active on menu");
    if(!strcmp(test,"direct menu")||!strcmp(test,"direct conversion"))fmt=direct;
    if(!strcmp(test,"SDR menu")||!strcmp(test,"color change"))texFmt=DXGI_FORMAT_R8G8B8A8_UNORM;
    bool expectedPq=eyeblit::tenBit(texFmt)||!strcmp(test,"color change");
    refusedWorker=!strcmp(test,"worker unavailable");
    failure=!strcmp(test,"driver rejection");
    S->afwOn=initialActive;
    entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    for(unsigned fault=1;fault<=39;fault++)schedule(fault);
    if(refusedWorker){
        // A previous one-shot attempt cannot be started again. A failed launch
        // leaves available() true and must not suppress synchronous recovery.
        assert(firstPairPipelines.begin(0,false,[](unsigned,bool){return false;}));
        for(int pass=0;pass<1000 && !firstPairPipelines.available();pass++)Sleep(1);
        assert(firstPairPipelines.available());
    }
    schedule(0);
    if(refusedWorker){
        assert(firstPairPipelines.available() && !builds && afw::init(fmt) && normal==1 && allocs==1);
        firstPairPipelines.finishOnExit();CloseHandle(release);CloseHandle(entered);
        puts("PASS unavailable startup worker leaves first valid image eligible");
        return 0;
    }
    assert(WaitForSingleObject(entered,1000)==WAIT_OBJECT_0);
    for(int pass=0;pass<2000;pass++)admit(pass&1,pass&2,pass&4,pass&8,pass&16);
    assert(!allocs && !normal && !afw::tried);
    SetEvent(release);
    for(int pass=0;pass<1000 && !firstPairPipelines.available();pass++)Sleep(1);
    assert(firstPairPipelines.available() && builds==1);
    auto target=!strcmp(test,"format change")?DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:!strcmp(test,"direct conversion")?screen:fmt;
    S->afwOn=1;S->depthLayer=3;
    const unsigned wants=unsigned(failure||target!=fmt||eyeblit::tenBit(texFmt)!=expectedPq);
    assert(afw::init(target,expectedPq) && afw::init(target,expectedPq));
    assert(allocs==1 && normal==wants && afw::psoPq==expectedPq);
    afw::lastKey[0].ok=afw::lastKey[1].ok=true;
    afw::canDrain=false;
    assert(!afw::init(target,!expectedPq) && afw::init(target,expectedPq));
    assert(allocs==1 && normal==wants && afw::lastKey[0].ok && afw::lastKey[1].ok);
    afw::canDrain=true;
    assert(afw::init(target,!expectedPq) && !afw::lastKey[0].ok && !afw::lastKey[1].ok);
    assert(allocs==2 && normal==wants+1 && afw::psoPq!=expectedPq);
    assert(afw::init(DXGI_FORMAT_R8G8B8A8_UNORM) && allocs==3 && normal==wants+2);
    firstPairPipelines.finishOnExit();CloseHandle(release);CloseHandle(entered);
    printf("PASS %s, 39 refused states and 2000 concurrent selections, first activation and format change\n",test);
}
'''
file=a.output/'afw_prewarm.cpp'
exe=a.output/'afw_prewarm.exe'
file.write_text(cpp,encoding='utf8')
subprocess.run([cc,'-std=c++17','-O2','-static',file,'-I'+str(src),'-o',exe],check=True)
for case in ('first menu','active on menu','driver rejection','format change','worker unavailable','SDR menu','color change','direct menu','direct conversion'):
    subprocess.run([exe,case],check=True)
