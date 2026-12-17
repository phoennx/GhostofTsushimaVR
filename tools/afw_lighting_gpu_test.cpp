// Actual production moving own-eye shading shader versus CPU reference.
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
 for(int mode=0;mode<8;mode++)for(int axis:{0,1})for(int shift:{-2,0,2})for(int phase=0;phase<4;phase++){
  const int W=argc>1?atoi(argv[1]):mode==7?256:64,H=argc>2?atoi(argv[2]):W/2;float constants[128]{};
  for(int c=0;c<3;c++){float *p=constants+20*c;p[3]=.1f;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;}
  constants[axis]=constants[20+axis]=shift*(axis?-4.0f/H:4.0f/W);for(int i=60;i<68;i++)constants[i]=(i%2)?H:W;
  constants[75]=mode==3?0.f:1.f;constants[83]=mode==2?0.f:2.f;constants[84]=.35f;
  constants[1]+=phase*.003f;constants[21]+=phase*.003f;
  constants[123]=mode==6?-1.f:getenv("AFW_LIGHT_OFF")?0.f:-2.f;
  afwseed::GripT g;g.mask=mode==4?0:mode==3?3:1;g.reach=1.2f;g.a[0][2]=g.b[0][2]=-.3f;g.q[0][3]=1;g.q[1][3]=1;
  if(mode==1){g.q[0][1]=sinf(.1f/2);g.q[0][3]=cosf(.1f/2);}
  if(mode==2)g.b[0][0]=.04f;
  if(mode==3){g.a[1][0]=.5f;g.a[1][2]=g.b[1][2]=-.3f;g.b[0][0]=.02f;}
  if(mode==7){g.mask=0;constants[0]=-.016f*shift;constants[20]=constants[40]=.016f*shift;constants[1]=constants[21]=0;constants[123]=0;}
  const bool hero=mode!=5;
  memcpy(constants+100,g.q[0],16);memcpy(constants+104,g.a[0],12);constants[107]=g.reach;
  memcpy(constants+108,g.b[0],12);constants[111]=float(g.mask);memcpy(constants+112,g.q[1],16);memcpy(constants+116,g.a[1],12);memcpy(constants+124,g.b[1],12);
  std::vector<u32> depth(W*H,(asU(.1f/.3f)&~63u)|32u),heldDepth=depth;
  std::vector<float> rgb(W*H*3),rgba(W*H*4),heldRgb(W*H*3),heldRgba(W*H*4);
  for(int i=0;i<W*H;i++){rgb[3*i]=rgba[4*i]=.9f;heldRgb[3*i+2]=heldRgba[4*i+2]=.9f;}
  // Tilted finite palm: mixed foreground/background seed triangles can refine
  // to a perfectly consistent, but wrong, background surface. Compare the
  // actual shader with CPU recovery for both policy settings.
  if(mode==7)for(int eye=0;eye<2;eye++)for(int y=0;y<H;y++)for(int x=0;x<W;x++){
    const float slopes[4]={-2.f,-1.f,1.f,2.f};
    const float slope=slopes[phase],dist=axis?.5f:.3f,ox=constants[20*eye];
    const float rx=2*(x+.5f)/W-1,ry=1-2*(y+.5f)/H,z=(dist+slope*ox)/(1-slope*rx);
    const bool hit=z>.05f && fabsf(ox+rx*z)<.075f && fabsf(ry*z)<.09f;const int i=y*W+x;
    (eye?heldDepth:depth)[i]=(asU(.1f/(hit?z:6.f))&~63u)|(hit?32u:0u);
    const int channel=eye?2:0;(eye?heldRgb:rgb)[3*i+channel]=(eye?heldRgba:rgba)[4*i+channel]=hit?.9f:0.f;
  }
  Src src{},held{};src.d={W,H,depth.data()};src.c={W,H,rgb.data()};held.d={W,H,heldDepth.data()};held.c={W,H,heldRgb.data()};
  afwseed::SCfg cfg;cfg.disabled=getenv("AFW_DISABLED")?(uint32_t)strtoul(getenv("AFW_DISABLED"),nullptr,0):0;cfg.grid=3;cfg.worldColorFootprint=cfg.enabled(afw_live::WorldColorFootprint);cfg.early=.5f;constants[99]=.5f;cfg.movingHandsOwn=mode!=7&&!getenv("AFW_LIGHT_OFF");cfg.handsStill=mode==6;std::vector<float> packed[2];
  for(int eye=0;eye<2;eye++){afwseed::SrcCam cam{eye?&held:&src,eye?CB_:CA_,W,H,.1f,hero,.6f};cam.g=eye?&g:nullptr;afwseed::SStats stats;std::vector<afwseed::Seed> seeds;
    afwseed::seedMap(K{constants},cam,W/2,H/2,cfg,seeds,stats,eye);
    packed[eye].resize(seeds.size()*4);for(size_t i=0;i<seeds.size();i++){auto &s=seeds[i];auto&p=packed[eye];p[4*i]=s.u;p[4*i+1]=s.v;p[4*i+2]=std::isfinite(s.z)?s.z:1e30f;p[4*i+3]=s.ok?float(1|(s.sheet?2:0)|(s.fg?4:0))+s.key*.999f:0;}
  }
  Out expected;afwseed::SStats resolved;afwseed::warpS(constants,src,held,hero,hero,cfg,expected,resolved,nullptr,0,&g);
  std::vector<IUnknown*> cleanup;
  auto texture=[&](int w,int h,DXGI_FORMAT fmt,const void *data,int stride,UINT bind){D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=fmt;d.BindFlags=bind;D3D11_SUBRESOURCE_DATA init{data,(UINT)(w*stride),0};ID3D11Texture2D *t=nullptr;check(device->CreateTexture2D(&d,data?&init:nullptr,&t));cleanup.push_back(t);return t;};
  auto srv=[&](ID3D11Texture2D *t){ID3D11ShaderResourceView *v=nullptr;check(device->CreateShaderResourceView(t,nullptr,&v));cleanup.push_back(v);return v;};
  auto *color=srv(texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,rgba.data(),16,D3D11_BIND_SHADER_RESOURCE));
  auto *dep=srv(texture(W,H,DXGI_FORMAT_R32_FLOAT,depth.data(),4,D3D11_BIND_SHADER_RESOURCE));
  auto *heldColor=srv(texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,heldRgba.data(),16,D3D11_BIND_SHADER_RESOURCE));
  auto *heldDep=srv(texture(W,H,DXGI_FORMAT_R32_FLOAT,heldDepth.data(),4,D3D11_BIND_SHADER_RESOURCE));
  auto *seed=srv(texture(W/2,H/2,DXGI_FORMAT_R32G32B32A32_FLOAT,packed[0].data(),16,D3D11_BIND_SHADER_RESOURCE));
  auto *seedHeld=srv(texture(W/2,H/2,DXGI_FORMAT_R32G32B32A32_FLOAT,packed[1].data(),16,D3D11_BIND_SHADER_RESOURCE));
  ID3D11ShaderResourceView *views[11]={color,heldDep,heldColor,nullptr,dep,nullptr,nullptr,nullptr,nullptr,seed,seedHeld};
  auto *out=texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,nullptr,16,D3D11_BIND_RENDER_TARGET);
  auto *outDepth=texture(W,H,DXGI_FORMAT_R32_FLOAT,nullptr,4,D3D11_BIND_RENDER_TARGET);
  ID3D11RenderTargetView *rt[2]{};check(device->CreateRenderTargetView(out,nullptr,&rt[0]));check(device->CreateRenderTargetView(outDepth,nullptr,&rt[1]));cleanup.push_back(rt[0]);cleanup.push_back(rt[1]);
  auto buffer=[&](UINT size,UINT bind,const void *data){D3D11_BUFFER_DESC d{};d.ByteWidth=size;d.BindFlags=bind;D3D11_SUBRESOURCE_DATA init{data,0,0};ID3D11Buffer *b=nullptr;check(device->CreateBuffer(&d,data?&init:nullptr,&b));cleanup.push_back(b);return b;};
  const u32 zero[32]{};const u32 which[4]={cfg.disabled|(hero?6144u:0u),0,0,0};ID3D11Buffer *cb[2]={buffer(sizeof constants,D3D11_BIND_CONSTANT_BUFFER,constants),buffer(16,D3D11_BIND_CONSTANT_BUFFER,which)};
  auto *counters=buffer(sizeof zero,D3D11_BIND_UNORDERED_ACCESS,zero);D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};ud.Format=DXGI_FORMAT_R32_UINT;ud.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;ud.Buffer.NumElements=32;ID3D11UnorderedAccessView *uav=nullptr;check(device->CreateUnorderedAccessView(counters,&ud,&uav));cleanup.push_back(uav);
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;ID3D11SamplerState *sampler=nullptr;check(device->CreateSamplerState(&sd,&sampler));cleanup.push_back(sampler);
  D3D11_VIEWPORT vp{0,0,(float)W,(float)H,0,1};ctx->RSSetViewports(1,&vp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs,nullptr,0);ctx->PSSetShader(ps,nullptr,0);ctx->PSSetShaderResources(0,11,views);ctx->PSSetConstantBuffers(0,2,cb);ctx->PSSetSamplers(0,1,&sampler);ctx->OMSetRenderTargetsAndUnorderedAccessViews(2,rt,nullptr,2,1,&uav,nullptr);ctx->Draw(3,0);
  D3D11_TEXTURE2D_DESC rd{};out->GetDesc(&rd);rd.BindFlags=0;rd.Usage=D3D11_USAGE_STAGING;rd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ID3D11Texture2D *read=nullptr;check(device->CreateTexture2D(&rd,nullptr,&read));cleanup.push_back(read);ctx->CopyResource(read,out);D3D11_MAPPED_SUBRESOURCE map{};check(ctx->Map(read,0,D3D11_MAP_READ,0,&map));
  int mismatches=0,recovered=0,ghost=0;float maxError=0;
  for(int y=2;y<H-2;y++)for(int x=2;x<W-2;x++){const float *actual=(const float*)((const char*)map.pData+y*map.RowPitch)+4*x;float error=0;for(int c=0;c<3;c++)error=fmaxf(error,fabsf(actual[c]-expected.c[(y*W+x)*3+c]));if(error>1.0f/255 && mismatches<3)printf("DIFF %d,%d actual %.3f %.3f %.3f expected %.3f %.3f\n",x,y,actual[0],actual[1],actual[2],expected.c[(y*W+x)*3],expected.c[(y*W+x)*3+2]);maxError=fmaxf(maxError,error);mismatches+=error>1.0f/255;bool truth=(axis?y:x)==16+phase+shift;recovered+=truth&&actual[0]>.55f;ghost+=!truth&&actual[0]>.55f;}
  const int expectedCount=axis?W-4:H-4;
  // Independent policy oracle: use deliberately different fresh/held colours.
  // Disabling moving shading must not disable the guide's still-only shading.
  if(shift==0 && phase==0 && (mode==6 || (mode==0 && (cfg.disabled&afw_live::MovingOwn)))) {
    const float *center=(const float*)((const char*)map.pData+(H/2)*map.RowPitch)+4*(W/2);
    const bool correct=mode==6 ? center[2]>.8f && center[0]<.01f : center[0]>.8f && center[2]<.01f;
    if(!correct){printf("POLICY FAIL: %s shading source\n",mode==6?"still own-eye":"moving fresh-eye");failures++;}
  }
  ctx->Unmap(read,0);printf("GPU lighting mode %d axis %d shift %d phase %d: CPU differences %d max %.6f\n",mode,axis,shift,phase,mismatches,maxError);failures+=mismatches!=0;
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

