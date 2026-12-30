// hud_menu_mips and the optional overlays: the production filter, the host's real openUi() / destroyChains() and the real
// begin / record / finish / compose of xrdisplay_v2.h, with a stand-in OpenXR runtime whose swapchains are D3D12 textures. No game, headset or OpenXR runtime. Needs a D3D12 device and Windows' d3dcompiler_47.dll. Build like
// first_steps_graphics_test.cpp:
//   clang++ -std=c++17 -O2 -static -Ideps/openxr/include tools/review_mips.cpp -ld3d12 -ldxgi -ldxguid -luuid
//       -lshell32 -ladvapi32 -lgdi32 -lgdiplus -o review_mips.exe
#include "../mod/src/host.cpp"
#include <d3d12sdklayers.h>
#include <cstdlib>
#include <string>

namespace mips_test {
using Microsoft::WRL::ComPtr;
static void demand(bool value,const char* what){if(!value){fprintf(stderr,"FAIL %s\n",what);std::exit(1);}}
static void good(HRESULT hr,const char* what){if(FAILED(hr)){fprintf(stderr,"FAIL %s 0x%08lx\n",what,(unsigned long)hr);std::exit(1);}}

// ---- the stand-in runtime
struct Request {u32 w,h,levels;XrSwapchainUsageFlags usage;int64_t format;};
struct Images {ID3D12Resource* image[2];u32 at=1;bool held=false;int acquires=0;};
enum class Mode {Honest,RefuseLevels,DropLevels};
static Mode mode=Mode::Honest;
static std::vector<int64_t> offered{DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB};
static std::vector<Request> requests;
static int live=0;
static XrResult XRAPI_CALL formats(XrSession,uint32_t cap,uint32_t* n,int64_t* f){
    *n=(uint32_t)offered.size();
    if(cap)for(size_t i=0;i<offered.size() && i<cap;++i)f[i]=offered[i];
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL create(XrSession,const XrSwapchainCreateInfo* i,XrSwapchain* out){
    requests.push_back({i->width,i->height,i->mipCount,i->usageFlags,i->format});
    if(mode==Mode::RefuseLevels && i->mipCount>1)return XR_ERROR_FEATURE_UNSUPPORTED;
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=i->width;d.Height=i->height;
    d.DepthOrArraySize=1;d.SampleDesc.Count=1;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    d.MipLevels=mode==Mode::DropLevels ? 1 : (UINT16)i->mipCount;
    d.Format=typeless((DXGI_FORMAT)i->format);   // runtimes hand out typeless images: every view has to name its format
    auto* made=new Images{};
    for(auto& image:made->image)
        good(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&image)),"swapchain image");
    ++live;*out=(XrSwapchain)made;return XR_SUCCESS;
}
static XrResult XRAPI_CALL images(XrSwapchain c,uint32_t cap,uint32_t* n,XrSwapchainImageBaseHeader* im){
    *n=2;
    if(cap)for(u32 i=0;i<2;++i)((XrSwapchainImageD3D12KHR*)im)[i].texture=((Images*)c)->image[i];
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL destroy(XrSwapchain c){
    auto* made=(Images*)c;for(auto* image:made->image)image->Release();
    delete made;--live;return XR_SUCCESS;
}
// Both images in turn. One acquired twice, or released without an acquire, is a call-order error in a real runtime.
static XrResult XRAPI_CALL take(XrSwapchain c,const XrSwapchainImageAcquireInfo*,uint32_t* index){
    auto* made=(Images*)c;if(made->held)return XR_ERROR_CALL_ORDER_INVALID;
    made->held=true;made->at^=1;++made->acquires;*index=made->at;return XR_SUCCESS;
}
static XrResult XRAPI_CALL waited(XrSwapchain c,const XrSwapchainImageWaitInfo*){return ((Images*)c)->held ? XR_SUCCESS : XR_ERROR_CALL_ORDER_INVALID;}
static XrResult XRAPI_CALL give(XrSwapchain c,const XrSwapchainImageReleaseInfo*){
    auto* made=(Images*)c;if(!made->held)return XR_ERROR_CALL_ORDER_INVALID;
    made->held=false;return XR_SUCCESS;
}
static XrResult XRAPI_CALL lookup(XrInstance,const char* name,PFN_xrVoidFunction* f){
    *f=strcmp(name,"xrDestroySwapchain")==0 ? (PFN_xrVoidFunction)&destroy : nullptr;
    return *f ? XR_SUCCESS : XR_ERROR_FUNCTION_UNSUPPORTED;
}

// ---- GPU helpers
static ComPtr<ID3D12Fence> finished;
static void run(){
    static u64 serial=0;
    good(cl->Close(),"command list");ID3D12CommandList* lists[]={cl};queue->ExecuteCommandLists(1,lists);
    good(queue->Signal(finished.Get(),++serial),"signal");good(finished->SetEventOnCompletion(serial,ownEv),"fence event");
    demand(WaitForSingleObject(ownEv,20000)==WAIT_OBJECT_0,"GPU timeout");
    good(dev->GetDeviceRemovedReason(),"device");
    good(alloc[0]->Reset(),"allocator");good(cl->Reset(alloc[0],nullptr),"list");
}
static ComPtr<ID3D12Resource> buffer(D3D12_HEAP_TYPE type,UINT64 bytes,D3D12_RESOURCE_STATES state){
    D3D12_HEAP_PROPERTIES hp{};hp.Type=type;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=bytes;d.Height=1;
    d.DepthOrArraySize=1;d.MipLevels=1;d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> out;
    good(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&out)),"buffer");
    return out;
}
struct Level {u32 w=0,h=0;std::vector<u32> p;};
static void write(ID3D12Resource* image,const Level& from){
    const auto d=image->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 total=0;
    dev->GetCopyableFootprints(&d,0,1,0,&fp,nullptr,nullptr,&total);
    demand(fp.Footprint.Width==from.w && fp.Footprint.Height==from.h,"level 0 size");
    auto up=buffer(D3D12_HEAP_TYPE_UPLOAD,total,D3D12_RESOURCE_STATE_GENERIC_READ);
    unsigned char* m=nullptr;good(up->Map(0,nullptr,(void**)&m),"map");
    for(u32 y=0;y<from.h;++y)memcpy(m+fp.Offset+size_t(y)*fp.Footprint.RowPitch,&from.p[size_t(y)*from.w],size_t(from.w)*4);
    up->Unmap(0,nullptr);
    auto b=barrier(image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);cl->ResourceBarrier(1,&b);
    D3D12_TEXTURE_COPY_LOCATION src{up.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}},dst{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    src.PlacedFootprint=fp;cl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    b=barrier(image,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);cl->ResourceBarrier(1,&b);
    run();
}
// The whole-image barrier is also the state check: under the debug layer it fails unless the filter
// returned every level to RENDER_TARGET, the state OpenXR needs at release.
static Level read(ID3D12Resource* image,u32 level){
    const auto d=image->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 total=0;
    dev->GetCopyableFootprints(&d,level,1,0,&fp,nullptr,nullptr,&total);
    auto back=buffer(D3D12_HEAP_TYPE_READBACK,total,D3D12_RESOURCE_STATE_COPY_DEST);
    auto b=barrier(image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);cl->ResourceBarrier(1,&b);
    D3D12_TEXTURE_COPY_LOCATION dst{back.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}},src{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    dst.PlacedFootprint=fp;src.SubresourceIndex=level;cl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    b=barrier(image,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);cl->ResourceBarrier(1,&b);
    run();
    Level out;out.w=fp.Footprint.Width;out.h=fp.Footprint.Height;out.p.resize(size_t(out.w)*out.h);
    unsigned char* m=nullptr;good(back->Map(0,nullptr,(void**)&m),"map");
    for(u32 y=0;y<out.h;++y)memcpy(&out.p[size_t(y)*out.w],m+fp.Offset+size_t(y)*fp.Footprint.RowPitch,size_t(out.w)*4);
    const D3D12_RANGE none{0,0};back->Unmap(0,&none);
    return out;
}

