// Run the AFW producer's actual hand-mask kernel. Build with -ld3d11 -ld3dcompiler.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include "../mod/src/afw_hero_depth.inc"

static void check(HRESULT h) { if(FAILED(h)){printf("HRESULT %08lx\n",h);exit(2);} }
static UINT bits(float f) { UINT i; memcpy(&i,&f,4);return i&~63u; }
int main() {
 ID3D11Device *dev{}; ID3D11DeviceContext *ctx{}; ID3DBlob *code{},*err{};
 check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
 HRESULT hr=D3DCompile(kCs,sizeof(kCs)-1,"afw_hero_depth",nullptr,nullptr,"main","cs_5_0",0,0,&code,&err);
 if(FAILED(hr)&&err)puts((char*)err->GetBufferPointer()); check(hr);
 ID3D11ComputeShader *cs{}; check(dev->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&cs));
 ctx->CSSetShader(cs,nullptr,0);
 // A fingertip at 40 cm against 4 m wall, sky, occluder, same surface,
 // missing hand, invalid hand and narrow geometry. Exercise all coverage values.
 constexpr UINT W=8,H=32;
 float hero[W]={.25f,.25f,.25f,.25f,0,1.1f,NAN,.5f};
 float scene[W]={.025f,0,.4f,.249f,.025f,.025f,.025f,.0001f};
 float expected[W]={.25f,.25f,.4f,.249f,.025f,.025f,.025f,.5f};
 float a[H][W],b[H][W],layer[H][W][4]{};
 UINT sceneZ[H][W];
 for(UINT y=0;y<H;y++) for(UINT x=0;x<W;x++){
    a[y][x]=hero[x]; b[y][x]=.125f; sceneZ[y][x]=bits(scene[x])|y|32u;
 }
 auto tex=[&](DXGI_FORMAT fmt,UINT bind,void* init,UINT pitch){
   D3D11_TEXTURE2D_DESC desc{}; desc.Width=W;desc.Height=H;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
   desc.Format=fmt;desc.BindFlags=bind;
   if(!bind){desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
   ID3D11Texture2D *t{}; D3D11_SUBRESOURCE_DATA data{init,pitch,0};
   check(dev->CreateTexture2D(&desc,init?&data:nullptr,&t)); return t;
 };
 ID3D11ShaderResourceView *srv[2]{};
 for(int i=0;i<2;i++){auto t=tex(DXGI_FORMAT_R32_FLOAT,D3D11_BIND_SHADER_RESOURCE,i?b:a,W*4);
   check(dev->CreateShaderResourceView(t,nullptr,&srv[i]));t->Release();}
 ctx->CSSetShaderResources(0,2,srv);
 int bad=0;
 // Stage 1 may use bit 5 for slow motion, but bit 5 must always
 // identify the real hero after the final mask pass. Preserve bit 6
 // except on clear, non-hero world geometry inside the allowed range.
 for(UINT native=0;native<2;native++)for(UINT slow=0;slow<2;slow++)
 for(UINT temporary=0;temporary<2;temporary++)for(UINT low=0;low<2;low++) {
   for(UINT y=0;y<H;y++)for(UINT x=0;x<W;x++)
      sceneZ[y][x]=(bits(scene[x])&~64u)|y|(temporary*32u)|(low*64u);
   struct K {UINT w,h,write,pad; float tol,rest[3];} k{W,H,native,0,.02f,{slow?.025f:0.f}};
   D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(k);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
   D3D11_SUBRESOURCE_DATA data{&k};ID3D11Buffer *cb{};check(dev->CreateBuffer(&bd,&data,&cb));ctx->CSSetConstantBuffers(0,1,&cb);
   ID3D11UnorderedAccessView *u[2]{},*nil[2]{};
   auto z=tex(DXGI_FORMAT_R32_UINT,D3D11_BIND_UNORDERED_ACCESS,sceneZ,W*4);
   auto l=tex(DXGI_FORMAT_R32G32B32A32_FLOAT,D3D11_BIND_UNORDERED_ACCESS,layer,W*16);
   check(dev->CreateUnorderedAccessView(z,nullptr,&u[0]));check(dev->CreateUnorderedAccessView(l,nullptr,&u[1]));
   ctx->CSSetUnorderedAccessViews(0,2,u,nullptr);ctx->Dispatch(1,H/8,1);ctx->CSSetUnorderedAccessViews(0,2,nil,nullptr);
   for(int i=0;i<2;i++){
      auto r=tex(i?DXGI_FORMAT_R32G32B32A32_FLOAT:DXGI_FORMAT_R32_UINT,0,nullptr,0);
      ctx->CopyResource(r,i?l:z); D3D11_MAPPED_SUBRESOURCE m{};
      check(ctx->Map(r,0,D3D11_MAP_READ,0,&m));
      for(UINT y=0;y<H;y++)for(UINT x=0;x<W;x++) {
        auto row=(BYTE*)m.pData+m.RowPitch*y;
        bool marked=x==0||x==1||x==3||x==7;
        if(!i) {
          bool replaced=x==0||x==1||x==7;
          bool slowWorld=slow && x>=4 && x<=6 && y==0;
          UINT raw=replaced?bits(expected[x]):((bits(expected[x])&~64u)|((slowWorld?temporary:low)*64u));
          bad+=((UINT*)row)[x]!=(raw|y|(marked?32u:0u));
        }
        else bad+=((float*)row)[4*x]!=(native?.125f:0.f);
      }
      ctx->Unmap(r,0);r->Release();u[i]->Release();
   }
   z->Release();l->Release();cb->Release();
 }
 ctx->ClearState();for(auto s:srv)s->Release();cs->Release();code->Release();if(err)err->Release();
 ctx->Release();dev->Release();
 printf("AFW hero depth / coverage / optional layer: %d failures across 8192 checks\n",bad);
 return bad!=0;
}
