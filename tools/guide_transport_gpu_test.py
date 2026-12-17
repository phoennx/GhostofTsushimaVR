"""Compile the production copy block and read back each actual GPU pixel."""
from pathlib import Path
import argparse,subprocess
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--out',type=Path,default=root/'build'/'guide_transport_gpu_test')
a=parser.parse_args()
a.out.mkdir(exist_ok=True,parents=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
s=(root/'mod/src/gotvr.cpp').read_text(encoding='utf-8')
gate=s[s.index("    const u32 ds=dep::seq.load();"):s.index("    bool nhBit = false; const int nhLi")]
body=gate+s[s.index("    {   // 0.18.89 the depth layer: this frame's depth"):s.index("    const int obLi = g_cfg.xr")]
head=r'''
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <windows.h>
#include "shadow_history_copy.h"
#include "eye_image_geometry.h"
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <cassert>
#include <initializer_list>
using Microsoft::WRL::ComPtr;
using u32=uint32_t;using u64=uint64_t;
static void check(HRESULT h){if(FAILED(h)){std::printf("HRESULT %08lx\n",(unsigned long)h);std::exit(1);}}
namespace dep {
 ID3D12Resource *scratch,*mvScratch;u32 sw,sh,mvW,mvH;
 std::atomic<u32> seq{100},mvSeq{100};std::atomic<u32> captureRenderFrame{0};float nearM=.1f;
}
namespace mvfix{std::atomic<u64> moveSeq{100};}
namespace trans{std::atomic<u64> coverSeq{UINT64_MAX};}
namespace rsz{std::atomic<u64> computedSize;}
std::atomic<u64> mvSent,depSent,depMiss,depTrimmed,depWrongSize;
struct Share{
 u32 depthW[1],depthH[1],depthFrame[1],mvW[1],mvH[1],mvFrame[1];
 float depthNear[1];
} data0,*S=&data0;
u32 depLastSeq=0,slotDep[1][4];bool slotHero[1],slotMove[1],slotCover[1];
struct{int xr=4;}g_cfg;
void transport(ID3D12GraphicsCommandList* cl,unsigned W,unsigned H,ID3D12Resource* z,ID3D12Resource* v,int route,int phase,bool stale=false){
 ID3D12Resource* dtex[1]={z},*mtex[1]={v};
 const bool nhBit=false,st=false;
 const unsigned frame=71+phase,ti=0;
 struct {bool valid,flat,nativePair;int phase;bool afwRender;}pk{true,false,route==0,phase,route==2};
 rsz::computedSize=(u64(W)<<32)+H;
 S->mvFrame[ti]=S->mvW[ti]=S->mvH[ti]=0;
 if(stale)depLastSeq=dep::seq;
''' +body+r'''
}
int main(){
 ComPtr<ID3D12Debug> debug;bool validation=SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));if(validation)debug->EnableDebugLayer();
 ComPtr<ID3D12Device> dev;check(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
 ComPtr<ID3D12InfoQueue> info;dev.As(&info);
 D3D12_COMMAND_QUEUE_DESC qd{};ComPtr<ID3D12CommandQueue> q;check(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)));
 auto run=[&](u32 sw,u32 sh,u32 w,u32 h,int route,int phase,bool ok,bool stale=false,bool wantMv=true,int drift=0){
 D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
 D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.DepthOrArraySize=1;td.MipLevels=1;td.SampleDesc.Count=1;
 ComPtr<ID3D12Resource> orig[2],dst[2],up[2],out[2];
 auto tex=[&](unsigned i,bool bank,ComPtr<ID3D12Resource>& t){
   td.Width=bank?sw:w;td.Height=bank?sh:h;
   td.Flags=D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
   if(bank&&!i)td.Flags=D3D12_RESOURCE_FLAGS(td.Flags|D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
   td.Format=bank?(i?DXGI_FORMAT_R16G16_TYPELESS:DXGI_FORMAT_R32_TYPELESS):(i?DXGI_FORMAT_R16G16_FLOAT:DXGI_FORMAT_R32_FLOAT);
   check(dev->CreateCommittedResource(&hp,bank?D3D12_HEAP_FLAG_NONE:D3D12_HEAP_FLAG_SHARED,&td,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&t)));
 };
 auto buf=[&](u64 size,bool upload,ComPtr<ID3D12Resource>& a){
   D3D12_RESOURCE_DESC b{};b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=size;b.Height=b.DepthOrArraySize=b.MipLevels=b.SampleDesc.Count=1;b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   D3D12_HEAP_PROPERTIES ht{};ht.Type=upload?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_READBACK;
   check(dev->CreateCommittedResource(&ht,D3D12_HEAP_FLAG_NONE,&b,upload?D3D12_RESOURCE_STATE_GENERIC_READ:D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&a)));
 };
 ComPtr<ID3D12CommandAllocator> allocator;
 ComPtr<ID3D12GraphicsCommandList> list;
 check(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));check(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)));
 auto* c=list.Get();
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT from[2]{},to[2]{};
 auto pattern=[&](int i,unsigned y,unsigned x){return u32(0x38000000u | ((i*23531u+phase*63521u+route*171u+x*37u+y*12067u)&0x7fffffu));};
 for(int i=0;i<2;i++){
   tex(i,true,orig[i]);u64 bytes=0;dev->GetCopyableFootprints(&td,0,1,0,&from[i],nullptr,nullptr,&bytes);buf(bytes,true,up[i]);
   tex(i,false,dst[i]);dev->GetCopyableFootprints(&td,0,1,0,&to[i],nullptr,nullptr,&bytes);buf(bytes,false,out[i]);
   unsigned char* data;check(up[i]->Map(0,nullptr,(void**)&data));
   for(u32 y=0;y<sh;++y){auto row=(u32*)(data+y*from[i].Footprint.RowPitch);for(u32 x=0;x<sw;++x)row[x]=pattern(i,y,x);}
   up[i]->Unmap(0,nullptr);D3D12_TEXTURE_COPY_LOCATION a{},b{};a.pResource=up[i].Get();a.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;a.PlacedFootprint=from[i];b.pResource=orig[i].Get();b.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   shadow_history::transition(c,b.pResource,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);c->CopyTextureRegion(&b,0,0,0,&a,nullptr);shadow_history::transition(c,b.pResource,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COMMON);
 }
 dep::scratch=orig[0].Get();dep::mvScratch=orig[1].Get();dep::sw=dep::mvW=sw;dep::sh=dep::mvH=sh;
 dep::seq++;dep::mvSeq=dep::seq.load()-!wantMv;mvfix::moveSeq=dep::seq.load();depLastSeq=0;
 S->depthW[0]=S->depthH[0]=511;slotHero[0]=slotMove[0]=true;
 dep::captureRenderFrame=71+phase+drift;
 trans::coverSeq=phase==0 ? uint64_t(dep::seq.load()) : UINT64_MAX;
 slotCover[0]=true;
 transport(c,w,h,dst[0].Get(),dst[1].Get(),route,phase,stale);
 auto width=ok?(w<sw?w:sw):0u,height=ok?(h<sh?h:sh):0u;
 assert(S->depthFrame[0]==(ok?71u:0u) && S->depthW[0]==width && S->depthH[0]==height && slotDep[0][2]==S->depthFrame[0]);
 assert(S->mvFrame[0]==(ok&&wantMv?71u:0u) && S->mvW[0]==(wantMv?width:0u) && S->mvH[0]==(wantMv?height:0u));
 assert(slotMove[0]==ok && !slotHero[0]);
 assert(slotCover[0]==(ok && route==2 && phase==0));
 if(ok)for(int i=0;i<1+wantMv;i++){
   D3D12_TEXTURE_COPY_LOCATION a{},b{};a.pResource=dst[i].Get();a.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;b.pResource=out[i].Get();b.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;b.PlacedFootprint=to[i];
   shadow_history::transition(c,a.pResource,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);c->CopyTextureRegion(&b,0,0,0,&a,nullptr);
 }
 check(c->Close());ID3D12CommandList* lists[]={c};q->ExecuteCommandLists(1,lists);
 ComPtr<ID3D12Fence> fence;check(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));check(q->Signal(fence.Get(),1));
 HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);check(fence->SetEventOnCompletion(1,event));assert(WaitForSingleObject(event,10000)==WAIT_OBJECT_0);CloseHandle(event);
 check(dev->GetDeviceRemovedReason());
 if(ok)for(int i=0;i<1+wantMv;i++){
    unsigned char* data;check(out[i]->Map(0,nullptr,(void**)&data));for(u32 y=0;y<height;++y){auto row=(u32*)(data+y*to[i].Footprint.RowPitch);for(u32 x=0;x<width;++x)assert(row[x]==pattern(i,y,x));}out[i]->Unmap(0,nullptr);
 }
 };
 run(3624,3872,3620,3872,0,0,true);
 for(unsigned j=0;j<3;++j)for(int ph=0;ph<=1;++ph){
  run(152,208,150,206,j,ph,true);
  run(216,216,216,216,j,ph,true);
  run(136,128,206,216,j,ph,true);
  run(208,216,206,216,j,ph,true,false,false);
  run(224,216,206,216,j,ph,false);
  run(208,216,206,216,j,ph,false,true);
  // A prior skipped publish made the sequence look fresh. The private
  // depth still belongs to another render. AFW must reject the guide.
  for(int drift:{-1,1})run(208,216,206,216,j,ph,j!=2,false,true,drift);
 }
 bool pass=true;
 if(info)for(UINT64 i=0;i<info->GetNumStoredMessages();i++){SIZE_T size=0;info->GetMessage(i,nullptr,&size);auto m=(D3D12_MESSAGE*)malloc(size);info->GetMessage(i,m,&size);if(m->Severity<=D3D12_MESSAGE_SEVERITY_ERROR){pass=false;puts(m->pDescription);}free(m);}
 printf("%s GPU: 49 actual production depth/velocity publication calls. All shared pixels including 3620x3872 match. Sent %llu, trimmed %llu, invalid %llu, misses %llu. Debug %s\n",pass?"PASS":"FAIL",depSent.load(),depTrimmed.load(),depWrongSize.load(),depMiss.load(),validation?"active":"unavailable");return pass?0:2;
}
'''
cpp=a.out/'shared_depth_transport.cpp'
exe=cpp.with_suffix('.exe')
cpp.write_text(head,encoding='utf8')
subprocess.run([cc,'-O2','-std=c++17','-static',cpp,'-I'+str(root/'mod/src'),*['-ld3d12', '-ldxgi', '-luuid'],'-o',exe],check=True)
subprocess.run([exe],check=True)