// ---- the reference: an area average in double precision, written without the filter's own weights
struct Pixel {double v[4];};
static void codes(bool ten,u32 p,int out[4]){
    if(ten){out[0]=p&1023;out[1]=(p>>10)&1023;out[2]=(p>>20)&1023;out[3]=p>>30;}
    else for(int k=0;k<4;++k)out[k]=(p>>(8*k))&255;
}
static Pixel decode(bool ten,u32 p){
    int c[4];codes(ten,p,c);Pixel out{};
    for(int k=0;k<4;++k){
        const double v=c[k]/(ten ? (k==3 ? 3. : 1023.) : 255.);
        out.v[k]=ten || k==3 ? v : v<=0.04045 ? v/12.92 : pow((v+0.055)/1.055,2.4);
    }
    return out;
}
static double encode(bool ten,int k,double v){
    if(ten)return v*(k==3 ? 3. : 1023.);
    return 255.*(k==3 ? v : v<=0.0031308 ? v*12.92 : 1.055*pow(v,1/2.4)-0.055);
}
static void compare(const Level& from,const Level& to,bool ten,bool straight){
    demand(to.w==from.w/2 && to.h==from.h/2,"level size");
    const double rx=double(from.w)/to.w,ry=double(from.h)/to.h;
    for(u32 y=0;y<to.h;++y)for(u32 x=0;x<to.w;++x){
        double sum[4]{},tint[3]{};
        const double x0=x*rx,x1=x0+rx,y0=y*ry,y1=y0+ry;
        for(u32 t=(u32)y0;t<from.h && t<y1;++t)for(u32 s=(u32)x0;s<from.w && s<x1;++s){
            const double w=(fmin(x1,s+1.)-fmax(x0,double(s)))*(fmin(y1,t+1.)-fmax(y0,double(t)))/(rx*ry);
            if(!(w>0))continue;
            const auto c=decode(ten,from.p[size_t(t)*from.w+s]);
            for(int k=0;k<4;++k)sum[k]+=w*c.v[k];
            for(int k=0;k<3;++k)tint[k]+=w*c.v[k]*c.v[3];
        }
        if(straight && sum[3]>0)for(int k=0;k<3;++k)sum[k]=tint[k]/sum[3];
        int got[4];codes(ten,to.p[size_t(y)*to.w+x],got);
        for(int k=0;k<4;++k){
            const double want=encode(ten,k,sum[k]);
            if(fabs(want-got[k])>1.25){   // D3D12 allows 0.5 code on the sRGB read and 0.6 on the write
                fprintf(stderr,"FAIL %ux%u -> %ux%u at %u,%u channel %d: %d, area average %.2f\n",from.w,from.h,to.w,to.h,x,y,k,got[k],want);
                std::exit(1);
            }
        }
    }
}
// Thin strokes, a one-pixel checkerboard, noise and every alpha.
static Level art(u32 w,u32 h,bool ten){
    Level out;out.w=w;out.h=h;out.p.resize(size_t(w)*h);u32 seed=0x9e3779b9u;
    for(u32 y=0;y<h;++y)for(u32 x=0;x<w;++x){
        seed=seed*1664525u+1013904223u;
        u32 v=x<w/3 ? ((x+y)&1 ? 0xffffffffu : (ten ? 0xc0000000u : 0xff000000u)) : seed^(seed>>13);
        if(x%17==5 || y%23==7)v=0xffffffffu;
        if(x%19==3)v=0;
        out.p[size_t(y)*w+x]=v;
    }
    return out;
}
static void filter(u32 index,const Level& base,bool ten,bool premultiplied){
    auto* image=uiSc.img[index];
    write(image,base);
    demand(hud_menu_mips::record(cl,index,image,premultiplied),"filter recorded");run();
    auto above=read(image,0);
    demand(above.p==base.p,"level 0 is untouched");
    for(u32 m=1;m<hud_menu_mips::state.levels;++m){auto next=read(image,m);compare(above,next,ten,!premultiplied);above=next;}
}

