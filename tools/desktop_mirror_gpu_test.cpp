#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cassert>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include "../mod/src/desktop_mirror.h"
#define OK(x) assert(SUCCEEDED(x))
int main(){
 ID3D12Device *dev=nullptr;OK(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
 ID3D12CommandQueue *q=nullptr;D3D12_COMMAND_QUEUE_DESC qd{};OK(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)));
 ID3D12CommandAllocator *a=nullptr;OK(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)));
 ID3D12GraphicsCommandList *c=nullptr;OK(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,a,nullptr,IID_PPV_ARGS(&c)));
 ID3D12Fence *f=nullptr;OK(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&f)));HANDLE ev=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 auto resource=[&](D3D12_RESOURCE_DESC d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES st){D3D12_HEAP_PROPERTIES hp{};hp.Type=type;ID3D12Resource*r=nullptr;OK(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,st,nullptr,IID_PPV_ARGS(&r)));return r;};
 const UINT n=64;D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=td.Height=n;td.DepthOrArraySize=td.MipLevels=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.SampleDesc.Count=1;
 auto src=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);td.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;auto dst=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_SOURCE);
 D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=n*n*4;bd.Height=bd.DepthOrArraySize=bd.MipLevels=1;bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 auto up=resource(bd,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ),rb=resource(bd,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
 unsigned char *p;OK(up->Map(0,nullptr,(void**)&p));for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){auto i=(y*n+x)*4;p[i]=x*4;p[i+1]=y*4;p[i+2]=77;p[i+3]=x%2?93:0;}up->Unmap(0,nullptr);
 D3D12_TEXTURE_COPY_LOCATION upload{up,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};upload.PlacedFootprint.Footprint={DXGI_FORMAT_R8G8B8A8_UNORM,n,n,1,256};D3D12_TEXTURE_COPY_LOCATION input{src,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};c->CopyTextureRegion(&input,0,0,0,&upload,nullptr);
 assert(desktop_mirror::draw(dev,c,src,dst,0,9.f/16.f,16.f/9.f,D3D12_RESOURCE_STATE_COPY_DEST));
 auto bar=[&](ID3D12Resource*r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){D3D12_RESOURCE_BARRIER v{};v.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;v.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};c->ResourceBarrier(1,&v);};
 bar(dst,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_SOURCE);auto out=upload;out.pResource=rb;D3D12_TEXTURE_COPY_LOCATION target{dst,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};c->CopyTextureRegion(&out,0,0,0,&target,nullptr);
 auto submit=[&](UINT64 value){OK(c->Close());ID3D12CommandList *lists[]={c};q->ExecuteCommandLists(1,lists);OK(q->Signal(f,value));OK(f->SetEventOnCompletion(value,ev));assert(WaitForSingleObject(ev,10000)==WAIT_OBJECT_0);};submit(1);
 OK(rb->Map(0,nullptr,(void**)&p));for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){auto i=(y*n+x)*4;const float sy=(.5f+((y+.5f)/n-.5f)*(9.f/16.f))*n-.5f;assert(abs((int)p[i]-(int)x*4)<=1);assert(fabsf(p[i+1]-sy*4)<1.1f);assert(p[i+2]==77&&p[i+3]==255);}rb->Unmap(0,nullptr);
 OK(a->Reset());OK(c->Reset(a,nullptr));bar(src,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);c->CopyTextureRegion(&out,0,0,0,&input,nullptr);submit(2);
 OK(rb->Map(0,nullptr,(void**)&p));for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){auto i=(y*n+x)*4;assert(p[i]==x*4&&p[i+1]==y*4&&p[i+2]==77&&p[i+3]==(x%2?93:0));}rb->Unmap(0,nullptr);
 // Resized non-16:9 windows must letterbox, not stretch the recording image.
 UINT64 serial=3;
 for(float aspect : {1.f,32.f/9.f}) {
  OK(a->Reset());OK(c->Reset(a,nullptr));
  assert(desktop_mirror::draw(dev,c,src,dst,(int)(serial%3),9.f/16.f,aspect,D3D12_RESOURCE_STATE_COPY_SOURCE));
  bar(dst,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_SOURCE);
  c->CopyTextureRegion(&out,0,0,0,&target,nullptr);submit(serial++);
  OK(rb->Map(0,nullptr,(void**)&p));
  const auto pixel=[&](UINT x,UINT y){return p+(y*n+x)*4;};
  const auto edge=aspect<16.f/9.f?pixel(n/2,0):pixel(0,n/2);
  assert(edge[0]==0&&edge[1]==0&&edge[2]==0&&edge[3]==255);
  const auto center=pixel(n/2,n/2);assert(center[2]==77&&center[3]==255);
  rb->Unmap(0,nullptr);
  // draw restores the source to COMMON; prepare the declared next state.
  OK(a->Reset());OK(c->Reset(a,nullptr));bar(src,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);submit(serial++);
 }
 puts("PASS GPU mirror: opaque desktop from zero/partial alpha, 16:9 crop, source unchanged, square/ultrawide letterboxing, descriptor-ring reuse");
 return 0;
}
