// Compare the real AFW outputs to the native eye blit and to integer
// source texels on the direct 10-bit route. No runtime, title or HMD.
// The plane shifts by an exact number of samples. Camera translation,
// opposite FOV origins and parallax all contribute to this shift.
#include "xr_image_fixture.h"

namespace {
constexpr auto pqFmt=DXGI_FORMAT_R10G10B10A2_UNORM;
constexpr auto screenFmt=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
constexpr float distanceM=1.6f;
constexpr float reverseDepth=.0625f;
struct Frame { Image rgb; std::vector<float> z; };

struct Surface {
    ID3D12Resource *dst,*readback;
    ID3D12DescriptorHeap *rtv;
    DXGI_FORMAT fmt;
    D3D12_CPU_DESCRIPTOR_HANDLE handle;
    explicit Surface(DXGI_FORMAT f):fmt(f) {
        if(!afw::init(f,eyeblit::tenBit(texFmt)) || afw::psoPq!=eyeblit::tenBit(texFmt))exit(3);
        dst=image(f);
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.NumDescriptors=1;hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        check(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&rtv)));
        handle=rtv->GetCPUDescriptorHandleForHeapStart();
        dev->CreateRenderTargetView(dst,nullptr,handle);
        readback=afw::buffer(D3D12_HEAP_TYPE_READBACK,8*W*H,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE);
        if(!readback)exit(3);
    }
    ~Surface(){readback->Release();rtv->Release();dst->Release();}
    Frame finish(ID3D12GraphicsCommandList* cmd,int eye=-1) {
        auto state=barrier(dst,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
        cmd->ResourceBarrier(1,&state);
        auto copy=[&](ID3D12Resource* src,DXGI_FORMAT pixel,UINT64 offset) {
            D3D12_TEXTURE_COPY_LOCATION a{src,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
            D3D12_TEXTURE_COPY_LOCATION b{readback,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
            b.PlacedFootprint.Offset=offset;b.PlacedFootprint.Footprint={pixel,W,H,1,W*4};
            cmd->CopyTextureRegion(&b,0,0,0,&a,nullptr);
        };
        copy(dst,fmt,0);
        if(eye>=0)copy(afw::outD[eye],DXGI_FORMAT_R32_FLOAT,4*W*H);
        std::swap(state.Transition.StateBefore,state.Transition.StateAfter);
        cmd->ResourceBarrier(1,&state);endFrame();
        void* pixels=nullptr;check(readback->Map(0,nullptr,&pixels));
        Frame f;f.rgb.resize(W*H);memcpy(f.rgb.data(),pixels,4*W*H);
        if(eye>=0){f.z.resize(W*H);memcpy(f.z.data(),static_cast<char*>(pixels)+4*W*H,4*W*H);}
        readback->Unmap(0,nullptr);return f;
    }
    Image reference(){
        auto* cmd=beginCl();
        if(!eyeblit::draw(cmd,tex,1,texGen,handle,W,H))exit(3);
        return finish(cmd).rgb;
    }
};

static Image bars(bool ten,int xOffset) {
    Image a(W*H);
    for(unsigned y=0;y<H;++y)for(int x=0;x<int(W);x++){
        unsigned i=(x-xOffset+int(W))%int(W);
        // Includes black, diffuse ramp, colored features, bright highlights,
        // and fully saturated 10-bit codes not representable in 8-bit output.
        unsigned v=(i*71+(y/4)*163)&1023u;
        unsigned r=v,g=(y&1)?(v*23+102)&1023:v,b=(y&1)?(v*5+300)&1023:v;
        if(y>=H-8)r=g=b=i*1023/(W-1);
        a[y*W+x]=ten?r|(g<<10)|(b<<20)|0xc0000000u:
                      (r>>2)|((g>>2)<<8)|((b>>2)<<16)|0xff000000u;
    }
    return a;
}
struct Totals {int cases=0,color=0,depth=0,cache=0,route=0,pixels=0,peak=0;};
static void compare(Totals& t,const Frame& f,const Image& ref,bool ten) {
    ++t.cases;
    const int n=ten?10:8, mask=(1<<n)-1;
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
        const size_t i=y*W+x;
        int error=0;
        for(int c=0;c<3;c++){
            const int a=(f.rgb[i]>>(n*c))&mask,b=(ref[i]>>(n*c))&mask;
            error=std::max(error,std::abs(a-b));
        }
        t.peak=std::max(t.peak,error);
        t.color+=error>1;
        t.depth+=!(fabsf(f.z[i]-reverseDepth)<2.e-6f);
        ++t.pixels;
    }
}
} // namespace