// ---- the game's side: a new generation of named HUD images
static void publish(u32 w,u32 h,DXGI_FORMAT format){
    static std::vector<ComPtr<ID3D12Resource>> kept;   // the names live as long as the images and handles
    const LONG g=S->uiGen+1;
    for(int i=0;i<GV_UITEX;++i){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;d.Format=format;
        d.DepthOrArraySize=1;d.MipLevels=1;d.SampleDesc.Count=1;
        d.Flags=D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS|D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ComPtr<ID3D12Resource> image;
        good(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_SHARED,&d,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&image)),"shared HUD image");
        wchar_t name[96],suffix[32];_snwprintf(suffix,32,L"_u%ld_ui%d",(long)g,i);suffix[31]=0;gvName(name,96,g_pid,suffix);
        HANDLE handle=nullptr;good(dev->CreateSharedHandle(image.Get(),nullptr,GENERIC_ALL,name,&handle),"HUD image name");
        kept.push_back(image);
    }
    S->uiW=w;S->uiH=h;S->uiFmt=format;S->uiGen=g;
}
static const XrSwapchainUsageFlags ordinary=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
// Open the newest generation. `levels` is what the HUD image must end with, `tries` how often it was requested.
static void open(u32 levels,size_t tries,const char* what){
    requests.clear();openUi();
    demand(uiGenOpen==S->uiGen && S->uiOk==1 && uiSc.sc && uiSc.n==2,what);
    demand(requests.size()==tries+1,what);   // + the world-space UI image
    const auto& hud=requests[tries-1];const auto& world=requests[tries];
    demand(hud.levels==levels && hud.w==S->uiW && hud.h==S->uiH,what);
    demand(hud.usage==(ordinary|XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT|(levels>1 ? XR_SWAPCHAIN_USAGE_SAMPLED_BIT : 0)),"HUD image usage");
    demand(world.levels==1 && world.usage==ordinary,"the world-space UI image is as before");
    demand(uiSc.img[0]->GetDesc().MipLevels==levels && hud_menu_mips::state.levels==levels,what);
    if(levels==1)demand(!hud_menu_mips::record(cl,0,uiSc.img[0],true),"nothing recorded for an ordinary image");
}

