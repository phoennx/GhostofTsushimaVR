// Headless GPU ray/plane oracle for the production mixed seed draws and Resolve 3.
// C++17, Windows D3D11 hardware. No game, OpenXR, desktop capture or headset.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <algorithm>
#include <vector>
#include <cstdlib>
#include "afw_live_policy.h"
#include "afw_seed_row.h"
#include "afw_seed_archive.h"
#include "afw_grip_quiet.h"
#include "shader_initializer.inc"
using namespace Microsoft::WRL;
using u32 = uint32_t;
void check(HRESULT hr) {
    if (FAILED(hr)) {printf("D3D failure %08lx\n",hr); exit(2);}
}
struct GPU {
    ComPtr<ID3D11Device> d;
    ComPtr<ID3D11DeviceContext> c;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Buffer> constants,flags,counters;
    ComPtr<ID3D11UnorderedAccessView> uav;
    GPU() {
        check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&c));
        D3D11_SAMPLER_DESC sd{};
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD=D3D11_FLOAT32_MAX;
        check(d->CreateSamplerState(&sd,&sampler));
        D3D11_RASTERIZER_DESC rd{};rd.CullMode=D3D11_CULL_NONE;rd.FillMode=D3D11_FILL_SOLID;rd.DepthClipEnable=true;
        check(d->CreateRasterizerState(&rd,&raster));
        D3D11_BUFFER_DESC b{}; b.ByteWidth=240*sizeof(float);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check(d->CreateBuffer(&b,nullptr,&constants));b.ByteWidth=16;check(d->CreateBuffer(&b,nullptr,&flags));
        b.ByteWidth=128; b.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        check(d->CreateBuffer(&b,nullptr,&counters));
        D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=DXGI_FORMAT_R32_UINT;
        u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;u.Buffer.NumElements=32;
        check(d->CreateUnorderedAccessView(counters.Get(),&u,&uav));
    }
    void view(int w,int h) {
        D3D11_VIEWPORT vp{0,0,(float)w,(float)h,0,1}; c->RSSetViewports(1,&vp);
    }
    void mode(u32 bits) {
        const u32 x[4]={bits};c->UpdateSubresource(flags.Get(),0,nullptr,x,0,0);
    }
};
struct Tex {
    ComPtr<ID3D11Texture2D> t;
    ComPtr<ID3D11RenderTargetView> out;
    ComPtr<ID3D11ShaderResourceView> in;
    ComPtr<ID3D11DepthStencilView> ds;
    void init(GPU& g,int w,int h,DXGI_FORMAT format,UINT flags) {
        D3D11_TEXTURE2D_DESC q{};q.Width=w;q.Height=h;q.MipLevels=q.ArraySize=q.SampleDesc.Count=1;
        q.Format=format;q.BindFlags=flags;
        if(!flags){q.Usage=D3D11_USAGE_STAGING;q.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
        check(g.d->CreateTexture2D(&q,nullptr,&t));
        if(flags&D3D11_BIND_RENDER_TARGET)check(g.d->CreateRenderTargetView(t.Get(),nullptr,&out));
        if(flags&D3D11_BIND_SHADER_RESOURCE)check(g.d->CreateShaderResourceView(t.Get(),nullptr,&in));
        if(flags&D3D11_BIND_DEPTH_STENCIL)check(g.d->CreateDepthStencilView(t.Get(),nullptr,&ds));
    }
};
struct Shader {
    ComPtr<ID3D11VertexShader> seedVS,vs;
    ComPtr<ID3D11PixelShader> seedPS,ps;
    bool seedRows,seedIndexed;
    ComPtr<ID3D11Buffer> rowIndices;
    Shader(GPU& g,const char* src,bool special,bool noQuiet=false) {
        seedRows=strstr(src,"SV_InstanceID")!=nullptr;
        seedIndexed=strstr(src,"SV_CullDistance")!=nullptr;
        if(seedIndexed) {
            std::vector<uint16_t> row(afw_seed_row::indexCount);
            if(afw_seed_archive::threePerColumn(src))afw_seed_archive::fillThree(row.data());
            else afw_seed_row::fill(row.data());
            D3D11_BUFFER_DESC ib{};ib.ByteWidth=afw_seed_row::byteSize;
            ib.BindFlags=D3D11_BIND_INDEX_BUFFER;ib.Usage=D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA data{};data.pSysMem=row.data();
            check(g.d->CreateBuffer(&ib,&data,&rowIndices));
        }
        auto load=[&](const char *tag,bool vertex) {
            ComPtr<ID3DBlob> code,errors;
            const D3D_SHADER_MACRO macros[]={{"AFW_R3_DEFAULT","1"},
                {noQuiet?"AFW_R3_NO_QUIET":nullptr,noQuiet?"1":nullptr},{nullptr,nullptr}};
            const bool fixed=special && !strcmp(tag,"ps3");
            auto hr=D3DCompile(src,strlen(src),"Resolve3",fixed?macros:nullptr,nullptr,
                               tag,vertex?"vs_5_0":"ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
            if(FAILED(hr)&&errors)printf("%s\n",(char*)errors->GetBufferPointer());
            check(hr);
            if(vertex)check(g.d->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,tag[0]=='s'?&seedVS:&vs));
            else check(g.d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,tag[0]=='s'?&seedPS:&ps));
        };
        load("seedvs",true);load("seedps",false);load("vs",true);load("ps3",false);
    }
};
struct Pass {
    int w,h,dw,dh,pitch;
    GPU& g;
    Tex color[2],depth[2],seeds[2],dst[2],staging[2],z;
    Pass(GPU& gpu,int W,int H,int D,int E):w(W),h(H),dw(D),dh(E),pitch(D+7),g(gpu) {
        for(int i=0;i<2;i++){
            color[i].init(g,w,h,DXGI_FORMAT_R32G32B32A32_FLOAT,D3D11_BIND_SHADER_RESOURCE);
            depth[i].init(g,pitch,dh+3,DXGI_FORMAT_R32_FLOAT,D3D11_BIND_SHADER_RESOURCE);
            seeds[i].init(g,w/2,h/2,DXGI_FORMAT_R32G32B32A32_FLOAT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET);
            auto fmt=i?DXGI_FORMAT_R32_FLOAT:DXGI_FORMAT_R32G32B32A32_FLOAT;
            dst[i].init(g,w,h,fmt,D3D11_BIND_RENDER_TARGET);staging[i].init(g,w,h,fmt,0);
        }
        z.init(g,w/2,h/2,DXGI_FORMAT_D32_FLOAT,D3D11_BIND_DEPTH_STENCIL);
    }
    void run(Shader& sh,const float *k,u32 flags,const float *skin=nullptr) {
        auto c=g.c.Get();c->ClearState();c->RSSetState(g.raster.Get());
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* cb[]={g.constants.Get(),g.flags.Get()};
        float all[240]{};
        memcpy(all,k,128*sizeof(float));
        if(skin)memcpy(all+128,skin,76*sizeof(float));
        c->UpdateSubresource(cb[0],0,nullptr,all,0,0);
        c->VSSetConstantBuffers(0,2,cb);c->PSSetConstantBuffers(0,2,cb);
        ID3D11ShaderResourceView *v[]={color[0].in.Get(),depth[1].in.Get(),color[1].in.Get(),nullptr,depth[0].in.Get()};
        c->VSSetShaderResources(0,5,v);c->PSSetShaderResources(0,5,v);
        c->PSSetSamplers(0,1,g.sampler.GetAddressOf());
        c->VSSetShader(sh.seedVS.Get(),nullptr,0);c->PSSetShader(sh.seedPS.Get(),nullptr,0);
        g.view(w/2,h/2);
        for(int i=0;i<2;i++) {
            const float clear[4]{};c->ClearRenderTargetView(seeds[i].out.Get(),clear);c->ClearDepthStencilView(z.ds.Get(),D3D11_CLEAR_DEPTH,1,0);
            c->OMSetRenderTargets(1,seeds[i].out.GetAddressOf(),z.ds.Get());
            u32 mask=flags|(i?8192u:0u);
            const bool indexed=sh.seedIndexed && afw_seed_row::fits((dw+1)/2);
            if(sh.seedIndexed) mask=(mask&~afw_seed_row::linear)|(indexed?0u:afw_seed_row::linear);
            if(indexed)c->IASetIndexBuffer(sh.rowIndices.Get(),DXGI_FORMAT_R16_UINT,0);
            auto draw=[&](u32 columns,u32 rows) {
                if(indexed)c->DrawIndexedInstanced(6*columns,rows,0,0,0);
                else if(sh.seedRows)c->DrawInstanced(6*columns,rows,0,0);
                else c->Draw(6*columns*rows,0); // Archived pre-row shaders supplied with --shader.
            };
            g.mode(mask|16384u|32768u);draw((dw+3)/4,(dh+3)/4);
            g.mode(mask|65536u);draw((dw+1)/2,(dh+1)/2);
        }
        ID3D11RenderTargetView *rt[2]={dst[0].out.Get(),dst[1].out.Get()};
        c->OMSetRenderTargetsAndUnorderedAccessViews(2,rt,nullptr,2,1,g.uav.GetAddressOf(),nullptr);
        ID3D11ShaderResourceView *sv[]={seeds[0].in.Get(),seeds[1].in.Get()};
        c->PSSetShaderResources(9,2,sv);g.mode(flags);g.view(w,h);
        c->VSSetShader(sh.vs.Get(),nullptr,0);c->PSSetShader(sh.ps.Get(),nullptr,0);c->Draw(3,0);
    }
    std::vector<float> read(int i) {
        auto c=g.c.Get(); c->CopyResource(staging[i].t.Get(),dst[i].t.Get());
        D3D11_MAPPED_SUBRESOURCE m{};check(c->Map(staging[i].t.Get(),0,D3D11_MAP_READ,0,&m));
        std::vector<float> data(w*h*(i?1:4));
        for(int y=0;y<h;y++)memcpy(data.data()+y*w*(i?1:4),(char*)m.pData+y*m.RowPitch,w*(i?4:16));
        c->Unmap(staging[i].t.Get(),0);return data;
    }
};
// A 576 x 168 crop of an eye, with a 1080 px focal length. Geometry is in
// meters. Trace the object and the plane behind it independently of the warp.
// R and B are opposite anti-aliased coverage ramps. G is high-frequency detail.
// Depth is sampled at known raster phases, stored with packed movement/hero
// bits and surrounded by deliberately bright near-depth allocation padding.
constexpr const char* scenes[]={
    "near still","near strafe","distant strafe","distant moving","moving grip",
    "still grip","yaw and forward","along edge","overlap","thin sky","thin moving"
};
struct Scene {
    int mode, rate, side, phase; float jit[4];
    bool conflict=false;
    u32 backingFlags=0;
    int gripCase=-1;
    void set(float *k,float sign) const {
        k[11]=sign*jit[0]; k[15]=sign*jit[1]; k[31]=sign*jit[2]; k[35]=sign*jit[3];
    }
    bool heldObject() const {return mode==4||mode==5||mode==8;}
    bool moving() const {return mode==3||mode==4||mode==8||mode==10||mode==12;}
    bool along() const {return mode==7;}
    bool thin() const {return mode==9||mode==10;}
    bool farScene() const {return mode==2||mode==3||mode==9||mode==10;}
    float z() const {return mode==11?.58f:heldObject()?.52f:farScene()?11.7f:1.1f;}
    float width() const {return thin()?1.58f:mode==8?7.f:47.4f;}
    float background() const {return mode==12?7.f:mode==8?.73f:mode==9?1e30f:42.f;}
    float slope() const {return (phase&1)&&!along()?.22f:0;}
    float f() const {return mode==12?224.f:mode==11?2274.f/(2*tanf(57.f*.01745329252f)):1080.f;}
    float motion() const {return mode==12?side*4.5f*z()/f():moving()?side*(farScene()?4.5f:1.5f)/rate:0;}
    float sample(const float* k,float u,float v,bool hist,float& depth,float& tex) const {
        const float dx=k[16]+u*(k[17]-k[16]),dy=k[18]+v*(k[19]-k[18]);
        float vx=k[4]*dx+k[5]*dy-k[6],vy=k[8]*dx+k[9]*dy-k[10],vz=k[12]*dx+k[13]*dy-k[14];
        const float t=(-z()-k[2])/vz;
        float x=(k[0]+vx*t-(hist?motion():0))*f()/z();
        float y=(k[1]+vy*t)*f()/z();
        float dist=fabsf((along()?y:x)+slope()*y+.29f*phase)-width();
        if(mode==12)dist=fabsf(remainderf(x-.14f*y,13.f))-2.4f;
        // The projected foreground covers most of the coarse world
        // triangles here. An oblique wall is still visible between bars.
        if(mode==11) {
            dist=fabsf(remainderf(x+.18f*y+.26f*phase,44.f))-9.f;
            depth=dist<0?t:(15.6f+.27f*k[0])/(-vz-.27f*vx);
            tex=.14f+.044f*sinf(.071f*(k[0]+vx*depth)*f()/15.6f+.027f*y);
            return dist;
        }
        depth=dist<0?t:background()>1e29f?1e30f:(-background()-k[2])/vz;
        tex=.45f+.18f*sinf(.75f*x+.34f*y);
        return dist;
    }
    // Independently project the target hit into a source, then trace its
    // closest actually rasterized depth texel, including the known jitter.
    bool visible(const Pass& p,const float* k,int x,int y,float zz,bool object,int b) const {
        const float* a=k+20*b;
        const float rx=k[56]+(x+.5f)/p.w*(k[57]-k[56]);
        const float ry=k[58]+(y+.5f)/p.h*(k[59]-k[58]);
        const float ox=rx*zz-a[0]+(b && (object || mode==8)?motion():0.f);
        const float oy=ry*zz-a[1],oz=-zz-a[2];
        const float vx=ox*a[4]+oy*a[8]+oz*a[12];
        const float vy=ox*a[5]+oy*a[9]+oz*a[13];
        const float vz=ox*a[6]+oy*a[10]+oz*a[14];
        const float u=(-vx/vz-a[16])/(a[17]-a[16]),v=(-vy/vz-a[18])/(a[19]-a[18]);
        if(vz>=0 || u<0 || u>=1 || v<0 || v>=1)return false;
        const float px=std::clamp(floorf((u+jit[b*2])*p.dw),0.f,float(p.dw-1));
        const float py=std::clamp(floorf((v+jit[b*2+1])*p.dh),0.f,float(p.dh-1));
        float zt,tx;
        return object==(sample(a,(px+.5f)/p.dw-jit[b*2],(py+.5f)/p.dh-jit[b*2+1],b,zt,tx)<0);
    }
    void prepare(Pass& p,float *k) const {
        const bool asym=mode<11 && phase>=2;
        for(int i=0;i<3;i++) {
            float *q=k+i*20;
            q[3]=.08f;
            float yaw=0;
            if(i==0) {q[0]=side*.064f;yaw=asym?side*.008f:0.f;}
            if(i==1) {
                if(mode!=0 && mode!=5 && mode!=6)q[0]=side*(phase&1?-4.5f:4.5f)/rate;
                if(mode==6 || (asym && mode!=0 && mode!=5))yaw=side*1.9f/rate;
                if(mode==6 && phase>=2)q[2]=2.1f/rate;
            }
            if(mode==11){yaw=0;q[0]=i==0?.064f*side:i==1?-.0182f:0;}
            if(mode==12){yaw=0;q[0]=i==0?.064f*side:0;}
            q[4]=q[14]=cosf(yaw);q[9]=1.f;q[6]=sinf(yaw);q[12]=-q[6];
            float fx=f()*(1.f+(asym&&i==0?.027f:0.f));
            float fy=f()*(1.f+(asym&&i==0?-.019f:0.f));
            float bias=asym?.007f*side*(i==0?-1.f:1.f):0.f;
            q[16]=-.5f*p.w/fx+bias;q[17]=.5f*p.w/fx+bias;
            q[18]=.5f*p.h/fy+.002f;q[19]=-.5f*p.h/fy+.002f;
        }
        k[60]=float(p.w);k[61]=float(p.h);
        for(int i=62;i<68;i++) k[i]=float((i&1)?p.dh:p.dw);
        k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;k[83]=1;k[84]=.53f;k[95]=1;k[99]=.5f;
        if(heldObject()) {
            k[103]=1;k[104]=motion();k[106]=-z();k[107]=1.2f;k[110]=-z();k[111]=1;
            if(mode==5)k[123]=-1;
        }
        for(int b=0;b<2;b++) {
            std::vector<float> col(p.w*p.h*4);
            std::vector<u32> dep(p.pitch*(p.dh+3),0x3f700020u);
            float zz,tx;
            for (int y=0;y<p.h;y++)for(int x=0;x<p.w;x++) {
                float d=sample(k+20*b,(x+.5f)/p.w,(y+.5f)/p.h,b,zz,tx);
                float a=std::clamp(.5f-.82f*d,0.f,1.f);
                float *r=col.data()+(x+y*p.w)*4;
                r[0]=.1f+.8f*a;r[1]=gripCase<0?tx:a>.5f?(b?.85f:.15f):.5f;r[2]=.9f-.8f*a;r[3]=1;
                if(conflict && b){r[0]=.9f;r[2]=.1f;}
            }
            for (int y=0;y<p.dh;y++)for(int x=0;x<p.dw;x++) {
                float d=sample(k+20*b,(x+.5f)/p.dw-jit[b*2],(y+.5f)/p.dh-jit[b*2+1],b,zz,tx);
                float rz=zz<1e29f?.08f/zz:0.f;
                u32 bits;memcpy(&bits,&rz,4);
                const bool hero=(mode==11 && d<0)||(heldObject()&&(d<0||mode==8));
                dep[x+y*p.pitch]=(bits&~63u)|(hero?32u:0u)|((moving()&&d<0)?16u:0u);
                if(hero && ((gripCase==3 && !b)||(gripCase==4 && b)||gripCase==5))dep[x+y*p.pitch]|=16u;
                if(gripCase==13)dep[x+y*p.pitch]&=~16u;
                if(gripCase==11 && b && hero)dep[x+y*p.pitch]&=~32u;
                if(gripCase==12 && b && hero) {
                    float other=.08f/(zz*.65f);u32 dword;memcpy(&dword,&other,4);
                    dep[x+y*p.pitch]=(dword&~63u)|32u;
                }
                if(hero && ((gripCase==16 && !b)||(gripCase==17 && b)))dep[x+y*p.pitch]|=7u;
                if(mode==11 && !hero)dep[x+y*p.pitch]|=backingFlags;
            }
            auto ctx=p.g.c.Get();
            ctx->UpdateSubresource(p.color[b].t.Get(),0,nullptr,col.data(),p.w*16,0);
            ctx->UpdateSubresource(p.depth[b].t.Get(),0,nullptr,dep.data(),p.pitch*4,0);
        }
    }
};
struct Score {
    double rim=0,outside=0,inside=0;
    int pixels=0,lines=0,ghost=0,badDepth=0,hidden=0,black=0,invalid=0;
    void add(Pass& p,const Scene& s,const float* k) {
        auto rgb=p.read(0),z=p.read(1);
        // The 0.73 m overlap plane shifts by 95 pixels at the 64 mm baseline.
        // Keep the scored stripe clear of the crop boundary on both sides.
        const int border=s.mode==8?120:40;
        lines+=2*(s.along()?p.w-2*border:p.h-28);
        for(int y=14;y<p.h-14;y++)for(int x=border;x<p.w-border;x++) {
            const int i=x+y*p.w;
            float zz,tex;
            float dist=s.sample(k+40,(x+.5f)/p.w,(y+.5f)/p.h,false,zz,tex);
            float alpha=std::clamp(.5f-.82f*dist,0.f,1.f);
            const float r=rgb[4*i],g=rgb[4*i+1],b=rgb[4*i+2];
            float err=std::max(fabsf((r-.1f)/.8f-alpha),fabsf((.9f-b)/.8f-alpha));
            if(!std::isfinite(r+g+b+z[i]) || z[i]<0)invalid++;
            if(r==0 && g==0 && b==0)black++;
            pixels++;
            // The AA transition and a half-depth-texel uncertainty fit inside
            // this band even at a 2:3 depth ratio. Score all larger misses
            // separately so an apparently smooth duplicate cannot hide in MAE.
            if(dist>1.8f){outside+=err;ghost+=err>.08f;}
            else if(dist< -1.8f)inside+=err;
            else {rim+=err;continue;}
            float expected=.08f/zz;
            if(fabsf(z[i]-expected)>.12f*expected+1e-5f) {
                bool seen=s.visible(p,k,x,y,zz,dist<0,0)||s.visible(p,k,x,y,zz,dist<0,1);
                if(seen)badDepth++;
                else hidden++;
            }
        }
    }
    bool report(int mode,int sign) const {
        printf("%-16s sign%2d pixels %d  coverage/edge %.5f outside %.5f inside %.5f  "
               "ghost %d depth %d unseen %d black %d invalid %d\n",scenes[mode],sign,
               pixels,rim/lines,outside/lines,inside/lines,ghost,badDepth,hidden,black,invalid);
        // Coverage is integrated in full-contrast pixels per edge per scanline.
        // < half a pixel within the uncertain band and < 1/40 px beyond it.
        return pixels>0 && !invalid && !black && !badDepth && rim<.5*lines &&
               outside<.025*lines && inside<.025*lines;
    }
};
static float phaseOffset(int i,int base) {
    float value=0,f=1;
    if(!i)return 0;
    while(i>0){f/=float(base);value+=f*float(i%base);i/=base;}
    return .85f*(value-.5f);
}
static Scene fixture(Pass& p,int mode,int rate,int side,int phase,int step,int lag) {
    int prev=!lag?step:step==1?8:step-1;
    return {mode,rate,side,phase,{phaseOffset(step,2)/p.dw,phaseOffset(step,3)/p.dh,
                                  phaseOffset(prev,2)/p.dw,phaseOffset(prev,3)/p.dh}};
}
#include "afw_ownership_gpu.inc"
#include "afw_material_gpu.inc"
#include "afw_bar_fixture.h"
static int cinematicGrid(GPU& gpu, Shader& ps, u32 flags) {
    using namespace afw_bar_test;
    return afw_bar_test::check([&](const Plane& plane,int& cases) {
        Pass p(gpu,w,h,w/plane.scale,h/plane.scale);
        std::vector<float> rgba(w*h*4,1);
        std::vector<u32> padded(p.pitch*(p.dh+3),0x3f700020u);
        for(int b=0;b<2;b++) {
            for(int i=0;i<w*h;i++)
                std::copy_n(&plane.color[b][3*i],3,&rgba[4*i]);
            for(int i=0;i<p.dh;i++)
                std::copy_n(&plane.depth[b][p.dw*i],p.dw,&padded[i*p.pitch]);
            gpu.c->UpdateSubresource(p.color[b].t.Get(),0,nullptr,rgba.data(),w*16,0);
            gpu.c->UpdateSubresource(p.depth[b].t.Get(),0,nullptr,padded.data(),p.pitch*4,0);
        }
        p.run(ps,plane.k,flags);
        auto color=p.read(0),depth=p.read(1);
        return plane.verify([&](int i,int c){return color[4*i+c];},
                            [&](int i){return depth[i];},cases);
    });
}

