// Actual production transparency ownership shader versus CPU reference.
// Headless D3D11; no game, window or VR session.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#undef far
#define AFW_PIXEL_WORLD_PROBE
#include "afwseed.h"
#include "shader_initializer.inc"
namespace baseline {
#include "shader_baseline.inc"
}
using namespace afwref;
static void check(HRESULT h){if(FAILED(h)){printf("D3D failure %08lx\n",h);exit(2);}}
int main(int argc,char **argv){
 ID3D11Device *device=nullptr;ID3D11DeviceContext *ctx=nullptr;D3D_FEATURE_LEVEL level;
 check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&level,&ctx));
 ID3D11VertexShader *vs=nullptr;ID3D11PixelShader *ps=nullptr;
 ID3D11PixelShader *basePS=nullptr;
 if(argc>1){ID3DBlob *code=nullptr;check(D3DCompile(baseline::kSrc,sizeof baseline::kSrc-1,"baseline",nullptr,nullptr,"ps3","ps_5_0",0,0,&code,nullptr));check(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&basePS));code->Release();}
 for(int i=0;i<2;i++){ID3DBlob *code=nullptr,*errors=nullptr;auto hr=D3DCompile(kSrc,sizeof kSrc-1,"parity",nullptr,nullptr,i?"ps3":"vs",i?"ps_5_0":"vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);if(FAILED(hr)&&errors)printf("%s",(char*)errors->GetBufferPointer());check(hr);
 if(i)check(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps));else check(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&vs));code->Release();if(errors)errors->Release();}
 int failures=0;
 // 4–6 move opaque silhouettes across a static surface. Verify both edges
 // and the unmarked leading-edge fallback when either mask is unavailable.
 for(int mode=0;mode<7;mode++)for(int axis:{0,1})for(int shift:{-2,0,2})for(int phase=0;phase<4;phase++){
  const int W=argc>1?atoi(argv[1]):64,H=argc>2?atoi(argv[2]):W/2;float constants[128]{};
  for(int c=0;c<3;c++){float *p=constants+20*c;p[3]=.1f;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;}
  // At 8m the original translation puts a point-sampled movement bit
  // exactly on a texel boundary, whose side varies with CPU/GPU rounding.
  // Exercise a fractional 5/8-pixel reprojection for the movement cases.
  const float translation=mode>=4?5.0f:4.0f;
  constants[axis]=constants[20+axis]=shift*(axis?-translation/H:translation/W);for(int i=60;i<68;i++)constants[i]=(i%2)?H:W;
  constants[75]=mode==3?0.f:1.f;constants[83]=mode==2?0.f:2.f;constants[84]=.35f;
  const bool moving=mode>=4;
  constants[78]=(moving && mode!=5)?1.f:0.f;
  constants[95]=(moving && mode!=6)?1.f:0.f;
  std::vector<u32> depth(W*H,asU(mode==1?0.f:.0125f)&~63u),heldDepth=depth;
  std::vector<float> rgb(W*H*3,.2f),rgba(W*H*4,.2f),heldRgb=rgb,heldRgba=rgba;
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){
    int i=y*W+x,p=axis?y:x;
    if(p>=16+phase&&p<20+phase){depth[i]|=moving?16u:15u;rgb[3*i]=rgba[4*i]=1;}
    if(p>=24+phase&&p<28+phase){heldDepth[i]|=moving?16u:15u;heldRgb[3*i+2]=heldRgba[4*i+2]=1;}
  }
  Src src{},held{};src.d={W,H,depth.data()};src.c={W,H,rgb.data()};held.d={W,H,heldDepth.data()};held.c={W,H,heldRgb.data()};
  afwseed::SCfg cfg;cfg.disabled=getenv("AFW_DISABLED")?(uint32_t)strtoul(getenv("AFW_DISABLED"),nullptr,0):0;cfg.grid=3;
  cfg.heldMoveBit=constants[95]>.5f;
  afwseed::SrcCam cam{&src,0,W,H,.1f,true,.6f};afwseed::SStats stats;std::vector<afwseed::Seed> seeds;
  afwseed::seedMap(K{constants},cam,W/2,H/2,cfg,seeds,stats,0);
  std::vector<float> packed(seeds.size()*4);for(size_t i=0;i<seeds.size();i++){auto &s=seeds[i];packed[4*i]=s.u;packed[4*i+1]=s.v;packed[4*i+2]=std::isfinite(s.z)?s.z:1e30f;packed[4*i+3]=s.ok?float(1|(s.sheet?2:0)|(s.fg?4:0))+s.key*.999f:0;}
  Out expected;afwseed::SStats resolved;afwseed::warpS(constants,src,held,true,true,cfg,expected,resolved);
  std::vector<IUnknown*> cleanup;
  auto texture=[&](int w,int h,DXGI_FORMAT fmt,const void *data,int stride,UINT bind){D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=fmt;d.BindFlags=bind;D3D11_SUBRESOURCE_DATA init{data,(UINT)(w*stride),0};ID3D11Texture2D *t=nullptr;check(device->CreateTexture2D(&d,data?&init:nullptr,&t));cleanup.push_back(t);return t;};
  auto srv=[&](ID3D11Texture2D *t){ID3D11ShaderResourceView *v=nullptr;check(device->CreateShaderResourceView(t,nullptr,&v));cleanup.push_back(v);return v;};
  auto *color=srv(texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,rgba.data(),16,D3D11_BIND_SHADER_RESOURCE));
  auto *dep=srv(texture(W,H,DXGI_FORMAT_R32_FLOAT,depth.data(),4,D3D11_BIND_SHADER_RESOURCE));
  auto *heldColor=srv(texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,heldRgba.data(),16,D3D11_BIND_SHADER_RESOURCE));
  auto *heldDep=srv(texture(W,H,DXGI_FORMAT_R32_FLOAT,heldDepth.data(),4,D3D11_BIND_SHADER_RESOURCE));
  auto *seed=srv(texture(W/2,H/2,DXGI_FORMAT_R32G32B32A32_FLOAT,packed.data(),16,D3D11_BIND_SHADER_RESOURCE));
  ID3D11ShaderResourceView *views[11]={color,heldDep,heldColor,nullptr,dep,nullptr,nullptr,nullptr,nullptr,seed,seed};
  auto *out=texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,nullptr,16,D3D11_BIND_RENDER_TARGET);
  auto *outDepth=texture(W,H,DXGI_FORMAT_R32_FLOAT,nullptr,4,D3D11_BIND_RENDER_TARGET);
  ID3D11RenderTargetView *rt[2]{};check(device->CreateRenderTargetView(out,nullptr,&rt[0]));check(device->CreateRenderTargetView(outDepth,nullptr,&rt[1]));cleanup.push_back(rt[0]);cleanup.push_back(rt[1]);
  auto buffer=[&](UINT size,UINT bind,const void *data){D3D11_BUFFER_DESC d{};d.ByteWidth=size;d.BindFlags=bind;D3D11_SUBRESOURCE_DATA init{data,0,0};ID3D11Buffer *b=nullptr;check(device->CreateBuffer(&d,data?&init:nullptr,&b));cleanup.push_back(b);return b;};
  const u32 zero[32]{};const u32 which[4]={cfg.disabled|16u|2048u|4096u,0,0,0};ID3D11Buffer *cb[2]={buffer(sizeof constants,D3D11_BIND_CONSTANT_BUFFER,constants),buffer(16,D3D11_BIND_CONSTANT_BUFFER,which)};
  auto *counters=buffer(sizeof zero,D3D11_BIND_UNORDERED_ACCESS,zero);D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};ud.Format=DXGI_FORMAT_R32_UINT;ud.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;ud.Buffer.NumElements=32;ID3D11UnorderedAccessView *uav=nullptr;check(device->CreateUnorderedAccessView(counters,&ud,&uav));cleanup.push_back(uav);
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;ID3D11SamplerState *sampler=nullptr;check(device->CreateSamplerState(&sd,&sampler));cleanup.push_back(sampler);
  D3D11_VIEWPORT vp{0,0,(float)W,(float)H,0,1};ctx->RSSetViewports(1,&vp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs,nullptr,0);ctx->PSSetShader(ps,nullptr,0);ctx->PSSetShaderResources(0,11,views);ctx->PSSetConstantBuffers(0,2,cb);ctx->PSSetSamplers(0,1,&sampler);ctx->OMSetRenderTargetsAndUnorderedAccessViews(2,rt,nullptr,2,1,&uav,nullptr);ctx->Draw(3,0);
  D3D11_TEXTURE2D_DESC rd{};out->GetDesc(&rd);rd.BindFlags=0;rd.Usage=D3D11_USAGE_STAGING;rd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ID3D11Texture2D *read=nullptr;check(device->CreateTexture2D(&rd,nullptr,&read));cleanup.push_back(read);ctx->CopyResource(read,out);D3D11_MAPPED_SUBRESOURCE map{};check(ctx->Map(read,0,D3D11_MAP_READ,0,&map));
  int mismatches=0,recovered=0,ghost=0;float maxError=0;
  for(int y=2;y<H-2;y++)for(int x=2;x<W-2;x++){const float *actual=(const float*)((const char*)map.pData+y*map.RowPitch)+4*x;float error=0;for(int c=0;c<3;c++)error=fmaxf(error,fabsf(actual[c]-expected.c[(y*W+x)*3+c]));maxError=fmaxf(maxError,error);mismatches+=error>1.0f/255;bool truth=(axis?y:x)==16+phase+shift;recovered+=truth&&actual[0]>.55f;ghost+=!truth&&actual[0]>.55f;}
  const int expectedCount=axis?W-4:H-4;
  // Uniform depth, zero camera shift. Check truth independently of the CPU mirror.
  if(moving && shift==0) {
    const bool expectFresh=mode==4 && cfg.enabled(afw_live::MovingWorld);
    failures+=((recovered==expectedCount)!=expectFresh || (!expectFresh && recovered!=0));
  }
  ctx->Unmap(read,0);printf("GPU trans mode %d axis %d shift %d phase %d: CPU differences %d max %.6f\n",mode,axis,shift,phase,mismatches,maxError);failures+=mismatches!=0;
  if(argc>1) {
    for(int pass=0;pass<2;pass++) {
      ID3D11Query *disjoint=nullptr,*start=nullptr,*end=nullptr;D3D11_QUERY_DESC qd{D3D11_QUERY_TIMESTAMP_DISJOINT,0};check(device->CreateQuery(&qd,&disjoint));qd.Query=D3D11_QUERY_TIMESTAMP;check(device->CreateQuery(&qd,&start));check(device->CreateQuery(&qd,&end));
      ctx->PSSetShader(pass?ps:basePS,nullptr,0);for(int i=0;i<4;i++)ctx->Draw(3,0);
      ctx->Begin(disjoint);ctx->End(start);for(int i=0;i<32;i++)ctx->Draw(3,0);ctx->End(end);ctx->End(disjoint);ctx->Flush();
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT timing{};const auto began=GetTickCount64();HRESULT hr;
      while((hr=ctx->GetData(disjoint,&timing,sizeof timing,0))==S_FALSE){if(GetTickCount64()-began>10000)return 3;Sleep(1);}check(hr);
      UINT64 a=0,b=0;check(ctx->GetData(start,&a,sizeof a,0));check(ctx->GetData(end,&b,sizeof b,0));
      printf("GPU %dx%d %s: %.4f ms/draw, disjoint %d\n",W,H,pass?"prototype":"baseline",timing.Frequency?1000.0*(b-a)/timing.Frequency/32:0,timing.Disjoint);
      disjoint->Release();start->Release();end->Release();
    }
  }
  ctx->ClearState();for(auto *p:cleanup)p->Release();if(argc>1)return failures?1:0;
 }
 ps->Release();vs->Release();ctx->Release();device->Release();return failures?1:0;
}