// ---- the optional overlays (xrdisplay_v2.h) on the same device: the images they show and when those are replaced
// The game's HUD images of generation g, `outside` everywhere but `inside` in the ammo panel's rectangle; image i adds i*16 to the
// green. The handles are the names' only owners, so the same names can be given to other images: a generation opened a second time.
static const int32_t panelPx[4]={32,16,64,40};
static void paintHud(LONG g,u32 w,u32 h,u32 outside,u32 inside){
    static std::vector<HANDLE> names;static std::vector<ComPtr<ID3D12Resource>> images;static ComPtr<ID3D12DescriptorHeap> heap;
    for(HANDLE n:names)CloseHandle(n);
    names.clear();images.clear();
    if(!heap){D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=1;good(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)),"target heap");}
    const auto target=heap->GetCPUDescriptorHandleForHeapStart();
    for(int i=0;i<GV_UITEX;++i){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        d.DepthOrArraySize=1;d.MipLevels=1;d.SampleDesc.Count=1;
        d.Flags=D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS|D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ComPtr<ID3D12Resource> image;
        good(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_SHARED,&d,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&image)),"shared HUD image");
        wchar_t name[96],suffix[32];_snwprintf(suffix,32,L"_u%ld_ui%d",(long)g,i);suffix[31]=0;gvName(name,96,g_pid,suffix);
        HANDLE handle=nullptr;good(dev->CreateSharedHandle(image.Get(),nullptr,GENERIC_ALL,name,&handle),"HUD image name");
        names.push_back(handle);images.push_back(image);
        const auto rgba=[&](u32 p,float out[4]){p+=u32(i)*0x1000u;for(int k=0;k<4;++k)out[k]=float((p>>(8*k))&255)/255.f;};
        float all[4],box[4];rgba(outside,all);rgba(inside,box);
        dev->CreateRenderTargetView(image.Get(),nullptr,target);
        auto b=barrier(image.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);cl->ResourceBarrier(1,&b);
        const D3D12_RECT r{panelPx[0],panelPx[1],panelPx[0]+panelPx[2],panelPx[1]+panelPx[3]};
        cl->ClearRenderTargetView(target,all,0,nullptr);cl->ClearRenderTargetView(target,box,1,&r);
        b=barrier(image.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);cl->ResourceBarrier(1,&b);run();
    }
    S->uiW=w;S->uiH=h;S->uiFmt=DXGI_FORMAT_R8G8B8A8_UNORM;S->uiGen=g;
}
static int acquiresOf(const Chain& c){return ((Images*)c.sc)->acquires;}
// The panel's picture: one colour all over its w x h, clear outside. want is RGBA, as the game's image.
static bool ammoIs(u32 want){
    namespace dh=display_hud;const bool swapped=typeless(dh::ammoSc.fmt)==DXGI_FORMAT_B8G8R8A8_TYPELESS;
    const auto got=read(dh::ammoSc.img[dh::ammoIdx],0);
    for(u32 y=0;y<got.h;y+=3)for(u32 x=0;x<got.w;x+=3){
        const bool in=x<u32(dh::ammoShown.w) && y<u32(dh::ammoShown.h);int c[4],e[4];
        codes(false,got.p[size_t(y)*got.w+x],c);codes(false,in ? want : 0,e);if(swapped)std::swap(c[0],c[2]);
        for(int k=0;k<4;++k)if(abs(c[k]-e[k])>1){fprintf(stderr,"ammo panel at %u,%u channel %d: %d, not %d\n",x,y,k,c[k],e[k]);return false;}
    }
    return true;
}
static void overlays(){
    namespace dh=display_hud;
    static GvSharedBlock data{};const int before=live;
    dh::block=&data;dh::cfg={};dh::cfg.ranged=true;dh::cfg.rangedOpacity=100;dh::cfg.rangedDelayMs=0;S->uiPremul=1;
    GvShared::Wui piece[2]{};   // the ammo icon inside the whole ammo panel, as the game DLL publishes them
    piece[0].kind=5;piece[0].pos[1]=1.5f;piece[0].pos[2]=-.6f;piece[0].size[0]=.1f;piece[0].size[1]=.06f;piece[0].px[0]=50;piece[0].px[1]=24;piece[0].px[2]=20;piece[0].px[3]=16;
    piece[1].kind=7;piece[1].size[0]=.0005f;piece[1].size[1]=.0003f;memcpy(piece[1].px,panelPx,sizeof panelPx);
    u64 now=1000,fence=100;
    // One host frame of the overlays. True = the ammo image was acquired. A repeated frame keeps the last fence.
    const auto frame=[&](bool readable,u32 image,bool queued=true,bool repeated=false){
        now+=11;if(!repeated)++fence;
        dh::begin(now,true,readable,image,fence,piece,2);const bool took=dh::ammoAcquired;
        dh::record(cl,readable,false);run();dh::finish(queued,now);
        demand(!dh::ammoAcquired && !((Images*)dh::ammoSc.sc)->held,"every acquired image is released");return took;
    };
    const LONG g=S->uiGen+1;paintHud(g,229,131,0xff303030u,0xff2040c0u);openUi();
    demand(uiGenOpen==g,"HUD images open");dh::ammoWanted=true;
    demand(!frame(true,0) && dh::ammoPso && live==before+1,"the first frame only sets the panel up");
    demand(frame(true,0) && dh::ammoImage && dh::ammoShown.w==512 && dh::ammoShown.h==307 && ammoIs(0xff2040c0u),"the panel's rectangle, and nothing beside it");
    demand(frame(true,2) && ammoIs(0xff2060c0u),"the HUD image of this frame, not another of the ring");
    demand(!frame(true,2,true,true),"an unchanged HUD image is not drawn again");

    // Frames that cannot draw the panel leave the picture on show alone.
    const int acquires=acquiresOf(dh::ammoSc);const u64 kept=dh::ammoShown.fence;
    const auto untouched=[&](const char* what){demand(dh::ammoImage && dh::ammoShown.fence==kept && acquiresOf(dh::ammoSc)==acquires && ammoIs(0xff2060c0u),what);};
    demand(!frame(false,2),"HUD image not read: no acquire");untouched("HUD image not read: the last picture stays");
    demand(!frame(true,GV_UITEX),"no such HUD image: no acquire");untouched("no such HUD image: the last picture stays");
    for(int bad=0;bad<4;++bad){
        const int32_t from[4][4]={{200,16,64,40},{32,100,64,40},{-1,16,64,40},{32,16,INT32_MAX,40}};
        memcpy(piece[1].px,from[bad],sizeof panelPx);memcpy(piece[0].px,from[bad],8);piece[0].px[2]=piece[0].px[3]=4;
        demand(!frame(true,2),"a rectangle outside the HUD image: no acquire");untouched("a rectangle outside the HUD image: the last picture stays");
    }
    memcpy(piece[1].px,panelPx,sizeof panelPx);piece[0].px[0]=50;piece[0].px[1]=24;piece[0].px[2]=20;piece[0].px[3]=16;
    demand(frame(true,1,false) && !dh::ammoImage,"a list that was not queued shows nothing");
    demand(frame(true,1) && dh::ammoImage && ammoIs(0xff2050c0u),"and the next good frame draws it again");
    dh::cfg.rangedOpacity=50;const int half=int(encode(false,0,.5*decode(false,0xc0).v[0])+.5);
    demand(frame(true,0) && ammoIs(0x80000000u|(u32(encode(false,2,.5*decode(false,0x200000).v[2])+.5)<<16)|(u32(encode(false,1,.5*decode(false,0x4000).v[1])+.5)<<8)|u32(half)),"half opacity, premultiplied light");
    dh::cfg.rangedOpacity=100;puts("PASS ammo panel: its own rectangle and HUD image, opacity, and a frame that cannot draw it keeps the last picture");

    // The same generation number again, as other images: views made for the first ones would still show (or crash on) those.
    const u32 serial=uiTexSerial;destroyChains();
    demand(uiTexSerial!=serial && !uiGenOpen && !uiTex[0] && dh::ammoSc.sc,"every HUD image released, the overlay's own kept");
    paintHud(g,229,131,0xff303030u,0xff30c050u);openUi();
    demand(uiGenOpen==g && dh::ammoHeapSerial!=uiTexSerial,"the same generation reopened, the views not yet renewed");
    demand(frame(true,0) && dh::ammoHeapSerial==uiTexSerial && ammoIs(0xff30c050u),"the reopened images are the ones shown");
    demand(frame(true,2) && ammoIs(0xff30e050u),"every image of the reopened ring");
    paintHud(g+1,180,140,0xff303030u,0xffc08020u);openUi();
    demand(uiGenOpen==g+1 && frame(true,1) && dh::ammoHeapSerial==uiTexSerial && ammoIs(0xffc09020u),"a new generation of another size");
    puts("PASS ammo panel: its views follow the HUD images through teardown, the same generation reopened and a resize");

    // All three together, submitted: the records of the images shown decide, and nothing that was there is covered or lost.
    dh::cfg.katana=dh::cfg.sight=true;S->vitOk=1;S->vitHp=60;S->vitHpMax=100;S->vitRes=2;S->vitResMax=5;
    auto& shot=data.display.image[3];shot.fence=77;shot.generation=(u32)texGen;shot.epoch=5;shot.localOrigin=2;shot.mask=GV_DISPLAY_BLADE|GV_DISPLAY_BOW;
    shot.guard[0]=-.3f;shot.guard[1]=shot.tip[1]=1.3f;shot.guard[2]=shot.tip[2]=-.6f;shot.tip[0]=.4f;
    shot.bowHand[0]=-.2f;shot.bowHand[1]=1.4f;shot.bowHand[2]=-.5f;shot.bowDirection[2]=-1;shot.bowPower=1;shot.bowZeroM=shot.arrowZeroM=25;
    Shown eye[2]{};for(auto& e:eye){e.valid=true;e.fence=77;e.epoch=5;e.localOrigin=2;e.raw.q[3]=e.imgPose.q[3]=1;}
    XrCompositionLayerBaseHeader old[3]{};const XrCompositionLayerBaseHeader* layers[8];u32 n=0;
    const auto submit=[&](int native,bool allowed,u32 flags,u32 first=3){
        memset(layers,0,sizeof layers);n=first;for(u32 i=0;i<n;++i)layers[i]=&old[i<3 ? i : 2];
        dh::Submit in;in.allowed=allowed;in.uiPicked=true;in.uiFlags=flags;in.uiFence=fence;in.eyes=eye;in.native=native;in.pieces=piece;in.count=2;
        in.head.orientation.w=1;in.head.position.y=1.6f;in.now=now;dh::compose(layers,n,1,in);return n;
    };
    const auto chainAt=[&](u32 i){return ((const XrCompositionLayerQuad*)layers[i])->subImage.swapchain;};
    for(int i=0;i<4;++i){submit(-1,true,GV_UI_WORLD);frame(true,u32(i)%GV_UITEX);}   // set-up, then each image's first picture
    for(int native:{-1,0,1}){
        demand(submit(native,true,GV_UI_WORLD)==6 && layers[0]==&old[0] && layers[4]==&old[1] && layers[5]==&old[2],"above the scene, below every layer that was there");
        demand(chainAt(1)==dh::bladeImage.chain.sc && chainAt(2)==dh::ammoSc.sc && chainAt(3)==dh::sightImage.chain.sc,"the blade, the ammo panel and the sight");
    }
    demand(submit(-1,true,GV_UI_HEAD)==6 && submit(-1,true,GV_UI_WORLD,6)==7 && submit(-1,true,GV_UI_WORLD,7)==7,"only into layers nothing else needs, one always left free");
    frame(true,0);shot.mask|=GV_DISPLAY_DRAWN;eye[0].fence=eye[1].fence=78;shot.fence=78;
    demand(submit(-1,true,GV_UI_WORLD)==5 && chainAt(2)==dh::sightImage.chain.sc,"no ammo panel while an arrow is drawn");
    eye[1].epoch=6;demand(submit(1,true,GV_UI_WORLD)==3,"an image of another scene has no record");eye[1].epoch=5;
    for(u32 flags:{u32(GV_UI_FULL),u32(GV_UI_WORLD|GV_UI_INTACT),u32(GV_UI_WORLD|GV_UI_ACTIVITY),0u})demand(submit(-1,true,flags)==3 && !dh::ammoWanted && !dh::sightWanted,"nothing with a menu, a cutscene or no game HUD");
    demand(submit(-1,true,GV_UI_WORLD)==5 && submit(-1,false,GV_UI_WORLD)==3 && !dh::ammoWanted,"nothing outside first-person play");
    puts("PASS overlays: placed with the shown images' own records, above the scene and below every existing layer, or not at all");

    dh::bladeImage.drop();dh::sightImage.drop();dh::dropAmmo();
    demand(live==before && dh::ammoHeapSerial==UINT32_MAX && !dh::ammoHeap && !dh::ammoImage,"teardown frees the overlays' images and forgets the views");
    dh::block=nullptr;dh::cfg={};
}

