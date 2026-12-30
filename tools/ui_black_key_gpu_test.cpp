#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cassert>
#include <cmath>
#include <cstring>
#include <initializer_list>
using u32=unsigned int; using u64=unsigned long long;
#include "../mod/src/afw_hud.h"
static ID3D12Device *dev=nullptr;
static void logf(const char*,...){}
#include "../mod/src/xrkey.h"
#include "../mod/src/hud_swapchain_format.h"
#define OK(x) assert(SUCCEEDED(x))
int main(){
 OK(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
 ID3D12CommandQueue *q=nullptr;D3D12_COMMAND_QUEUE_DESC qd{};OK(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)));
 ID3D12CommandAllocator *a=nullptr;OK(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)));
 ID3D12GraphicsCommandList *c=nullptr;OK(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,a,nullptr,IID_PPV_ARGS(&c)));
 ID3D12Fence *f=nullptr;OK(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&f)));HANDLE ev=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 auto resource=[&](D3D12_RESOURCE_DESC d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES st){D3D12_HEAP_PROPERTIES hp{};hp.Type=type;ID3D12Resource*r=nullptr;OK(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,st,nullptr,IID_PPV_ARGS(&r)));return r;};
 const UINT n=64;D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=td.Height=n;td.DepthOrArraySize=td.MipLevels=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.SampleDesc.Count=1;
 auto src=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);td.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;auto dst=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_SOURCE);
 D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=n*n*4;bd.Height=bd.DepthOrArraySize=bd.MipLevels=1;bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 auto up=resource(bd,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ),rb=resource(bd,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
 unsigned char *p;OK(up->Map(0,nullptr,(void**)&p));for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){auto i=(y*n+x)*4;p[i]=p[i+1]=p[i+2]=(x<n/2?0:255);p[i+3]=255;}up->Unmap(0,nullptr);
 D3D12_TEXTURE_COPY_LOCATION upload{up,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};upload.PlacedFootprint.Footprint={DXGI_FORMAT_R8G8B8A8_UNORM,n,n,1,256};D3D12_TEXTURE_COPY_LOCATION input{src,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};c->CopyTextureRegion(&input,0,0,0,&upload,nullptr);

 auto bar=[&](ID3D12Resource*r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){D3D12_RESOURCE_BARRIER v{};v.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;v.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};c->ResourceBarrier(1,&v);};
 bar(src,D3D12_RESOURCE_STATE_COPY_DEST,(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE));
 ID3D12DescriptorHeap *rtv=nullptr;D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=2;OK(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&rtv)));
 auto handle=rtv->GetCPUDescriptorHandleForHeapStart();dev->CreateRenderTargetView(dst,nullptr,handle);
 ID3D12Resource* sources[GV_UITEX]={src,src,src};
 UINT64 serial=0;
 for(bool full : {false,true}) {
  bar(dst,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
  assert(key::draw(c,sources,0,1,handle,n,n,DXGI_FORMAT_R8G8B8A8_UNORM,false,full));
  bar(dst,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
  auto out=upload;out.pResource=rb;D3D12_TEXTURE_COPY_LOCATION target{dst,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};c->CopyTextureRegion(&out,0,0,0,&target,nullptr);
  OK(c->Close());ID3D12CommandList *lists[]={c};q->ExecuteCommandLists(1,lists);OK(q->Signal(f,++serial));OK(f->SetEventOnCompletion(serial,ev));assert(WaitForSingleObject(ev,10000)==WAIT_OBJECT_0);
  OK(rb->Map(0,nullptr,(void**)&p));
  for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){auto i=(y*n+x)*4;assert(p[i+3]==(x<n/2&&!full?0:255));assert(p[i]==(x<n/2?0:255));}
  rb->Unmap(0,nullptr);OK(a->Reset());OK(c->Reset(a,nullptr));
 }
 puts("PASS actual UI shader: HUD black keys out; cinematic black and white remain opaque");
 // Production uses an sRGB RTV. Check individual texels, fine glyph-like
 // strokes and midtones: black/white alone cannot catch double gamma or blur.
 unsigned char expected[n*n*4];
 for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){
  auto i=(y*n+x)*4;
  unsigned char v=(x==17 || y==31)?255:((x+y)&1?224:96);
  expected[i]=expected[i+1]=expected[i+2]=v;expected[i+3]=255;
  // The UI renderer can store an additive glow at zero alpha. Exercise
  // partial glyph coverage, a dark translucent shadow and transparent color.
  if(y==27 && x>4 && x<57){expected[i]=248;expected[i+1]=139;expected[i+2]=43;expected[i+3]=0;}
  if(x==29 && y>4 && y<56){expected[i]=255;expected[i+1]=224;expected[i+2]=133;expected[i+3]=4*y;}
  if(y==33 && x>4 && x<57){expected[i]=27;expected[i+1]=11;expected[i+2]=1;expected[i+3]=164;}
 }
 OK(up->Map(0,nullptr,(void**)&p));memcpy(p,expected,sizeof expected);up->Unmap(0,nullptr);
 bar(src,(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),D3D12_RESOURCE_STATE_COPY_DEST);
 c->CopyTextureRegion(&input,0,0,0,&upload,nullptr);
 bar(src,D3D12_RESOURCE_STATE_COPY_DEST,(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE));
 D3D12_RENDER_TARGET_VIEW_DESC srgb{};srgb.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;srgb.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
 dev->CreateRenderTargetView(dst,&srgb,handle);
 const D3D12_RECT clip{0,10,30,50};
 const float sentinel[4]={1,0,1,1};
 const unsigned char outside[4]={255,0,255,255};
 for(bool full : {false,true}) for(bool partial : {false,true}){
  if(full && partial)continue;
  bar(dst,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
  if(partial)c->ClearRenderTargetView(handle,sentinel,0,nullptr);
  assert(key::draw(c,sources,0,1,handle,n,n,srgb.Format,full,full,full,false,partial?&clip:nullptr));
  bar(dst,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
  auto out=upload;out.pResource=rb;D3D12_TEXTURE_COPY_LOCATION target{dst,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};c->CopyTextureRegion(&out,0,0,0,&target,nullptr);
  OK(c->Close());ID3D12CommandList *lists[]={c};q->ExecuteCommandLists(1,lists);OK(q->Signal(f,++serial));OK(f->SetEventOnCompletion(serial,ev));assert(WaitForSingleObject(ev,10000)==WAIT_OBJECT_0);
  OK(rb->Map(0,nullptr,(void**)&p));
  for(UINT i=0;i<sizeof expected;i++){
   const LONG x=(i/4)%n,y=(i/4)/n;
   if(partial && (x<clip.left || x>=clip.right || y<clip.top || y>=clip.bottom))assert(p[i]==outside[i%4]);
   else assert(abs((int)p[i]-(int)expected[i])<=1);
  }
  rb->Unmap(0,nullptr);OK(a->Reset());OK(c->Reset(a,nullptr));
 }
 puts("PASS actual UI shader: sRGB midtones, strokes, additive glow and partial glyph alpha preserved in HUD and cinematic paths");
 // Room-only dark backing. Exercise all four edges, the interior and
 // strokes at the edge. The full-view and explicit opt-outs stay untouched.
 for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){
  auto i=(y*n+x)*4;
  expected[i]=expected[i+1]=expected[i+2]=x==11?225:x==12?4:x==14?2:0;
  expected[i+3]=x==13?185:x==14?255:119;
  // Empty texels and one additive channel at a time. All four must replace the old target.
  if(x>=15 && x<=18){expected[i+3]=0;if(x>15)expected[i+x-16]=119;}
 }
 OK(up->Map(0,nullptr,(void**)&p));memcpy(p,expected,sizeof expected);up->Unmap(0,nullptr);
 bar(src,(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),D3D12_RESOURCE_STATE_COPY_DEST);
 c->CopyTextureRegion(&input,0,0,0,&upload,nullptr);
 bar(src,D3D12_RESOURCE_STATE_COPY_DEST,(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE));
 for(int mode=0;mode<4;++mode){
  key::on=mode!=3;
  bar(dst,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
  c->ClearRenderTargetView(handle,sentinel,0,nullptr);
  assert(key::draw(c,sources,0,1,handle,n,n,srgb.Format,false,mode==2,false,false,nullptr,mode!=0));
  bar(dst,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
  auto out=upload;out.pResource=rb;D3D12_TEXTURE_COPY_LOCATION target{dst,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
  c->CopyTextureRegion(&out,0,0,0,&target,nullptr);
  OK(c->Close());ID3D12CommandList *lists[]={c};q->ExecuteCommandLists(1,lists);
  OK(q->Signal(f,++serial));OK(f->SetEventOnCompletion(serial,ev));assert(WaitForSingleObject(ev,10000)==WAIT_OBJECT_0);
  OK(rb->Map(0,nullptr,(void**)&p));
  for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){
   auto i=(y*n+x)*4;auto alpha=p[i+3];
   for(int k=0;k<3;++k)assert(abs(int(p[i+k])-int(expected[i+k]))<=1);
   if(x==14)assert(alpha==(mode>=2?255:10)); // pre-existing opaque black key, never rimmed
   else if(mode!=1 || (x>=11 && x<=18))assert(alpha==expected[i+3]);
   else {
    const float dx=40.f*(x<n/2?x:n-1-x)/n, dy=22.5f*(y<n/2?y:n-1-y)/n;
    const float d=fminf(1.f,fminf(dx,dy));
    assert(abs(int(alpha)-int(lroundf(119*d*d*(3-2*d))))<=1);
   }
  }
  rb->Unmap(0,nullptr);OK(a->Reset());OK(c->Reset(a,nullptr));
 }
 key::on=true;
 puts("PASS AFW dark rim, empty texel overwrite, zero-alpha glow, edge strokes, interiors, cinematic passthrough and black-key opt-out");
 // Production's separate HUD must work even if XR cannot create an image
 // in the game's native 10-bit format. Simulate advertised lists independently
 // of which headset (if any) is attached to this machine.
 using hud_swapchain::candidates;
 const auto ten=DXGI_FORMAT_R10G10B10A2_UNORM;
 const auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,bgra=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
 assert(candidates(ten,{40,29,91}).front()==rgba);
 assert(candidates(ten,{40,91}).front()==bgra);
 assert(candidates(ten,{91,24}).front()==ten);
 assert(candidates(ten,{40}).empty());
 assert(candidates(ten,{DXGI_FORMAT_R16G16B16A16_FLOAT}).front()==DXGI_FORMAT_R16G16B16A16_FLOAT);
 assert(candidates(DXGI_FORMAT_R8G8B8A8_UNORM,{91,29}).front()==rgba);
 assert(candidates(bgra,{91,29},rgba).front()==rgba);
 assert(candidates(rgba,{29,91},bgra).front()==bgra);
 assert(candidates(ten,{91,29,24},rgba).front()==rgba);
 assert(candidates(ten,{91,24},rgba).front()==ten);
 const auto fp16=DXGI_FORMAT_R16G16B16A16_FLOAT;
 assert(candidates(fp16,{29,10},rgba).front()==fp16);
 assert(candidates(DXGI_FORMAT_R16G16B16A16_TYPELESS,{91,10},bgra).front()==fp16);
 assert(candidates(fp16,{29,91},bgra).front()==bgra);
 assert(candidates(DXGI_FORMAT_UNKNOWN,{91,29},rgba).empty());
 assert(hud_swapchain::overlayFormat(DXGI_FORMAT_B8G8R8A8_UNORM)==bgra);
 assert(hud_swapchain::overlayFormat(ten)==rgba);
 // 10-bit native HUD with a dark red damage overlay, and bright neutral
 // glyphs over it. Validate alpha and actual full-resolution pixel values
 // under both common XR target channel orders, including effects disabled.
 D3D12_RESOURCE_DESC packedDesc=td;
 packedDesc.Format=ten;packedDesc.Flags=D3D12_RESOURCE_FLAG_NONE;
 auto packed=resource(packedDesc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);
 OK(up->Map(0,nullptr,(void**)&p));
 for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){
  const bool edge=x<n/5||x>=n*4/5||y<n/5||y>=n*4/5;
  unsigned v=edge?400:5,g=edge?15:5,b=edge?10:5,alpha=3;
  if(x==25){v=g=b=800;} // one-pixel glyph
  if(x==26){v=g=b=500;alpha=1;} // nontrivial 2-bit alpha
  reinterpret_cast<unsigned*>(p)[y*n+x]=v|(g<<10)|(b<<20)|(alpha<<30);
 }
 up->Unmap(0,nullptr);
 auto packedUpload=upload;packedUpload.PlacedFootprint.Footprint.Format=ten;
 D3D12_TEXTURE_COPY_LOCATION packedLoc{packed,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
 c->CopyTextureRegion(&packedLoc,0,0,0,&packedUpload,nullptr);
 bar(packed,D3D12_RESOURCE_STATE_COPY_DEST,(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE));
 ID3D12Resource* packedSources[GV_UITEX]={packed,packed,packed};
 for(const auto fmt : {rgba,bgra}){
  auto desc=td;desc.Format=fmt;
  auto converted=resource(desc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_SOURCE);
  dev->CreateRenderTargetView(converted,nullptr,handle);
  for(bool hide:{false,true})for(bool partial:{false,true}){
   key::on=false;key::hurtOff=hide;
   bar(converted,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
   if(partial)c->ClearRenderTargetView(handle,sentinel,0,nullptr);
   assert(key::draw(c,packedSources,0,2,handle,n,n,fmt,true,false,false,true,partial?&clip:nullptr));
   bar(converted,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
   auto read=upload;read.pResource=rb;read.PlacedFootprint.Footprint.Format=fmt;
   D3D12_TEXTURE_COPY_LOCATION color{converted,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
   // Both the wrist and the world atlas copy from this converted panel. Verify
   // the real box copy and removal using the same formats and resource states.
   // Seed a previous image around the new, narrower crop. Filter taps
   // just past imageRect must find no color, even at partial glyph alpha.
   auto cutout=resource(desc,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RENDER_TARGET);
   auto art=handle;art.ptr+=dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
   dev->CreateRenderTargetView(cutout,nullptr,art);
   c->ClearRenderTargetView(art,sentinel,0,nullptr);
   D3D12_RECT border[4];const int32_t xywh[]={25,16,2,32};
   const auto count=afw_hud::border(xywh,n,n,border);assert(count==4);
   const float zero[4]={};c->ClearRenderTargetView(art,zero,count,border);
   bar(cutout,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
   D3D12_TEXTURE_COPY_LOCATION piece{cutout,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
   const D3D12_BOX box{25,16,0,27,48,1};
   c->CopyTextureRegion(&piece,box.left,box.top,0,&color,&box);
   bar(cutout,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);
   auto cropRead=resource(bd,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
   auto cropOut=read;cropOut.pResource=cropRead;
   c->CopyTextureRegion(&cropOut,0,0,0,&piece,nullptr);
   bar(converted,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
   const D3D12_RECT hole{25,16,27,48};const float clear[4]={};
   c->ClearRenderTargetView(handle,clear,1,&hole);
   bar(converted,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
   c->CopyTextureRegion(&read,0,0,0,&color,nullptr);
   OK(c->Close());ID3D12CommandList *lists[]={c};q->ExecuteCommandLists(1,lists);
   OK(q->Signal(f,++serial));OK(f->SetEventOnCompletion(serial,ev));assert(WaitForSingleObject(ev,10000)==WAIT_OBJECT_0);
   OK(rb->Map(0,nullptr,(void**)&p));
   auto pixel=[&](UINT x,UINT y){return p+(y*n+x)*4;};
   assert(pixel(2,12)[3]==(hide?0:255)); // native game damage overlay
   if(partial)for(LONG y=0;y<LONG(n);y++)for(LONG x=0;x<LONG(n);x++)
    if(x<clip.left || x>=clip.right || y<clip.top || y>=clip.bottom)assert(!memcmp(pixel(x,y),outside,4));
   if(!partial)assert(pixel(2,2)[3]==(hide?0:255));
   assert(pixel(25,32)[3]==0 && pixel(26,32)[3]==0);
   rb->Unmap(0,nullptr);OK(cropRead->Map(0,nullptr,(void**)&p));
   assert(std::abs(int(pixel(25,32)[0])-199)<=2 && pixel(25,32)[3]==255);
   assert(std::abs(int(pixel(26,32)[0])-125)<=2 && pixel(26,32)[3]==85);
   const unsigned char transparent[4]={};
   for(UINT y=0;y<n;++y)for(UINT x=0;x<n;++x){
    if(x>=25 && x<27 && y>=16 && y<48)continue;
    const bool tap=x>=23 && x<29 && y>=14 && y<50;
    assert(!memcmp(pixel(x,y),tap?transparent:outside,4));
   }
   cropRead->Unmap(0,nullptr);cropRead->Release();cutout->Release();
   OK(a->Reset());OK(c->Reset(a,nullptr));
  }
  converted->Release();
 }
 puts("PASS AFW cropped and full HUD draws, SDR + RGB10A2, RGBA + BGRA, source strokes and outside sentinel");
 puts("PASS 10-bit HUD: negotiated RGBA/BGRA, full-resolution glyph, partial alpha, native damage removal, intact wrist/world crops, transparent borders and panel holes, filters disabled");
 return 0;
}
