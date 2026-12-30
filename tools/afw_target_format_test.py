"""Exercise production targets() and R2 recreation with CPU mock resources.

Use --root pointing to a source root and --cxx for a Windows C++17 compiler.
The optional --show-stale mode reproduces the previous failure pair.
"""
import argparse, subprocess, tempfile
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--root',type=Path,default=Path(__file__).resolve().parent.parent)
p.add_argument('--cxx',default='clang++')
p.add_argument('--show-stale',action='store_true')
args=p.parse_args()
s=(args.root/'mod/src/xrafw.h').read_text(encoding='utf-8')
if args.show_stale and 'static bool temporalPending=' not in s:
 targets='static void nullTemporalViews(){}\n'+s[s.index('static bool targets(u32 w, u32 h, u32 W, u32 H)'):s.index('// the SRV pair (colour')]
else:
 views=s[s.index('enum : u32 { kNullTemporalUav='):s.index('static D3D12_GPU_DESCRIPTOR_HANDLE gpuAt(')]
 targets=views+s[s.index('static bool temporalPending='):s.index('// the SRV pair (colour')]
 assert 'h.ptr += (UINT64)temporalDescriptor(i) * srvStep;' in s
 assert 'hd.NumDescriptors = kNullTemporalSrv+1;' in s
 assert 'const bool tRun = temporalReady(tOn && !r3will);' in s
