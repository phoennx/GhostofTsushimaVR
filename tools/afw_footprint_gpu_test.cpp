// Actual production footprint helper against its CPU reference. No game or XR.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <string>
#include <vector>
#include "afwseed.h"
#include "shader_initializer.inc"
using namespace afwseed;
static void check(HRESULT hr) { if(FAILED(hr)){printf("D3D failure %08lx\n",hr);exit(2);} }
int main() {
 ID3D11Device *dev=nullptr;ID3D11DeviceContext *ctx=nullptr;
 check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
 std::string shader=kSrc;
 shader+=R"(
 float4 footprintTest(float4 p:SV_Position):SV_Target {
   bool b=(which&8192u)!=0u;
   float2 uv=p.xy/sz.xy*1.1-0.05;
   if ((which&2u)!=0u) uv=r3worldFillUV(b,p.xy/float2(128,80));
   float3 c=r3plain(b,uv);
   [branch] if ((which&1u)==0u && r3enabled(1073741824u) && (b?(which&4096u)!=0u:(which&2048u)!=0u)) c=r3footprint(b,uv,c);
   return float4(c,1);
 })";
 ID3D11VertexShader *vs=nullptr;ID3D11PixelShader *ps=nullptr;
 for(int i=0;i<2;i++) {ID3DBlob *code=nullptr,*err=nullptr;auto hr=D3DCompile(shader.data(),shader.size(),"footprint",nullptr,nullptr,i?"footprintTest":"vs",i?"ps_5_0":"vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&err);
  if(FAILED(hr)&&err)printf("%s",(char*)err->GetBufferPointer());check(hr);
  if(i)check(dev->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps));else check(dev->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&vs));code->Release();if(err)err->Release();}
 int failures=0,changed=0,cases=0,rescued[2]{};float maxError=0;
 for(int shape=0;shape<3;shape++)for(int pattern=0;pattern<3;pattern++)for(int mode=0;mode<32;mode++) {
  const int cw=32,ch=24,dw=shape==0?32:shape==1?21:43,dh=shape==0?24:shape==1?13:31,tw=dw+3,th=dh+2,W=97,H=65;
  const bool held=mode&1,hero=mode&2,fg=mode&4,on=mode&8,fill=mode&16;
  if(fill&&fg)continue;
  std::vector<float> rgb(cw*ch*3),rgba(cw*ch*4);std::vector<uint32_t> depth(tw*th,asU(.2f)|32u);
  for(int y=0;y<dh;y++)for(int x=0;x<dw;x++)depth[y*tw+x]=(asU(.02f)&~32u)|((pattern==2 || (pattern==1 && ((x/3+y/4)&1)))?32u:0u);
  for(int y=0;y<ch;y++)for(int x=0;x<cw;x++) {int i=y*cw+x;bool h=depth[int((y+.5f)*dh/ch)*tw+int((x+.5f)*dw/cw)]&32u;
   rgb[i*3]=rgba[i*4]=h?.85f:float(x)/cw*.25f;
   rgb[i*3+1]=rgba[i*4+1]=held?.6f:.3f;
   rgb[i*3+2]=rgba[i*4+2]=h?.2f:float(y)/ch*.3f;rgba[i*4+3]=1;}
  Src src{};src.c={cw,ch,rgb.data()};src.d={tw,th,depth.data()};SrcCam cam{&src,0,dw,dh,.1f,hero,.6f};
  std::vector<IUnknown*> objects;
  auto texture=[&](int w,int h,DXGI_FORMAT fmt,const void*data,int stride,UINT bind){D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=fmt;d.BindFlags=bind;D3D11_SUBRESOURCE_DATA init{data,UINT(w*stride),0};ID3D11Texture2D*t=nullptr;check(dev->CreateTexture2D(&d,data?&init:nullptr,&t));objects.push_back(t);return t;};
  auto srv=[&](ID3D11Texture2D*t){ID3D11ShaderResourceView*v=nullptr;check(dev->CreateShaderResourceView(t,nullptr,&v));objects.push_back(v);return v;};
  auto color=srv(texture(cw,ch,DXGI_FORMAT_R32G32B32A32_FLOAT,rgba.data(),16,D3D11_BIND_SHADER_RESOURCE));
  auto dep=srv(texture(tw,th,DXGI_FORMAT_R32_FLOAT,depth.data(),4,D3D11_BIND_SHADER_RESOURCE));
  ID3D11ShaderResourceView*views[5]={color,dep,color,nullptr,dep};
  auto out=texture(W,H,DXGI_FORMAT_R32G32B32A32_FLOAT,nullptr,16,D3D11_BIND_RENDER_TARGET);
  ID3D11RenderTargetView*rt=nullptr;check(dev->CreateRenderTargetView(out,nullptr,&rt));objects.push_back(rt);
  auto buffer=[&](UINT bytes,const void*data){D3D11_BUFFER_DESC d{};d.ByteWidth=bytes;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;D3D11_SUBRESOURCE_DATA init{data,0,0};ID3D11Buffer*b=nullptr;check(dev->CreateBuffer(&d,&init,&b));objects.push_back(b);return b;};
  float k[128]{};k[60]=W;k[61]=H;k[64]=k[66]=dw;k[65]=k[67]=dh;
  const uint32_t flags[4]={uint32_t((held?8192u:0u)|(hero?6144u:0u)|(fg?1u:0u)|(fill?2u:0u)|(on?0u:1073741824u)),0,0,0};
  ID3D11Buffer*cb[2]={buffer(sizeof k,k),buffer(sizeof flags,flags)};
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;ID3D11SamplerState*sampler=nullptr;check(dev->CreateSamplerState(&sd,&sampler));objects.push_back(sampler);
  D3D11_VIEWPORT vp{0,0,float(W),float(H),0,1};ctx->RSSetViewports(1,&vp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->VSSetShader(vs,nullptr,0);ctx->PSSetShader(ps,nullptr,0);ctx->PSSetShaderResources(0,5,views);ctx->PSSetConstantBuffers(0,2,cb);ctx->PSSetSamplers(0,1,&sampler);ctx->OMSetRenderTargets(1,&rt,nullptr);ctx->Draw(3,0);
  D3D11_TEXTURE2D_DESC rd{};out->GetDesc(&rd);rd.BindFlags=0;rd.Usage=D3D11_USAGE_STAGING;rd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ID3D11Texture2D*read=nullptr;check(dev->CreateTexture2D(&rd,nullptr,&read));objects.push_back(read);ctx->CopyResource(read,out);D3D11_MAPPED_SUBRESOURCE map{};check(ctx->Map(read,0,D3D11_MAP_READ,0,&map));
  int bad=0;
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){f2 uv{(x+.5f)/W*1.1f-.05f,(y+.5f)/H*1.1f-.05f};
   if(fill) {
    f2 seed{(x+.5f)/128,(y+.5f)/80};
    uv=worldFillUV(cam,seed,on);
    if(shape==1 && hero && on && !fgOf(cam,int(seed.x*dw),int(seed.y*dh)) && src.c.sample(worldFillUV(cam,seed,false)).x>.7f) {
      const float*pixel=(float*)((char*)map.pData+y*map.RowPitch)+4*x;
      if(pixel[0]>.3f)bad++;else rescued[held]++;
    }
   }
   f3 expect=on?worldColorFootprint(cam,uv,fg):src.c.sample(uv);f3 plain=src.c.sample(uv);if(on&&std::fabs(expect.x-plain.x)>.01f)changed++;
   const float*a=(float*)((char*)map.pData+y*map.RowPitch)+4*x;float delta=std::fmax(std::fabs(a[0]-expect.x),std::fmax(std::fabs(a[1]-expect.y),std::fabs(a[2]-expect.z)));maxError=std::fmax(delta,maxError);const bool corrected=std::fabs(expect.x-plain.x)>1e-5f || std::fabs(expect.z-plain.z)>1e-5f; bad+=!std::isfinite(delta)||delta>(corrected?2e-5f:.006f);}
  ctx->Unmap(read,0);failures+=bad;cases++;if(bad)printf("FAIL shape=%d pattern=%d mode=%d pixels=%d\n",shape,pattern,mode,bad);
  ctx->ClearState();for(auto*p:objects)p->Release();
 }
 printf("Footprint GPU: %d cases, %d bad pixels, max error %.7f, %d corrected pixels (corrected tolerance .00002; ordinary bilinear hardware tolerance .006)\n",cases,failures,maxError,changed);
 printf("Masked world fills recovered: fresh=%d held=%d\n",rescued[0],rescued[1]);
 ps->Release();vs->Release();ctx->Release();dev->Release();return failures||!changed||!rescued[0]||!rescued[1]?1:0;
}
