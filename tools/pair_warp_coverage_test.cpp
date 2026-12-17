// Production HLSL, analytic plane/sky oracle; no game or headset is opened.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include "../mod/src/hdr_eye_decode.h"
#include "pair_shader.inc"
#include "aer_pair_reprojection_fixture.h"
static void require(HRESULT hr){if(FAILED(hr)){printf("D3D failure %08lx\n",hr);std::exit(2);}}
// A one-pixel pattern exposes nearest-neighbour or directional filtering that a ramp cannot.
static float detail(int x,int y){return ((x+((y>>1)&1))&1)?1.f:0.f;}
static float detailAt(float u,float v,int w,int h){
 const float x=std::clamp(u*w-.5f,0.f,float(w-1)),y=std::clamp(v*h-.5f,0.f,float(h-1));
 const int ix=int(x),iy=int(y),jx=std::min(ix+1,w-1),jy=std::min(iy+1,h-1);
 const float fx=x-ix,fy=y-iy;
 const float a=detail(ix,iy)*(1-fx)+detail(jx,iy)*fx,b=detail(ix,jy)*(1-fx)+detail(jx,jy)*fx;
 return a+(b-a)*fy;
}
int main(){
 ID3D11Device *dev=nullptr;ID3D11DeviceContext *ctx=nullptr;
 HRESULT device=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx);
 if(FAILED(device))require(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
 ID3D11VertexShader *vs=nullptr;ID3D11PixelShader *ps=nullptr;
 for(int i=0;i<2;++i){ID3DBlob *blob=nullptr,*errors=nullptr;
  HRESULT hr=D3DCompile(kPairSrc,sizeof kPairSrc-1,"native_pair",nullptr,nullptr,i?"ps":"vs",i?"ps_5_0":"vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors);
  if(FAILED(hr)&&errors)printf("%s",(char*)errors->GetBufferPointer());require(hr);
  if(i)require(dev->CreatePixelShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&ps));
  else require(dev->CreateVertexShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&vs));
  blob->Release();if(errors)errors->Release();
 }
 const int W=320,H=192;unsigned cases=0,badInside=0,badOutside=0,inside=0,outside=0;
 unsigned detailFailures[2]{},detailPixels[2]{};float peak[2]{};
 double detailChange[5][2]{}; unsigned detailSamples[5][2]{};
 for(int eye=0;eye<2;++eye)for(float baseYaw:{-0.12f,0.f,0.12f,3.f})for(float baseShift:{0.f,0.004f,-0.059f,-0.016f,0.008f,0.0081f,0.016f,0.060f})for(float z:{0.f,.4f,4.f})for(int path=0;path<5;++path){
  if(path && (baseYaw!=0 || baseShift!=0 || z!=.4f))continue;
  bool filter=true;
  float yaw=baseYaw,shift=baseShift,shiftZ=0;
  if(path) {
   const bool nearThreshold=path==1 || path==2;
   const double center=nearThreshold?-1.97:3,turn=nearThreshold?.14:.23;
   const int32_t crop[4]={0,path==3?24:0,W,path==3?H-48:H};
   aer_pair_reprojection::Motion mode[2]{};bool old[2]{};
   pair_case::choose(center,turn,false,aer_pair_reprojection::fullImage(crop,W,H),true,mode,old);
   filter=path==1 ? old[eye] : mode[eye].warp;
   if(filter) {
    const auto rig=pair_case::make(eye,center,turn);
    yaw=float(turn*.017453292519943295);shift=rig.destination.p[0]-rig.source.p[0];shiftZ=rig.destination.p[2];
   }
  }
  std::vector<IUnknown*> owned;
  auto texture=[&](DXGI_FORMAT format,const void *data,int stride,UINT bind){D3D11_TEXTURE2D_DESC d{};d.Width=W;d.Height=H;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=format;d.BindFlags=bind;
   D3D11_SUBRESOURCE_DATA init{data,(UINT)(W*stride),0};ID3D11Texture2D *t=nullptr;require(dev->CreateTexture2D(&d,data?&init:nullptr,&t));owned.push_back(t);return t;};
  auto srv=[&](ID3D11Texture2D *t){ID3D11ShaderResourceView *v=nullptr;require(dev->CreateShaderResourceView(t,nullptr,&v));owned.push_back(v);return v;};
  auto cb=[&](const void* data,UINT bytes){D3D11_BUFFER_DESC d{};d.ByteWidth=bytes;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;D3D11_SUBRESOURCE_DATA init{data,0,0};ID3D11Buffer *b=nullptr;require(dev->CreateBuffer(&d,&init,&b));owned.push_back(b);return b;};
  float K[72]{};const float degrees=.01745329252f;
  const float tl=path?tanf((eye?-40.f:-54.f)*degrees):(eye?-1.1f:-1.6f);
  const float tr=path?tanf((eye?54.f:40.f)*degrees):(eye?1.6f:1.1f);
  const float tu=path?tanf(44*degrees):1.25f,td=path?tanf(-55*degrees):-1.1f;
  for(int c:{0,20,40}){K[c+3]=.1f;K[c+4]=K[c+9]=K[c+14]=1;K[c+16]=tl;K[c+17]=tr;K[c+18]=tu;K[c+19]=td;}
  const float cs=cosf(yaw),sn=sinf(yaw);K[40]=shift;K[42]=shiftZ;K[44]=K[54]=cs;K[46]=sn;K[52]=-sn;
  for(int c:{60,64}){K[c]=W;K[c+1]=H;K[c+2]=1.f/W;K[c+3]=1.f/H;}
  std::vector<float> color(W*H*4),depth(W*H,z>0?.1f/z:0.f);
  for(int y=0;y<H;++y)for(int x=0;x<W;++x){int i=(y*W+x)*4;color[i]=(x+.5f)/W;color[i+1]=(y+.5f)/H;color[i+2]=detail(x,y);if(path&&eye)color[i+2]=1-color[i+2];color[i+3]=1;}
  ID3D11ShaderResourceView *views[9]{};auto *native=texture(DXGI_FORMAT_R32G32B32A32_FLOAT,color.data(),16,D3D11_BIND_SHADER_RESOURCE);views[0]=srv(native);
  views[1]=views[7]=views[8]=srv(texture(DXGI_FORMAT_R32_FLOAT,depth.data(),4,D3D11_BIND_SHADER_RESOURCE));
  auto *target=texture(DXGI_FORMAT_R32G32B32A32_FLOAT,nullptr,16,D3D11_BIND_RENDER_TARGET);
  ID3D11RenderTargetView *rt=nullptr;require(dev->CreateRenderTargetView(target,nullptr,&rt));owned.push_back(rt);
  const unsigned flags[4]{};ID3D11Buffer *buffers[2]={cb(K,sizeof K),cb(flags,sizeof flags)};
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
  ID3D11SamplerState *sampler=nullptr;require(dev->CreateSamplerState(&sd,&sampler));owned.push_back(sampler);
  D3D11_VIEWPORT vp{0,0,(float)W,(float)H,0,1};ctx->RSSetViewports(1,&vp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  ctx->VSSetShader(vs,nullptr,0);ctx->PSSetShader(ps,nullptr,0);ctx->PSSetShaderResources(0,9,views);ctx->PSSetSamplers(0,1,&sampler);ctx->PSSetConstantBuffers(0,2,buffers);if(filter){ctx->OMSetRenderTargets(1,&rt,nullptr);ctx->Draw(3,0);}else{ctx->CopyResource(target,native);}
  D3D11_TEXTURE2D_DESC rd{};target->GetDesc(&rd);rd.BindFlags=0;rd.Usage=D3D11_USAGE_STAGING;rd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
  ID3D11Texture2D *read=nullptr;require(dev->CreateTexture2D(&rd,nullptr,&read));owned.push_back(read);ctx->CopyResource(read,target);
  D3D11_MAPPED_SUBRESOURCE map{};require(ctx->Map(read,0,D3D11_MAP_READ,0,&map));
  for(int y=0;y<H;++y)for(int x=0;x<W;++x){
   const float rx=tl+(x+.5f)/W*(tr-tl),ry=tu-(y+.5f)/H*(tu-td);
   const float dx=cs*rx-sn,dz=-sn*rx-cs;
   const float scale=z>0?1+shiftZ/z:1.f;
   const float sourceX=scale*dx/(-dz)+(z>0?shift/z:0.f),sourceY=scale*ry/(-dz);
   const float u=(sourceX-tl)/(tr-tl),v=(tu-sourceY)/(tu-td);
   if(fabsf(u)<1e-4f||fabsf(u-1)<1e-4f||fabsf(v)<1e-4f||fabsf(v-1)<1e-4f)continue;
   const float *actual=(const float*)((const char*)map.pData+y*map.RowPitch)+4*x;
   if(dz<0&&u>=0&&u<=1&&v>=0&&v<=1){++inside;
    const float a=std::clamp(u,.5f/W,1-.5f/W),b=std::clamp(v,.5f/H,1-.5f/H);
    const float expected=detailAt(u,v,W,H);
    const float error=fabsf(actual[2]-(path&&eye?1-expected:expected));
    if(path && x>W/4 && x<3*W/4 && y>H/4 && y<3*H/4) {
     detailChange[path][eye]+=fabsf(actual[2]-color[(y*W+x)*4+2]);
     ++detailSamples[path][eye];
    }
    ++detailPixels[eye];peak[eye]=std::max(peak[eye],error);
    // D3D bilinear weights may be quantized to eight fractional bits per axis.
    detailFailures[eye]+=error > 2.f/256.f + .0001f;
    badInside+=fabsf(actual[0]-a)>1e-4f||fabsf(actual[1]-b)>1e-4f||actual[3]!=1;
   }else{++outside;badOutside+=actual[0]!=0||actual[1]!=0||actual[2]!=0||actual[3]!=1;}
  }
  ctx->Unmap(read,0);ctx->ClearState();for(auto it=owned.rbegin();it!=owned.rend();++it)(*it)->Release();++cases;
 }
 printf("%s native pair coverage: %u cases; inside %u wrong %u; outside %u stretched %u\n",badInside||badOutside?"FAIL":"PASS",cases,inside,badInside,outside,badOutside);
 printf("Per-eye detail: left %u/%u outside tolerance, peak %.5f; right %u/%u, peak %.5f\n",detailFailures[0],detailPixels[0],peak[0],detailFailures[1],detailPixels[1],peak[1]);
 bool policyOk=true;
 for(int path=1;path<=4;++path){
  const double l=detailChange[path][0]/detailSamples[path][0],r=detailChange[path][1]/detailSamples[path][1];
  printf("%s: center high-frequency change L/R %.5f / %.5f\n",
         path==1?"Legacy straddle":path==2?"Paired straddle":path==3?"Cropped cinematic":"Paired above threshold",l,r);
  policyOk &= path==1 ? l==0 && r>.02 : path==4 ? l>.02 && r>.02 : l==0 && r==0;
 }
 ps->Release();vs->Release();ctx->Release();dev->Release();return !policyOk||badInside||badOutside||detailFailures[0]||detailFailures[1]?1:0;
}