int main(int argc,char** argv) {
    setvbuf(stdout,nullptr,_IONBF,0);
    bool full=false,controls=false,special=true,ownership=false,noQuiet=false,materials=false;
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"--full"))full=true;
        else if(!strcmp(argv[i],"--controls"))controls=true;
        else if(!strcmp(argv[i],"--dynamic"))special=false;
        else if(!strcmp(argv[i],"--ownership"))ownership=true;
        else if(!strcmp(argv[i],"--material"))materials=true;
        else if(!strcmp(argv[i],"--no-quiet"))noQuiet=true;
        else return 2;
    }
    if(noQuiet && !special)return 2;
    GPU gpu;Shader ps(gpu,kSrc,special,noQuiet);
    afw_live::Policy policy;
    if(special && !afw_live::useDefaultShader(policy.disabled,true,true,false))return 2;
    u32 flags=policy.disabled|6144u|16u;
    if(materials)return afw_light_test::run(gpu,ps,flags)?1:0;
    if(ownership) {
        int failed=ownership_test::armorChecks(gpu,ps,flags,full);
        failed+=ownership_test::gripChecks(gpu,ps,flags,full,noQuiet);
        printf("AFW ownership tests %s (%d failed scenes)\n",failed?"FAILED":"passed",failed);
        return failed?1:0;
    }
    Score scores[11][3]{};
    int failed=cinematicGrid(gpu,ps,flags);
    for(int native=0;native<(full?2:1);native++) {
        Pass p(gpu,576,168,native?576:385,native?168:112);
        for(int mode=0;mode<11;mode++) {
            for(int rate:{72,90,120})for(int side:{-1,1})for(int phase=0;phase<4;phase++) {
                if(!full && rate!=90)continue;
                for(int step=0;step<=8;step++)for(int lag=0;lag<=(step?1:0);lag++) {
                    Scene s=fixture(p,mode,rate,side,phase,step,lag);
                    float k[128]{};s.prepare(p,k);
                    for(int sign:{1,0,-1}) {
                        if(!controls && sign!=1)continue;
                        s.set(k,float(sign));
                        p.run(ps,k,flags);
                        scores[mode][1-sign].add(p,s,k);
                    }
                }
            }
            if(!full||native) {
                if(!scores[mode][0].report(mode,1))failed++;
                if(controls)for(int i:{1,2})scores[mode][i].report(mode,1-i);
            }
        }
    }
    // At this 72 Hz pose the first panel hides the second in both depth
    // rasters. The surrounding, matching segment can fill this narrow gap.
    // Contradictory shoulder colors must still leave it unresolved.
    Pass p(gpu,576,168,385,112);
    for(int side:{-1,1})for(bool conflict:{false,true}) {
        Scene s=fixture(p,8,72,side,0,2,side<0?1:0);
        s.conflict=conflict;
        float k[128]{};s.prepare(p,k);s.set(k,1);
        const int x=side<0?319:256,y=p.h/2,i=x+y*p.w;
        if(s.visible(p,k,x,y,s.background(),false,0)||s.visible(p,k,x,y,s.background(),false,1))return 2;
        p.run(ps,k,flags);
        auto color=p.read(0),z=p.read(1);
        bool empty=color[4*i]==0 && color[4*i+1]==0 && color[4*i+2]==0 && z[i]==0;
        bool background=fabsf(color[4*i]-.1f)<.01f && fabsf(color[4*i+2]-.9f)<.01f &&
                        fabsf(z[i]-.08f/s.background())<.001f;
        bool ok=conflict?empty:background;
        printf("overlap side %d conflict %d %s\n",side,int(conflict),ok?"PASS":"FAIL");
        if(!ok)failed++;
    }
    // Dense 18 px bars at a 44 px pitch leave no usable seed on parts
    // of the wall. Marking the wall as moving or transparent must reject
    // the raw fallback. Removing those flags must recover it without
    // growing the foreground. Check the actual target depth centers.
    std::vector<unsigned char> unsupported(8*p.w*p.h);
    // Without a published cover or movement image the corresponding
    // bits are still floating-point depth. They must never block recovery.
    struct MaskTest {u32 bits;bool motion,cover;};
    for(MaskTest m:std::vector<MaskTest>{{16u,true,true},{15u,true,true},{32u,true,true},
                         {31u,false,false},{15u,true,false},{16u,false,true},{0u,true,true}}) {
        const u32 marker=m.bits;
        const bool reject=(marker & (32u|(m.motion?16u:0u)|(m.cover?15u:0u)))!=0;
        int missing=0,wrong=0,repaired=0,hiddenRow=0;
        for(int side:{-1,1})for(int frame=1;frame<=4;frame++) {
            Scene s{11,90,side,frame,{}};
            for(int b=0;b<2;b++) {
                s.jit[b*2]=.42f*sinf(2.f*frame+b)/p.dw;
                s.jit[b*2+1]=.33f*cosf(float(frame+b))/p.dh;
            }
            s.backingFlags=marker;
            float k[128]{};s.prepare(p,k);s.set(k,1);
            k[95]=k[78]=float(m.motion);k[75]=float(m.cover);
            p.run(ps,k,flags);
            auto color=p.read(0),z=p.read(1);
            for(int y=8;y<p.h-8;y++)for(int x=96;x<p.w-96;x++) {
                const int i=x+y*p.w;
                float depth,tex;
                float dist=s.sample(k+40,(x+.5f)/p.w,(y+.5f)/p.h,false,depth,tex);
                if(fabsf(dist)<=2.5f)continue;
                int j=((side>0?4:0)+frame-1)*p.w*p.h+i;
                if(color[i*4]==0 && color[i*4+1]==0 && color[i*4+2]==0 && z[i]==0) {
                    if(marker==16u&&m.motion)unsupported[j]=1;
                    missing++;continue;
                }
                const float expected=.08f/depth;
                bool restored=!reject && unsupported[j];
                repaired+=restored;
                // A conventional row fill may use a distant point on
                // this sloping wall when neither eye saw the target.
                // Demand exact depth for all newly restored points and
                // any point seen by either source. Count other fills.
                if(fabsf(z[i]-expected)>.03f*expected) {
                    if(restored || s.visible(p,k,x,y,depth,dist<0,0) ||
                                   s.visible(p,k,x,y,depth,dist<0,1))wrong++;
                    else hiddenRow++;
                }
                if(!std::isfinite(z[i]+color[4*i]) || fabsf(color[4*i]-(dist<0?.9f:.1f))>.25f)wrong++;
            }
        }
        printf("bars flags %u motion %d cover %d missing %d recovered %d other hidden estimates %d wrong %d\n",
               marker,int(m.motion),int(m.cover),missing,repaired,hiddenRow,wrong);
        if(wrong || (reject?missing==0:missing!=0 || !repaired))failed++;
    }
    // A 4.5 px motion opens slits in front of a 7 m wall. The stale
    // neighborhood still touches another blade. Compare against exactly
    // the same input with only the held motion mask declared valid.
    Pass blades(gpu,192,48,128,32);
    for(int side:{-1,1}) {
        int recovered=0,worse=0;
        double edge[2]{},all[2]{};
        for(int frame=0;frame<4;frame++) {
            Scene s{12,90,side,frame,{}};
            for(int b=0;b<2;b++){
                s.jit[2*b]=.42f*sinf(float(2*frame+b))/blades.dw;
                s.jit[2*b+1]=.33f*cosf(float(frame+b))/blades.dh;
            }
            float k[128]{};s.prepare(blades,k);s.set(k,1);
            std::vector<float> rgb[2],z[2];
            for(int fresh:{0,1}){
                k[78]=float(fresh);
                blades.run(ps,k,flags);
                rgb[fresh]=blades.read(0);z[fresh]=blades.read(1);
            }
            for(int y=4;y<blades.h-4;y++)for(int x=24;x<blades.w-24;x++) {
                const int i=x+y*blades.w;
                float depth,tex;
                float dist=s.sample(k+40,(x+.5f)/blades.w,(y+.5f)/blades.h,false,depth,tex);
                float target=.1f+.8f*std::clamp(.5f-.82f*dist,0.f,1.f);
                for(int m:{0,1}) {
                    const float e=fabsf(rgb[m][4*i]-target);
                    all[m]+=e;
                    if(fabsf(dist)<=1.8f)edge[m]+=e;
                }
                if(!std::isfinite(rgb[1][4*i]+z[1][i]) || z[1][i]<=0)worse++;
                if(fabsf(dist)<=1.8f || z[0][i]==z[1][i])continue;
                if(dist>0 && z[0][i]>.05f && fabsf(z[1][i]-.08f/depth)<.001f)recovered++;
                else worse++;
            }
        }
        printf("blades side %d recovered %d worse %d error %.2f -> %.2f edge %.2f -> %.2f\n",
               side,recovered,worse,all[0],all[1],edge[0],edge[1]);
        if(recovered<400 || worse || all[1]>.5*all[0] || edge[1]>.5*edge[0])failed++;
    }
    printf("AFW edge tests %s (%d failed scenes)\n",failed?"FAILED":"passed",failed);
    return failed?1:0;
}
