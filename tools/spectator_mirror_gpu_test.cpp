#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include <array>
#include <algorithm>
#include <chrono>
#include <dxgi1_4.h>
#include "../mod/src/spectator_gpu.h"

using namespace spectator;
constexpr unsigned width=192,height=108,depthW=224,depthH=112;
static void check(bool passed,const char* why){if(!passed){std::fprintf(stderr,"FAILED %s\n",why);std::exit(1);}}
#define HR(op) do { HRESULT v=(op);if(FAILED(v)){std::fprintf(stderr,"HRESULT 0x%08x at line %d\n",unsigned(v),__LINE__);std::exit(1);} } while(0)
using Byte4=std::array<unsigned char,4>;
struct Gpu {
    ComPtr<ID3D12Device> dev;ComPtr<ID3D12CommandQueue> queue;ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12CommandAllocator> alloc;ComPtr<ID3D12GraphicsCommandList> cmd;std::vector<ComPtr<ID3D12Resource>> staging;
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);UINT64 serial=0;
    Gpu(){HR(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
        D3D12_COMMAND_QUEUE_DESC desc{};HR(dev->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)));
        HR(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)));HR(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&cmd)));
        HR(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));}
    ~Gpu(){CloseHandle(event);}
    ComPtr<ID3D12Resource> resource(D3D12_RESOURCE_DESC d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=type;ComPtr<ID3D12Resource> r;HR(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&r)));return r;}
    ComPtr<ID3D12Resource> buf(size_t n,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=n;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;return resource(d,type,state);}
    ComPtr<ID3D12Resource> texture(unsigned w,unsigned h,DXGI_FORMAT format,const void* data){
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Format=format;
        if(!data)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        auto r=resource(d,D3D12_HEAP_TYPE_DEFAULT,data?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_RENDER_TARGET);
        if(data){D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 size=0;dev->GetCopyableFootprints(&d,0,1,0,&fp,nullptr,nullptr,&size);
            auto up=buf(size,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);unsigned char* dst;HR(up->Map(0,nullptr,(void**)&dst));
            for(unsigned y=0;y<h;++y)memcpy(dst+fp.Offset+y*fp.Footprint.RowPitch,(const unsigned char*)data+y*w*4,w*4);
            up->Unmap(0,nullptr);D3D12_TEXTURE_COPY_LOCATION from{up.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};from.PlacedFootprint=fp;
            D3D12_TEXTURE_COPY_LOCATION to{r.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};cmd->CopyTextureRegion(&to,0,0,0,&from,nullptr);
            trans(cmd.Get(),r.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);staging.push_back(up);}
        return r;}
    void submit(){HR(cmd->Close());ID3D12CommandList* li[]={cmd.Get()};queue->ExecuteCommandLists(1,li);HR(queue->Signal(fence.Get(),++serial));HR(fence->SetEventOnCompletion(serial,event));check(WaitForSingleObject(event,10000)==WAIT_OBJECT_0,"GPU completion");HR(alloc->Reset());HR(cmd->Reset(alloc.Get(),nullptr));staging.clear();}
    std::vector<Byte4> read(ID3D12Resource* r){auto d=r->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 size=0;dev->GetCopyableFootprints(&d,0,1,0,&fp,nullptr,nullptr,&size);
        auto rb=buf(size,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);trans(cmd.Get(),r,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION src{r,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};D3D12_TEXTURE_COPY_LOCATION dst{rb.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};dst.PlacedFootprint=fp;
        cmd->CopyTextureRegion(&dst,0,0,0,&src,nullptr);trans(cmd.Get(),r,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);submit();
        unsigned char* p;HR(rb->Map(0,nullptr,(void**)&p));std::vector<Byte4> result(d.Width*d.Height);
        for(unsigned y=0;y<d.Height;y++)memcpy(result.data()+y*d.Width,p+fp.Offset+y*fp.Footprint.RowPitch,d.Width*4);
        rb->Unmap(0,nullptr);return result;}
};
static bool nearShape(float x,float y){return x>-.32f&&x<.17f&&y>-.35f&&y<.28f;}
static Byte4 background(float x,float y,int eye){
    return {static_cast<unsigned char>(45+std::clamp(int(75+x*10),0,150)),static_cast<unsigned char>(55+std::clamp(int(75+y*12),0,150)),static_cast<unsigned char>(eye?180:60),255};}