int main() {
    initTestDevice(3);
    S->afwOn=1;S->depthLayer=3;
    if(afw::shaderSourceHash()!=afw::kAfwSourceHash){
        fputs("Refresh the AFW shader caches before this test\n",stderr);return 2;
    }
    if(!eyeblit::init(screenFmt))return 3;
    texW=W;texH=H;
    const std::vector<float> depth(W*H,reverseDepth);
    for(int i=0;i<2;i++)dtex[i]=image(DXGI_FORMAT_R32_FLOAT,depth.data());
    Totals t;
    // Test generation and target switches. A changed paper white must
    // invalidate the resolved image even if both fences stay unchanged.
    enum Route { SDR, Converted, Direct };
    for(auto route:{SDR,Converted,Direct,Converted,SDR}){
        bool direct=route==Direct,hdr=route!=SDR;
        g_eyeBlit=route==Converted;texFmt=hdr?pqFmt:DXGI_FORMAT_R8G8B8A8_UNORM;
        Surface dst(direct?pqFmt:screenFmt);
        for(int side:{-1,1})for(int mode:{0,1,2}){
            int eye=side>0;
            int shift=side*(mode==2?6:mode==1?2:0);
            const Image target=bars(hdr,0);
            const Image aImage=bars(hdr,shift);
            tex[0]=image(texFmt,aImage.data());tex[1]=image(texFmt,target.data());
            afw::views(++texGen,tex,dtex,texFmt);
            afw::Src src[2]{};
            for(int i=0;i<2;i++){
                auto& m=src[i];m.tex=i;m.colour=tex[i];m.depth=dtex[i];m.fence=2*texGen-i;
                m.cam.pose.q[3]=1.f;m.cam.nearM=.1f;m.cam.dW=W;m.cam.dH=H;
                m.cam.pose.p[0]=i||!mode?0.f:-side*4.f*distanceM/W;
                float off=mode==2?(i?1:-1)*side*4.f/W:0.f;
                m.cam.fov[0]=atanf(off-1.f);m.cam.fov[1]=atanf(off+1.f);
                m.cam.fov[2]=atanf(1.f);m.cam.fov[3]=atanf(-1.f);
                m.cam.heroBit=mode!=0;
            }
            for(float paper:{40.f,200.f,321.25f,1000.f,200.f}){
                // Inject the new source paper white without changing settings.
                eyeblit::paperWhite=paper;
                float signal=afwResolveSignal(3);
                if(signal!=(direct?-paper:hdr?paper:0.f))return 5;
                const Image expected=g_eyeBlit?dst.reference():target;
                if(expected[0]==expected[3] && expected[0]==expected[12])return 6;
                for(int repeat:{0,1}){
                    auto* cmd=beginCl();
                    const float clear[]={1.f,0.f,1.f,0.f};
                    cmd->ClearRenderTargetView(dst.handle,clear,0,nullptr);
                    if(!afw::warp(cmd,ring,eye,src[0],src[1],src[1].cam.pose,src[1].cam.fov,
                                  dst.dst,W,H,.03f,0,false,nullptr,signal))return 7;
                    Frame f=dst.finish(cmd,eye);
                    t.cache+=afw::trace[eye].reused!=(repeat==1);
                    t.route+=afw::trace[eye].actual!=3 || afw::capK[eye][7]!=signal;
                    Totals before=t;
                    compare(t,f,expected,direct);
                    if(t.color>before.color || t.depth>before.depth)
                        printf("format %d signal %g eye %d shift %d reuse %d color errors %d depth errors %d\n",
                               (int)dst.fmt,signal,eye,shift,repeat,t.color-before.color,t.depth-before.depth);
                }
                if(!hdr)break;
            }
            for(int i=0;i<2;i++){tex[i]->Release();tex[i]=nullptr;}
        }
    }
    for(int i=0;i<2;i++){dtex[i]->Release();dtex[i]=nullptr;}
    const bool ok=!t.color && !t.depth && !t.route && !t.cache && t.cases==204;
    printf("%s AFW SDR, converted and direct HDR, %d cases, %d pixels. Peak %d, color %d, depth %d, routing %d, cache %d\n",
           ok?"PASS":"FAIL",t.cases,t.pixels,t.peak,t.color,t.depth,t.route,t.cache);
    return ok?0:1;
}