pso=s[s.index('\n',s.index('HRESULT hr = dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&psoR));')):s.index('// No extra source compilation on cache misses.')]
assert 'bl[11]' in pso and 'psoR2' in pso
code=r"""
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <cstdio>
#undef IID_PPV_ARGS
#define IID_PPV_ARGS(x) (x)
using u32=uint32_t;
struct R {
 DXGI_FORMAT format;
 D3D12_RESOURCE_DESC desc{};
 D3D12_RESOURCE_DESC GetDesc(){return desc;}
 void Release(){delete this;}
};
#define ID3D12Resource R
R *mapT,*emT,*outT[2],*outD[2],*compT[2],*outN,*mtT,*miT,*tfT,*psoR2;
u32 mapW,mapH,outW,outH,tGen;
int outNTex;
struct EmKey{}emLast;
struct K{bool ok;}lastKey[2];
int waits;
bool idle=true;
bool gpuIdle(){++waits;return idle;}
void logf(const char*,...){}
enum {kMapUav,kMapSrv,kEUav,kESrv,kMTUav,kMTSrv,kMIUav,kMISrv,kTFUav,kOutSrv,kOutDSrv,kHeap=32};
int cpuAt(int x){return x;}
int rtvAt(int x){return x;}
DXGI_FORMAT psoFmt;
struct Device {
 bool failPSO=false;
 int countdown=-1,attempts=0;
 R* view[34]{};unsigned writes[34]{};
 void put(R*r,int i){assert(i>=0 && i<34);view[i]=r;++writes[i];}
 HRESULT CreateCommittedResource(const D3D12_HEAP_PROPERTIES*,D3D12_HEAP_FLAGS,const D3D12_RESOURCE_DESC*d,
        D3D12_RESOURCE_STATES,const D3D12_CLEAR_VALUE*,R**out){
  ++attempts;
  if(--countdown==0){*out=nullptr;return E_OUTOFMEMORY;}
  *out=new R{d->Format,*d};return S_OK;
 }
 HRESULT CreateGraphicsPipelineState(const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d,R** out){
  if(failPSO){*out=nullptr;return E_FAIL;}
  *out=new R{d->RTVFormats[0]};return S_OK;
 }
 void CreateUnorderedAccessView(R*r,void*,D3D12_UNORDERED_ACCESS_VIEW_DESC*u,int i){
  if(i>=kHeap)assert(!r && u->Format==DXGI_FORMAT_R32_UINT && i==kHeap);
  put(r,i);
 }
 void CreateShaderResourceView(R*r,D3D12_SHADER_RESOURCE_VIEW_DESC*v,int i){
  if(i>=kHeap)assert(!r && v->Format==DXGI_FORMAT_R32_UINT && i==kHeap+1);
  put(r,i);
 }
 void CreateRenderTargetView(R* r,D3D12_RENDER_TARGET_VIEW_DESC* v,int){assert(r->format==v->Format);}
} device,*dev=&device;
struct Blob {void* GetBufferPointer(){return nullptr;} size_t GetBufferSize(){return 0;}};
void makeR2(bool compiled){
 D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
 pd.RTVFormats[0]=psoFmt;
 Blob b,*bl[12]{};
 if(compiled)bl[11]=&b;
 HRESULT hr=S_OK;
""" + pso + '\n}\n'+targets+r"""
int main(){
 constexpr auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,bgra=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,hdr=DXGI_FORMAT_R10G10B10A2_UNORM;
 auto same=[](){return targets(1792,1920,2696,2880);};
 auto matches=[](){return outT[0]&&outT[1]&&outT[0]->format==psoFmt&&outT[1]->format==psoFmt;};
 nullTemporalViews();
 psoFmt=rgba;makeR2(true);
 assert(psoR2 && psoR2->format==rgba && same() && matches() && waits==1);
 compT[1]=new R{rgba};lastKey[0].ok=lastKey[1].ok=true;
 assert(same() && matches() && waits==1 && lastKey[0].ok);
 psoFmt=hdr;makeR2(false);
 bool r2stale=psoR2!=nullptr;
 bool wrong=same() && !matches();
 printf("stale R2 %d, wrong same-size eye format %d\n",int(r2stale),int(wrong));
#if STALE_CONTROL
 assert(wrong && r2stale);
#else
 assert(!wrong && !r2stale && matches() && waits==2 && !compT[1]);
 assert(!lastKey[0].ok && !lastKey[1].ok);
 idle=false;psoFmt=bgra;assert(!same() && !matches());
 idle=true;assert(same() && matches());
 makeR2(true);assert(psoR2 && psoR2->format==bgra);
 dev->failPSO=true;psoFmt=rgba;makeR2(true);assert(!psoR2);
 dev->failPSO=false;makeR2(true);assert(psoR2 && psoR2->format==rgba);
 // Inject at map, edge, either color, or all three depth allocations.
 for(int i=1;i<=10;i++){
  psoFmt=i%2?rgba:bgra;dev->countdown=i;
  const bool optional=i>=3&&i<=5;
  assert(same()==optional);dev->countdown=-1;
  assert(same() && matches());
  int before=waits;assert(same() && waits==before);
 }
 int before=waits;
 assert(targets(1792,1920,2274,2432) && waits==before+1 && matches());
 assert(targets(1792,1920,2274,2432) && waits==before+1);
 assert(targets(1536,1664,2274,2432) && waits==before+2);
 puts("PASS format transitions, no redundant waits, idle refusal, R2 rejection, 10 resource refusals and retries, resize");
 // Full route before a dormant R3 generation. Both map and index, then tile flags.
 assert(mtT && miT && tfT && !temporalPending && temporalReady(true));
 for(int failure=3;failure>=0;--failure){
  const u32 w=1799+failure, h=1919+failure;
  tGen=5;const int alloc=dev->attempts;
  assert(targets(w,h,2696,2880,true) && temporalPending && !mtT && !miT && !tfT && !tGen);
  assert(dev->attempts==alloc+7);
  const int entry=waits;
  const auto written=dev->writes[kMTSrv];
  for(u32 i=0;i<kHeap;++i){
   const auto expected=i==kMTSrv || i==kMISrv ? kHeap+1 : i==kMTUav || i==kMIUav ? kHeap : i;
   assert(temporalDescriptor(i)==expected);
  }
  for(int draw=0;draw<4096;++draw){
   assert(!temporalReady(false));
   assert(targets(w,h,2696,2880,true) && targets(w,h,2696,2880));
  }
  assert(temporalPending && dev->attempts==alloc+7 && waits==entry);
  dev->countdown=failure?failure:-1;
  assert(temporalReady(true)==!failure && !temporalPending);
  dev->countdown=-1;
  const int after=dev->attempts;
  assert(after==alloc+7+(failure?failure:3));
  if(failure){
   assert(!mtT && !miT && !tfT && !tGen && dev->writes[kMTSrv]==written);
   assert(temporalDescriptor(kMTSrv)==kHeap+1);
  }else{
   assert(dev->writes[kMTSrv]==written+1 && !tGen);
   assert(dev->view[kMTSrv]==mtT && dev->view[kMISrv]==miT);
   assert(dev->view[kMTUav]==mtT && dev->view[kMIUav]==miT && dev->view[kTFUav]==tfT);
   for(auto* r:{mtT,miT,tfT}){
    auto d=r->GetDesc();assert(d.Format==DXGI_FORMAT_R32_UINT && d.Flags==D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    assert(d.Width==(r==tfT?(w+7)/8:w) && d.Height==(r==tfT?(h+7)/8:h));
   }
   for(u32 i=0;i<kHeap;++i)assert(temporalDescriptor(i)==i);
  }
  for(int draw=0;draw<4096;++draw)assert(temporalReady(true)==!failure);
  assert(dev->attempts==after && waits==entry);
  assert(dev->writes[kHeap]==1 && dev->writes[kHeap+1]==1);
 }
 puts("PASS AFW dormant targets, 16384 skipped requests, first activation, 3 partial failures, 16384 repeats, size and permanent null descriptor checks");
#endif
}
"""
with tempfile.TemporaryDirectory() as work:
 root=Path(work)
 cpp=root/'check.cpp'
 exe=root/'check.exe'
 cpp.write_text(code, encoding='utf-8')
 subprocess.run([args.cxx,'-std=c++17','-static',f'-DSTALE_CONTROL={int(args.show_stale)}',cpp,'-o',exe],check=True)
 subprocess.run([exe],check=True)