struct Captured {
    ComPtr<ID3D12Resource> color,depth;
    EyeImage image{};
    void create(Gpu& g,const EyeImage& src,unsigned w,unsigned h){
        color=g.texture(w,h,DXGI_FORMAT_R8G8B8A8_UNORM,nullptr);
        depth=g.texture(w,h,DXGI_FORMAT_R32_FLOAT,nullptr);
        transition(g,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
        image.camera=src.camera;image.camera.dw=w;image.camera.dh=h;
        image.color.tex=color.Get();image.depth.tex=depth.Get();
    }
    void transition(Gpu& g,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
        trans(g.cmd.Get(),color.Get(),from,to);trans(g.cmd.Get(),depth.Get(),from,to);
    }
    void draw(Gpu& g,Pipeline& p,unsigned e,const EyeImage& src){
        EyeImage inputs[2]={src,{}};ID3D12Resource* noHud[3]{};SceneCB cb{};Cuts cuts{};
        cb.eye[0].depth[1]=float(src.camera.dw);cb.eye[0].depth[2]=float(src.camera.dh);
        transition(g,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
        p.begin(g.dev.Get(),g.cmd.Get(),Pipeline::screenSlots+e,color.Get(),cb,cuts,inputs,noHud,depth.Get());
        transition(g,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
    }
};
// Time the work that moves to the headset submission independently of the
// old and new post-EndFrame compositions. Determine GPU times only in this
// offscreen test, after every operation and its timestamps have completed.
static void timePrivateEyes(Gpu& g,Pipeline& p,const EyeImage reference[2]){
    constexpr unsigned w=3840,h=2160,n=28,phases=5;
    const Size budget=captureSize(w,h,1920,1080);
    check(budget.w==1920&&budget.h==1080,"4K eye staging respects desktop resolution");
    EyeImage native[2]={reference[0],reference[1]},privateEyes[2]{};
    ComPtr<ID3D12Resource> color[2],depth[2];Captured retained[2];
    std::vector<Byte4> data(w*h);std::vector<float> distances(w*h);
    for(unsigned e=0;e<2;++e){
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            const unsigned k=y*w+x;
            data[k]={static_cast<unsigned char>(x+e),static_cast<unsigned char>(y),static_cast<unsigned char>((x^y)>>2),255};
            distances[k]=((x/48+y/51)%7)==0?.14f:.01f+float((x*13+y*7)%128)*.000005f;
        }
        color[e]=g.texture(w,h,DXGI_FORMAT_R8G8B8A8_UNORM,data.data());
        depth[e]=g.texture(w,h,DXGI_FORMAT_R32_FLOAT,distances.data());
        native[e].color.tex=color[e].Get();native[e].depth.tex=depth[e].Get();native[e].camera.dw=w;native[e].camera.dh=h;
        retained[e].create(g,native[e],budget.w,budget.h);privateEyes[e]=retained[e].image;
        g.submit();
    }
    const auto center=camera(native[0].camera,&native[1].camera);SceneCB scene[2]{};
    for(unsigned v=0;v<2;++v){
        auto eyes=v?privateEyes:native;scene[v].view[0]=center.tx;scene[v].view[1]=center.ty;scene[v].view[2]=2;
        for(unsigned e=0;e<2;++e)scene[v].eye[e]=pack(center,eyes[e].camera);
    }
    auto screen=g.texture(budget.w,budget.h,DXGI_FORMAT_R8G8B8A8_UNORM,nullptr);
    constexpr unsigned samples=n*phases*2;
    D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,samples,0};ComPtr<ID3D12QueryHeap> queries;
    HR(g.dev->CreateQueryHeap(&qd,IID_PPV_ARGS(&queries)));
    auto output=g.buf(samples*sizeof(UINT64),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    unsigned stamp=0;auto tick=[&](){g.cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,stamp++);};
    Cuts cuts{};ID3D12Resource* noHud[3]{};
    for(unsigned i=0;i<n;++i){
        tick();tick();
        tick();retained[0].draw(g,p,0,native[0]);tick();
        tick();for(unsigned e=0;e<2;++e)retained[e].draw(g,p,e,native[e]);tick();
        tick();p.begin(g.dev.Get(),g.cmd.Get(),0,screen.Get(),scene[0],cuts,native,noHud);tick();
        tick();
        for(auto& eye:retained)eye.transition(g,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        p.begin(g.dev.Get(),g.cmd.Get(),1,screen.Get(),scene[1],cuts,privateEyes,noHud);
        for(auto& eye:retained)eye.transition(g,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        tick();
    }
    g.cmd->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,samples,output.Get(),0);g.submit();
    UINT64* values=nullptr,frequency=0;HR(g.queue->GetTimestampFrequency(&frequency));HR(output->Map(0,nullptr,(void**)&values));
    const char* names[phases]={"prior HMD eye staging (none)","one private RGBA8+R32 draw","two private RGBA8+R32 draws","prior 4K-source post-EndFrame stereo","private-source post-EndFrame stereo"};
    for(unsigned phase=0;phase<phases;++phase){
        std::vector<double> times;for(unsigned i=4;i<n;++i){auto j=2*(phases*i+phase);times.push_back((values[j+1]-values[j])*1000./frequency);}
        std::sort(times.begin(),times.end());double sum=0;for(double t:times)sum+=t;
        std::printf("GPU 3840x2160 eyes -> 1920x1080 desktop %s: mean %.3f median %.3f p95 %.3f ms (%zu samples)\n",names[phase],sum/times.size(),(times[11]+times[12])*.5,times[22],times.size());
    }
    output->Unmap(0,nullptr);
}
#include "../mod/src/theatre_capture.h"
static void testTheatre(Gpu& g, Pipeline& renderer){
    for(int bits=0;bits<64;++bits)
        check(theatre_capture::needed(bits&1,bits&2,bits&4,bits&8,bits&16,bits&32)==(bits==63),
              "only acquired opaque XR theatre source during recording");
    theatre_capture::Picture picture;
    const auto fit=theatre_capture::fit(2902,3104,16.f/9.f);
    check(fit.x==0 && fit.w==2902 && fabsf(fit.h-1632.375f)<.01f &&
          fabsf(fit.y-735.8125f)<.01f,"tester menu aspect and vertical center");
    const auto wide=theatre_capture::fit(2560,1080,16.f/9.f);
    check(wide.y==0 && wide.h==1080 && wide.w==1920 && wide.x==320,"pillarbox ultrawide");
    theatre_capture::OpaqueAlpha alpha;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=1;
    ComPtr<ID3D12DescriptorHeap> heap;HR(g.dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)));
    const auto rtv=heap->GetCPUDescriptorHandleForHeapStart();
    for(auto fmt:{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
                  DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R10G10B10A2_UNORM}){
        const bool ten=fmt==DXGI_FORMAT_R10G10B10A2_UNORM;
        // A colorful map with arbitrary alpha (including rows of all zero).
        std::vector<Byte4> pixels(width*height);
        for(unsigned i=0;i<pixels.size();++i)
            pixels[i]={uint8_t(i),uint8_t(i/width),uint8_t(255-i),uint8_t(i/width<36?0:i)};
        auto input=g.texture(width,height,fmt,pixels.data());
        auto screen=g.texture(width,height,fmt,nullptr);
        g.dev->CreateRenderTargetView(screen.Get(),nullptr,rtv);
        trans(g.cmd.Get(),input.Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
        trans(g.cmd.Get(),screen.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
        g.cmd->CopyResource(screen.Get(),input.Get());
        trans(g.cmd.Get(),input.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        trans(g.cmd.Get(),screen.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
        check(g.read(screen.Get())==pixels,"prior theatre copy preserves zero alpha on visible RGB");
        check(alpha.prepare(g.dev.Get(),fmt)&&alpha.prepare(g.dev.Get(),fmt),"alpha-only pipeline and cache");
        check(!alpha.record(g.cmd.Get(),DXGI_FORMAT_UNKNOWN,rtv,width,height),"reject format mismatch");
        check(alpha.record(g.cmd.Get(),fmt,rtv,width,height),"normalize theatre alpha");
        const auto result=g.read(screen.Get());
        for(unsigned i=0;i<pixels.size();++i){
            Byte4 expected=pixels[i];expected[3]|=ten?0xc0:0xff;
            check(result[i]==expected,"preserve every RGB bit while setting alpha to one");
        }
        check(picture.prepare(g.dev.Get(),fmt),"OBS theatre projection shader");
        auto blit=[&](int slot,D3D12_RECT crop,float aspect,float white=0.f){
            return picture.record(g.dev.Get(),g.cmd.Get(),slot,input.Get(),crop,aspect,white,fmt,rtv,{0,0,width,height});};
        check(!blit(3,{0,0,width,height},1) && !blit(1,{0,0,width+1,height},1),"invalid ring and crop");
        check(blit(0,{0,0,width,height},16.f/9.f),"record flat map");
        const auto full=g.read(screen.Get());
        for(unsigned i=0;i<pixels.size();++i){
            if(ten) check((full[i][3]&0xc0)==0xc0,"ten-bit opaque");
            else {
                check(full[i][3]==255,"capture alpha opaque even on transparent input");
                for(int j=0;j<3;++j)check(abs(int(full[i][j])-int(pixels[i][j]))<=1,"flat map without alpha wash");
            }
        }
        check(blit(1,{8,0,width-8,height},1.f,ten?200.f:0.f),"center crop and fit");
        const auto fitPixels=g.read(screen.Get());
        const Byte4 black=ten?Byte4{0,0,0,192}:Byte4{0,0,0,255};
        check(fitPixels[0]==black && fitPixels[width-1]==black &&
              fitPixels[width*height/2+width/2]!=black,"opaque side bars around image");
        if(fmt==DXGI_FORMAT_R8G8B8A8_UNORM){
            // The desktop compositor samples an independent copy of the source.
            SceneCB cb{};cb.view[3]=1;cb.eye[0].bounds[2]=cb.eye[0].bounds[3]=1;
            EyeImage src[2]{};src[0].color.tex=input.Get();Cuts cuts{};ID3D12Resource* layers[3]{};
            renderer.begin(g.dev.Get(),g.cmd.Get(),0,screen.Get(),cb,cuts,src,layers);
            const auto desktop=g.read(screen.Get());
            for(unsigned i=0;i<pixels.size();++i){
                check(desktop[i][3]==255,"flat desktop menu alpha");
                for(int j=0;j<3;++j)check(abs(int(desktop[i][j])-int(pixels[i][j]))<=1,"flat map RGB");
            }
        }
    }
    // The native-height panel has a different aspect than the spare eye.
    // Put a marker at every edge. A second crop, viewport fit-as-fill or
    // accidental source/destination reuse must not lose any of them.
    {
        constexpr int w=2902,h=3104;
        constexpr auto fmt=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        const Byte4 white{255,255,255,0},black{0,0,0,255};
        std::vector<Byte4> pixels(w*h,white);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            if(y<12)pixels[y*w+x]={255,0,0,0};
            else if(y>=h-12)pixels[y*w+x]={0,255,0,0};
            else if(x<12)pixels[y*w+x]={0,0,255,0};
            else if(x>=w-12)pixels[y*w+x]={255,0,255,0};
        }
        auto input=g.texture(w,h,fmt,pixels.data());
        auto output=g.texture(w,h,fmt,nullptr);
        g.dev->CreateRenderTargetView(output.Get(),nullptr,rtv);
        check(picture.prepare(g.dev.Get(),fmt),"tester capture pipeline");
        check(picture.record(g.dev.Get(),g.cmd.Get(),0,input.Get(),{0,0,w,h},16.f/9.f,0.f,fmt,rtv,{0,0,w,h}),
              "tester capture extent");
        const auto captured=g.read(output.Get());
        for(int x=0;x<w;++x){
            check(captured[735*w+x]==black && captured[2368*w+x]==black,"outside 16:9 stays black");
            check(captured[736*w+x]==Byte4{255,0,0,255} && captured[2367*w+x]==Byte4{0,255,0,255},
                  "complete first and last visible row");
        }
        for(int y=744;y<2360;++y)check(captured[y*w]==Byte4{0,0,255,255} && captured[y*w+w-1]==Byte4{255,0,255,255},
            "complete left and right menu edges");
        trans(g.cmd.Get(),input.Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
        trans(g.cmd.Get(),output.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
        g.cmd->CopyResource(output.Get(),input.Get());
        trans(g.cmd.Get(),output.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
        check(g.read(output.Get())==pixels,"2902x3104 menu source unchanged by recording");
        puts("PASS 2902x3104 menu RGB and alpha, four edges, centered 16:9 capture, unchanged source");
    }
    puts("PASS theatre capture: opaque XR quad on RGBA/BGRA linear + sRGB and RGB10A2, exact RGB, independent desktop menu, 64 routing cases");
}
// Compare one physical eye as a PQ native capture, an XR-graded eye,
// and the corresponding late warp. The seam and both preferences must
// remain stable when the native and reconstructed sides exchange roles.
static void testAfwPq(Gpu& g){
    const auto pq=DXGI_FORMAT_R10G10B10A2_UNORM;
    Pipeline p;check(p.prepare(g.dev.Get(),pq),"AFW recorder pipeline");
    ComPtr<ID3D12PipelineState> state;
    check(p.createAfwPq(g.dev.Get(),&state),"AFW recorder transfer");
    auto target=g.texture(width,height,pq,nullptr); Cuts cuts{}; ID3D12Resource* layers[3]{};
    EyeImage im[2]{};
    for(auto& image:im){
        auto& v=image.camera;
        v.side[0]=v.side[3]=-atanf(1.f);
        v.side[1]=v.side[2]=atanf(1.f);
    }
    View v=camera(im[0].camera,&im[1].camera);
    SceneCB cb{};cb.view[0]=v.tx;cb.view[1]=v.ty;
    for(int e=0;e<2;e++)cb.eye[e]=pack(v,im[e].camera);
    int trials=0,largest=0;
    for(float W:{40.f,200.f,1000.f}){
        // ST.2084 reference for a neutral patch at half paper white.
        double m=std::pow(W*.5/10000.,2610./16384.);
        unsigned raw=(unsigned)std::lround(1023*std::pow((3424./4096.+2413./128.*m)/(1.+2392./128.*m),2523./32.));
        unsigned rgb=raw|(raw<<10)|(raw<<20)|0xc0000000u;
        auto src=g.texture(1,1,pq,&rgb);
        for(auto fmt:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM}){
            unsigned byte=srgb(fmt)?188:128;
            unsigned packed=byte*0x10101u|0xff000000u;
            auto xr=g.texture(1,1,fmt,&packed);
            for(int input:{0,1,2})for(int preferred:{0,1}){
                for(int e=0;e<2;e++){
                    im[e].color.tex=e==input?src.Get():xr.Get();
                    cb.eye[e].depth[3]=e==input?-W:W;
                }
                cb.view[2]=2.f+preferred;
                p.begin(g.dev.Get(),g.cmd.Get(),0,target.Get(),cb,cuts,im,layers,nullptr,state.Get());
                auto screen=g.read(target.Get());
                for(int y=2;y<int(height)-2;y++)for(int x=2;x<int(width)-2;x++){
                    unsigned out;std::memcpy(&out,&screen[y*width+x],4);
                    for(int bit:{0,10,20})
                        largest=std::max(largest,std::abs(int(out>>bit&1023u)-int(raw)));
                }
                trials++;
            }
        }
    }
    std::printf("AFW HDR10 recording %d routes, worst luma code error %d/1023\n",trials,largest);
    check(largest<=2,"AFW recorder converted both source grades to PQ");
}
int main(){
    Gpu g;Pipeline renderer;check(renderer.prepare(g.dev.Get(),DXGI_FORMAT_R8G8B8A8_UNORM),"scene and HUD pipelines");
    testTheatre(g,renderer);
    testAfwPq(g);
    EyeImage eye[2]{};ComPtr<ID3D12Resource> col[2],dep[2];const float edge[2][2]={{-1.3f,.8f},{-.8f,1.3f}};
    for(int e=0;e<2;e++){
        auto& cam=eye[e].camera;cam.p.x=e?.08f:-.08f;cam.side[0]=atanf(edge[e][0]);cam.side[1]=atanf(edge[e][1]);cam.side[2]=atanf(.85f);cam.side[3]=-cam.side[2];cam.nearM=.1f;cam.dw=width;cam.dh=height;
        std::vector<Byte4> rgba(width*height);std::vector<float> z(depthW*depthH,-1000);
        for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
            float rx=edge[e][0]+(x+.5f)/width*(edge[e][1]-edge[e][0]),ry=.85f-(y+.5f)/height*1.7f;
            bool front=nearShape(cam.p.x+rx,ry);rgba[y*width+x]=front?Byte4{230,10,20,255}:background(cam.p.x+rx*7,ry*7,e);z[y*depthW+x]=cam.nearM/(front?1.f:7.f);}
        col[e]=g.texture(width,height,DXGI_FORMAT_R8G8B8A8_UNORM,rgba.data());dep[e]=g.texture(depthW,depthH,DXGI_FORMAT_R32_FLOAT,z.data());eye[e].color.tex=col[e].Get();eye[e].depth.tex=dep[e].Get();
    }
    const View c=camera(eye[0].camera,&eye[1].camera);SceneCB cb{};cb.eye[0]=pack(c,eye[0].camera);cb.eye[1]=pack(c,eye[1].camera);cb.view[0]=c.tx;cb.view[1]=c.ty;cb.view[2]=2;
    std::vector<Byte4> atlas(width*height);for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
        if(x>=12&&x<28&&y>=10&&y<24)atlas[y*width+x]={10,255,20,255};
        if(x>=88&&x<104&&y>=47&&y<61)atlas[y*width+x]={30,50,255,255};}
    auto hud=g.texture(width,height,DXGI_FORMAT_R8G8B8A8_UNORM,atlas.data());g.submit();
    auto dst=g.texture(width,height,DXGI_FORMAT_R8G8B8A8_UNORM,nullptr);ID3D12Resource* layers[3]={hud.Get(),hud.Get(),nullptr};Cuts cuts{};
    renderer.begin(g.dev.Get(),g.cmd.Get(),0,dst.Get(),cb,cuts,eye,layers);auto world=g.read(dst.Get());
    Captured retained[2];EyeImage privateEyes[2];
    for(unsigned e=0;e<2;e++){
        retained[e].create(g,eye[e],width,height);retained[e].draw(g,renderer,e,eye[e]);
        retained[e].transition(g,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        privateEyes[e]=retained[e].image;
    }
    renderer.begin(g.dev.Get(),g.cmd.Get(),1,dst.Get(),cb,cuts,privateEyes,layers);
    check(g.read(dst.Get())==world,"private stereo preserves every composite pixel, both eyes and valid padded depth rectangle");
    // Use unequal top and bottom bars to catch a shifted recording even
    // when a symmetric matte would hide it. Exercise both eye preferences.
    const Bars authored{.18f,.82f,.10f,.77f};
    for(int preferred=0;preferred<2;++preferred){
        SceneCB framed=cb;framed.view[2]=preferred?3.f:2.f;
        framePicture(framed,authored,&c,&eye[preferred].camera);
        renderer.begin(g.dev.Get(),g.cmd.Get(),1,dst.Get(),framed,cuts,privateEyes,layers);
        const auto film=g.read(dst.Get());
        for(unsigned y=0;y<height;++y){
            const float v=(y+.5f)/height;
            const auto& centerPixel=film[y*width+width/2];
            if(v<authored.top||v>=authored.bottom)
                check(centerPixel==Byte4{0,0,0,255},"cinematic black above and below the authored viewport");
            else check(centerPixel[0]>0||centerPixel[1]>0,"no extra black border within the authored desktop picture");
        }
    }
    unsigned interior=0,leftWing=0,rightWing=0,nearCount=0;
    for(unsigned y=2;y+2<height;y++)for(unsigned x=2;x+2<width;x++){
        const float rx=(2*(x+.5f)/width-1)*c.tx,ry=(1-2*(y+.5f)/height)*c.ty;const auto p=world[y*width+x];
        if(std::min({fabsf(rx+.32f),fabsf(rx-.17f),fabsf(ry+.35f),fabsf(ry-.28f)})<.035f)continue;
        if(nearShape(rx,ry)){check(p[0]>220&&p[1]<25&&p[2]<30,"center silhouette or doubled contour");nearCount++;}
        else{auto ref=background(rx*7,ry*7,0);check(abs(int(p[0])-ref[0])<=2&&abs(int(p[1])-ref[1])<=2,"full-view distant surface color");interior++;
            if(rx<-.92f){check(p[2]==60,"left-eye-only coverage");leftWing++;}
            if(rx>.92f){check(p[2]==180,"right-eye-only coverage");rightWing++;}
        }}
    check(interior>10000&&nearCount>100&&leftWing>1000&&rightWing>1000,"scene coverage");
    cuts.rect[0][0]=88.f/width;cuts.rect[0][1]=47.f/height;cuts.rect[0][2]=104.f/width;cuts.rect[0][3]=61.f/height;
    QuadCB full{};fullscreen(full);full.uv[2]=full.uv[3]=1;full.flags[1]=1;
    QuadCB projected{};check(place(projected,c,{}, {.65f,-.25f,-1.f},.3f,.2f),"world quad in front");projected.uv[0]=88.f/width;projected.uv[1]=47.f/height;projected.uv[2]=16.f/width;projected.uv[3]=14.f/height;
    renderer.begin(g.dev.Get(),g.cmd.Get(),1,dst.Get(),cb,cuts,eye,layers);renderer.layer(g.cmd.Get(),1,0,full);renderer.layer(g.cmd.Get(),1,1,projected);auto ui=g.read(dst.Get());
    check(ui[16*width+20][1]==255,"fullscreen native HUD coordinates");check(ui[54*width+96]==world[54*width+96],"cutout removed at native location");
    unsigned dx=(unsigned)((.65f/c.tx+1)*width*.5f),dy=(unsigned)((1+.25f/c.ty)*height*.5f);check(ui[dy*width+dx][2]>245,"cutout projected at world position");
    full.flags[1]=0;cb={};cb.view[3]=1;cb.eye[0].bounds[2]=cb.eye[0].bounds[3]=1;
    renderer.begin(g.dev.Get(),g.cmd.Get(),2,dst.Get(),cb,cuts,eye,layers);renderer.layer(g.cmd.Get(),2,0,full);auto flat=g.read(dst.Get());
    check(flat[16*width+20][1]==255&&flat[54*width+96][2]>245,"cinematic complete full-screen native HUD");
    // The native headset can provide two eye-specific panels, wrist/gauge and spatial cutouts
    // at the same time. Exercise the exact production desktop routing with those conflicting layers.
    const HudPart conflict[]={HudPart::Panel,HudPart::Panel,HudPart::Cutout,HudPart::Wrist,HudPart::Gauge};
    int painted=0;renderer.begin(g.dev.Get(),g.cmd.Get(),0,dst.Get(),cb,cuts,eye,layers);
    hudDrawOrder(5,true,false,true,false,[&](unsigned i){return conflict[i];},[&](HudPart part,unsigned){
        painted++;renderer.layer(g.cmd.Get(),0,0,part==HudPart::Fullscreen?full:projected);});
    auto corrected=g.read(dst.Get());check(painted==1&&corrected==flat,"mixed screen panels and spatial layers produce exactly one complete HUD");
    int spatial=0;hudDrawOrder(5,false,false,true,false,[&](unsigned i){return conflict[i];},[&](HudPart,unsigned){spatial++;});
    check(spatial==5,"world mode retains actual layers");
    int hidden=0;hudDrawOrder(5,true,false,true,true,[&](unsigned i){return conflict[i];},[&](HudPart,unsigned){hidden++;});
    check(hidden==0,"hidden native panel remains hidden");
    // The game UI is read once on its normal command list. The headset receives the exact
    // completed atlas. The asynchronous recording only ever needs these private retained images.
    auto privateAtlas=g.texture(width,height,DXGI_FORMAT_R8G8B8A8_UNORM,nullptr);
    trans(g.cmd.Get(),hud.Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
    trans(g.cmd.Get(),privateAtlas.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
    g.cmd->CopyResource(privateAtlas.Get(),hud.Get());
    trans(g.cmd.Get(),privateAtlas.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
    forwardHud(g.cmd.Get(),privateAtlas.Get(),dst.Get());auto exact=g.read(dst.Get());check(exact==atlas,"headset HUD byte identity");
    auto wristArt=g.texture(16,14,DXGI_FORMAT_R8G8B8A8_UNORM,nullptr);
    trans(g.cmd.Get(),wristArt.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
    trans(g.cmd.Get(),dst.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
    const D3D12_TEXTURE_COPY_LOCATION wristSrc{hud.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},wristDst{dst.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    const D3D12_BOX wristBox{88,47,0,104,61,1};forwardWrist(g.cmd.Get(),wristArt.Get(),wristSrc,wristDst,wristBox);
    trans(g.cmd.Get(),hud.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    trans(g.cmd.Get(),wristArt.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
    trans(g.cmd.Get(),dst.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
    auto actualWrist=g.read(wristArt.Get());auto headsetWrist=g.read(dst.Get());
    check(headsetWrist==atlas&&std::all_of(actualWrist.begin(),actualWrist.end(),[](auto p){return p==Byte4{30,50,255,255};}),"uncut original wrist matches headset rectangle");
    D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,6,0};ComPtr<ID3D12QueryHeap> times;HR(g.dev->CreateQueryHeap(&qd,IID_PPV_ARGS(&times)));auto timeOut=g.buf(48,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    auto perf=g.texture(1920,1080,DXGI_FORMAT_R8G8B8A8_UNORM,nullptr);
    constexpr unsigned perfSize=2048;
    for(int e=0;e<2;++e){
        std::vector<Byte4> pixels(perfSize*perfSize);std::vector<float> distances(pixels.size());
        for(unsigned y=0;y<perfSize;y++)for(unsigned x=0;x<perfSize;x++){
            const unsigned n=x+perfSize*y;
            pixels[n]={static_cast<unsigned char>(x+e),static_cast<unsigned char>(y),static_cast<unsigned char>((x^y)>>2),255};
            distances[n]=((x/48+y/51)%7)==0?.14f:.01f+float((x*13+y*7)%128)*.000005f;
        }
        col[e]=g.texture(perfSize,perfSize,DXGI_FORMAT_R8G8B8A8_UNORM,pixels.data());dep[e]=g.texture(perfSize,perfSize,DXGI_FORMAT_R32_FLOAT,distances.data());
        eye[e].color.tex=col[e].Get();eye[e].depth.tex=dep[e].Get();eye[e].camera.dw=eye[e].camera.dh=perfSize;
    }
    g.submit();cb={};cb.view[0]=c.tx;cb.view[1]=c.ty;cb.eye[0]=pack(c,eye[0].camera);cb.eye[1]=pack(c,eye[1].camera);
    for(unsigned mode=0;mode<3;mode++){cb.view[2]=mode==2?2.f:1.f;cb.view[3]=mode==0?1.f:0.f;if(mode==0){cb.eye[0].bounds[0]=cb.eye[0].bounds[1]=0;cb.eye[0].bounds[2]=cb.eye[0].bounds[3]=1;}else cb.eye[0]=pack(c,eye[0].camera);
        g.cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,mode*2);for(int j=0;j<12;j++)renderer.begin(g.dev.Get(),g.cmd.Get(),mode,perf.Get(),cb,cuts,eye,layers);
        g.cmd->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,mode*2+1);}
    g.cmd->ResolveQueryData(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,6,timeOut.Get(),0);g.submit();
    UINT64* ts;HR(timeOut->Map(0,nullptr,(void**)&ts));UINT64 freq;HR(g.queue->GetTimestampFrequency(&freq));std::printf("GPU 2048x2048 color/depth per eye -> 1920x1080 world pass average over 12 draws (ms): flat %.3f, one eye %.3f, stereo depth %.3f\n",(ts[1]-ts[0])*1000./freq/12.,(ts[3]-ts[2])*1000./freq/12.,(ts[5]-ts[4])*1000./freq/12.);timeOut->Unmap(0,nullptr);
    timePrivateEyes(g,renderer,eye);
    std::printf("PASS GPU mirror: %u interior, %u occluded, %u left-only and %u right-only samples; private stereo byte identity; single silhouette; fullscreen, spatial cutouts, cinematic HUD.\n",interior,nearCount,leftWing,rightWing);
}