// Read only, on unless a 0 is saved, and the file keeps every byte.
static void settings(){
    const struct {const char* text;bool on;} cases[]={{nullptr,true},{"[gotvr]\r\nhud_black_key=1\r\n",true},
        {"[gotvr]\r\nhud_menu_mips=0\r\n",false},{"[gotvr]\r\nhud_menu_mips=1\r\nhud_black_key=1\r\n",true},
        {"[other]\r\nhud_menu_mips=0\r\n",true},{"[gotvr]\r\nhud_black_key=1\r\nhud_menu_mips = 0\r\n",false}};
    wchar_t temp[MAX_PATH];demand(GetTempPathW(MAX_PATH,temp)!=0,"temp path");
    int number=0;
    for(const auto& c:cases){
        const std::wstring dir=std::wstring(temp)+L"gotvr_review_mips_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(number++);
        const std::wstring file=dir+L"\\gotvr.ini";
        demand(CreateDirectoryW(dir.c_str(),nullptr)!=0,"temp folder");
        if(c.text){FILE* f=_wfopen(file.c_str(),L"wb");demand(f!=nullptr,"ini");fwrite(c.text,1,strlen(c.text),f);fclose(f);}
        hud_menu_mips::enabled=!c.on;hud_menu_mips::load(dir.c_str());
        const bool on=hud_menu_mips::enabled;
        bool same=GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES;
        if(c.text){
            char now[256]={};FILE* f=_wfopen(file.c_str(),L"rb");size_t n=0;
            if(f){n=fread(now,1,sizeof now,f);fclose(f);}
            same=n==strlen(c.text) && !memcmp(now,c.text,n);
            DeleteFileW(file.c_str());
        }
        RemoveDirectoryW(dir.c_str());
        demand(on==c.on,"hud_menu_mips value");demand(same,"gotvr.ini is never written");
    }
    hud_menu_mips::enabled=false;
    puts("PASS hud_menu_mips: on when absent or 1, a saved 0 wins, gotvr.ini unchanged");
}

static int test(){
    demand(hud_menu_mips::selfTest(),"filter weights");
    puts("PASS filter weights: every source texel counts once for sides 2 to 4099, odd sides included");
    settings();
    g_log=stderr;
    ComPtr<ID3D12Debug> debug;
    if(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))debug->EnableDebugLayer();
    good(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)),"D3D12 device");
    ComPtr<ID3D12InfoQueue> info;dev->QueryInterface(IID_PPV_ARGS(&info));
    D3D12_COMMAND_QUEUE_DESC q{};good(dev->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"queue");
    good(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc[0])),"allocator");
    good(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc[0],nullptr,IID_PPV_ARGS(&cl)),"list");
    good(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&finished)),"fence");
    good(dev->CreateFence(10,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&ownFence)),"host fence");
    ownEv=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    static GvShared shared{};S=&shared;S->uiPremul=1;g_pid=GetCurrentProcessId();texGen=1;
    gipa=lookup;xrEnumerateSwapchainFormats_=formats;xrCreateSwapchain_=create;xrEnumerateSwapchainImages_=images;
    xrAcquireSwapchainImage_=take;xrWaitSwapchainImage_=waited;xrReleaseSwapchainImage_=give;
    namespace mm=hud_menu_mips;
    auto& state=mm::state;
    const auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM,ten=DXGI_FORMAT_R10G10B10A2_UNORM;

    mm::enabled=false;publish(229,131,rgba);open(1,1,"off: the ordinary HUD image");
    demand(!state.pipeline && !state.views && !state.targets,"off: no shader, pipeline or heap");
    puts("PASS off: one ordinary single-level request, original usage flags, no GPU objects, nothing recorded");

    mm::enabled=true;publish(229,131,rgba);open(4,1,"on: four levels");
    auto* const heap=state.views.Get();
    for(u32 i:{0u,1u})for(bool premultiplied:{true,false})filter(i,art(229,131,false),false,premultiplied);
    demand(!mm::record(cl,0,uiSc.img[1],true) && !mm::record(cl,2,uiSc.img[0],true),"an image that is not ours is left alone");
    puts("PASS on: odd sizes 229x131 to 28x16, both images, premultiplied and straight alpha match the area average");

    // One-pixel black and white: half the light is code 188. Skipping texels gives 0 or 255, averaging the codes 128.
    publish(64,64,rgba);open(3,1,"resized: three levels");
    demand(state.views.Get()==heap,"the heap survives a resize");
    Level board;board.w=board.h=64;board.p.resize(64*64);
    for(u32 i=0;i<64*64;++i)board.p[i]=((i%64+i/64)&1) ? 0xffffffffu : 0xff000000u;
    filter(1,board,false,true);
    for(u32 m:{1u,2u}){
        const auto half=read(uiSc.img[1],m);
        for(u32 p:half.p){
            int c[4];codes(false,p,c);demand(c[0]>=187 && c[0]<=189 && c[1]==c[0] && c[2]==c[0] && c[3]==255,"checkerboard keeps half its light");
        }
    }
    // Opaque white beside see-through red: with straight alpha the hidden red must not reach the letter's edge.
    for(u32 i=0;i<64*64;++i)board.p[i]=(i&1) ? 0x000000ffu : 0xffffffffu;
    filter(0,board,false,false);
    const auto edge=read(uiSc.img[0],1);
    for(u32 p:edge.p){
        int c[4];codes(false,p,c);demand(c[0]>=254 && c[1]>=254 && c[2]>=254 && c[3]>=127 && c[3]<=128,"no hidden colour at a straight-alpha edge");
    }
    puts("PASS thin detail: linear-light average, no skipped texels, no bleeding from see-through texels");

    offered={DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};publish(200,152,rgba);open(4,1,"BGRA runtime");
    filter(0,art(200,152,false),false,true);
    offered={ten};publish(133,90,ten);open(3,1,"10-bit runtime");
    filter(1,art(133,90,true),true,true);
    offered={DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB};
    publish(24,24,rgba);open(1,1,"too small for smaller levels");
    puts("PASS formats: RGBA, BGRA and 10-bit, and a tiny image stays ordinary");

    // A HUD command still on the GPU: neither the image nor its views may change before it retires.
    publish(229,131,rgba);open(4,1,"before a resize");
    auto* const kept=uiSc.img[0];publish(180,140,rgba);uiRetireFence=11;requests.clear();openUi();
    demand(requests.empty() && uiSc.img[0]==kept && state.levels==4 && state.images[0]==kept,"nothing changes while the GPU reads it");
    good(ownFence->Signal(11),"retire");open(4,1,"after the GPU finished");
    filter(0,art(180,140,false),false,true);
    destroyChains();
    demand(!uiSc.sc && live==0 && state.levels==1 && !mm::record(cl,0,kept,true),"teardown leaves nothing to record");
    open(4,1,"the same generation reopened");filter(1,art(180,140,false),false,true);
    puts("PASS lifetime: resize waits for the GPU, teardown and reopening");

    obsCapturePresent=true;publish(229,131,rgba);open(1,1,"recorder: ordinary image");obsCapturePresent=false;
    render_bridge::requested=true;publish(229,131,rgba);open(1,1,"frame generator: ordinary image");render_bridge::requested=false;
    publish(229,131,rgba);open(4,1,"both gone");
    for(auto bad:{Mode::RefuseLevels,Mode::DropLevels}){
        mode=bad;publish(229,131,rgba);open(1,2,"refused: the ordinary image instead");
        demand(state.rejected && live==2,"refusal is remembered and its image freed");
        publish(150,150,rgba);open(1,1,"not asked again this session");
        mode=Mode::Honest;state.rejected=false;
    }
    publish(229,131,rgba);open(4,1,"working runtime");
    demand(!mm::attach(dev,uiSc.img,uiSc.n,230,131,4,uiSc.fmt) && state.levels==1,"wrong size refused");
    demand(!mm::attach(dev,uiSc.img,uiSc.n,229,131,3,uiSc.fmt) && state.levels==1,"wrong level count refused");
    demand(!mm::attach(dev,uiSc.img,mm::maxImages+1,229,131,4,uiSc.fmt),"too many images refused");
    demand(mm::plan(nullptr,DXGI_FORMAT_R16G16B16A16_FLOAT,229,131)==1,"no pipeline: ordinary image");
    puts("PASS failures: a refusal, missing levels, wrong sizes and other layers all end with a working ordinary image");

    overlays();
    destroyChains();demand(live==0,"every swapchain destroyed");run();
    int errors=0;
    if(info)for(UINT64 i=0;i<info->GetNumStoredMessages();++i){
        SIZE_T bytes=0;info->GetMessage(i,nullptr,&bytes);std::vector<char> data(bytes);
        auto* message=reinterpret_cast<D3D12_MESSAGE*>(data.data());
        if(SUCCEEDED(info->GetMessage(i,message,&bytes)) && message->Severity<=D3D12_MESSAGE_SEVERITY_ERROR){
            ++errors;fprintf(stderr,"D3D12 %d: %s\n",(int)message->ID,message->pDescription);
        }
    }
    demand(!errors,"D3D12 debug layer");
    puts(info ? "PASS D3D12 debug layer: no errors" : "NOTE D3D12 debug layer not installed: resource states were not validated");
    return 0;
}
} // namespace mips_test

int main(){return mips_test::test();}
