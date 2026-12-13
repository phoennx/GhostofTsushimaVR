#pragma once
namespace first_steps_panel {
using first_steps::Lesson;
using first_steps_host::Binding;
using vrprompt::Control;
static constexpr int width=1152,height=428,inviteHeight=104;
static Chain sc;static bool tried=false,ready=false,have=false;
static HDC dc=nullptr;static HBITMAP bitmap=nullptr,oldBitmap=nullptr;static unsigned* pixels=nullptr;
static ID3D12Resource* uploads[3]{};static D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
static ID3D12Resource* roomImage=nullptr;
static ID3D12DescriptorHeap* roomSrv=nullptr;
static std::wstring previousText;
static XrPosef placement{};static bool placed=false,placedRoom=false;static LONG recenter=0;static uint32_t origin=0;
static std::wstring wide(const char* t){
    if(!t||!*t)return {};
    const int n=MultiByteToWideChar(CP_UTF8,0,t,-1,nullptr,0);
    if(n<2)return {};std::wstring v(n,L'\0');MultiByteToWideChar(CP_UTF8,0,t,-1,v.data(),n);v.pop_back();return v;
}
static std::wstring buttonName(int h,Control c){return wide(vrprompt::label(h,c));}
static int meshPart(int hand,Control c){return first_steps_controller_parts::bound(hand,c);}
#include "first_steps_copy.h"
#include "first_steps_card.h"
static void stop(){
    first_steps_gpu::drop(roomSrv);first_steps_gpu::drop(roomImage);killChain(sc);for(auto& u:uploads)first_steps_gpu::drop(u);
    if(dc&&oldBitmap)SelectObject(dc,oldBitmap);
    if(dc)DeleteDC(dc);if(bitmap)DeleteObject(bitmap);card::stopFonts();
    dc=nullptr;bitmap=oldBitmap=nullptr;pixels=nullptr;ready=have=false;
}
static bool init(){
    if(tried)return ready;tried=true;
    auto build=[](){
        if(!makeOverlayChain(sc,width,height))return false;
        const auto d=sc.img[0]->GetDesc();UINT64 size=0;dev->GetCopyableFootprints(&d,0,1,0,&fp,nullptr,nullptr,&size);
        for(auto& u:uploads)if(!first_steps_gpu::upload(&u,size))return false;
        BITMAPINFO i{};i.bmiHeader.biSize=sizeof i.bmiHeader;i.bmiHeader.biWidth=width;i.bmiHeader.biHeight=-height;
        i.bmiHeader.biPlanes=1;i.bmiHeader.biBitCount=32;i.bmiHeader.biCompression=BI_RGB;
        dc=CreateCompatibleDC(nullptr);bitmap=CreateDIBSection(dc,&i,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);if(!dc||!bitmap||!pixels)return false;
        oldBitmap=(HBITMAP)SelectObject(dc,bitmap);
        return card::initFonts();
    };
    ready=build();if(!ready){stop();logf("VR practice: prompt image unavailable; menu controls stay live");}return ready;
}
struct Frame {Page page;bool upload=false,recorded=false;u32 index=0;std::wstring signature;};
static Frame prepare(bool title){
    Frame f;if(!title||first_steps_host::renderFailed)return f;
    first_steps_host::loadConfig();if(!first_steps_host::cfg.enabled||!init())return f;
    f.page=content();first_steps_host::room.lessonEnabled=!f.page.disabled;if(f.page.title.empty())return f;
    const auto &p=f.page;
    f.signature=p.title+L"\n"+p.description+L"\n"+p.note+L"\n"+p.section+L"\n"+std::to_wstring(p.number);
    for(const auto &control:{p.hands[0],p.hands[1],p.additional[0],p.additional[1],p.navigation[0],p.navigation[1]}){
        f.signature+=L"\n"+std::to_wstring(unsigned(control.key))+L" "+control.label;
    }
    const unsigned state=p.active|p.disabled<<1|p.success<<2|p.cue<<3|p.finish<<4|p.back<<5|p.skip<<6|p.informational<<7;
    f.signature+=L"\n"+std::to_wstring(state);
    if(!have||previousText!=f.signature)f.upload=!sc.broken&&acquire(sc,f.index);
    return f;
}
static bool roomTexture(){
    if(roomImage&&roomSrv)return true;
    auto desc=sc.img[0]->GetDesc();desc.Format=sc.fmt;desc.Flags=D3D12_RESOURCE_FLAG_NONE;
    D3D12_HEAP_PROPERTIES mem{};mem.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=1;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if(FAILED(dev->CreateCommittedResource(&mem,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(&roomImage)))||
       FAILED(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&roomSrv)))){
        first_steps_gpu::drop(roomSrv);first_steps_gpu::drop(roomImage);return false;
    }
    dev->CreateShaderResourceView(roomImage,nullptr,roomSrv->GetCPUDescriptorHandleForHeapStart());return true;
}
static void record(Frame& f,ID3D12GraphicsCommandList*c,int slot){
    if(!f.upload)return;
    if(f.page.active&&!roomTexture()){first_steps_host::renderFailed=true;return;}
    card::paint(f.page);
    GdiFlush();unsigned char* data=nullptr;D3D12_RANGE read{0,0};
    if(FAILED(uploads[slot]->Map(0,&read,(void**)&data)))return;
    const bool swap=typeless(sc.fmt)!=DXGI_FORMAT_B8G8R8A8_TYPELESS;
    for(int y=0;y<(f.page.active?height:inviteHeight);y++){
        auto* to=(unsigned*)(data+fp.Offset+size_t(y)*fp.Footprint.RowPitch);
        for(int x=0;x<width;x++){auto p=pixels[y*width+x];if(swap)p=((p&255)<<16)|(p&0xff00)|((p>>16)&255);to[x]=p|0xff000000u;}
    }
    uploads[slot]->Unmap(0,nullptr);auto* image=sc.img[f.index];
    auto br=barrier(image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);c->ResourceBarrier(1,&br);
    D3D12_TEXTURE_COPY_LOCATION to{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},from{uploads[slot],D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};from.PlacedFootprint=fp;
    const D3D12_BOX copied{0,0,0,width,UINT(f.page.active?height:inviteHeight),1};
    c->CopyTextureRegion(&to,0,0,0,&from,&copied);std::swap(br.Transition.StateBefore,br.Transition.StateAfter);c->ResourceBarrier(1,&br);
    if(f.page.active){
        auto sampling=barrier(roomImage,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
        c->ResourceBarrier(1,&sampling);to.pResource=roomImage;c->CopyTextureRegion(&to,0,0,0,&from,&copied);
        std::swap(sampling.Transition.StateBefore,sampling.Transition.StateAfter);c->ResourceBarrier(1,&sampling);
    }
    f.recorded=true;
}
static void release(Frame& f){if(f.upload){::release(sc);if(f.recorded&&sc.everReleased){previousText=f.signature;have=true;}}}
static XrPosef anchor(const XrPosef& h,bool active){
    if(!placed||placedRoom!=active||recenter!=S->theaterRecenter||origin!=first_steps_host::origin){
        const auto& q=h.orientation;float fx=-2*(q.x*q.z+q.w*q.y),fz=-(1-2*(q.x*q.x+q.y*q.y));
        const float len=std::hypot(fx,fz);if(len<.02f){fx=0;fz=-1;}else{fx/=len;fz/=len;}
        const float yaw=atan2f(-fx,-fz)*.5f,d=active?1.65f:2.f;
        placement.orientation={0,sinf(yaw),0,cosf(yaw)};placement.position={h.position.x+d*fx,h.position.y+(active?.11f:-.48f),h.position.z+d*fz};
        placed=true;placedRoom=active;recenter=S->theaterRecenter;origin=first_steps_host::origin;
    }
    return placement;
}
static first_steps_gpu::Card sceneCard(const Frame& f){
    if(!f.page.active||!roomSrv||(!f.recorded&&(!have||f.signature!=previousText)))return {};
    auto pose=anchor(first_steps_host::rawHead,true);
    // Keep the opponent's face and sword visible in the centre of the standoff.
    if(first_steps_host::room.lesson==first_steps::Lesson::Standoff)pose.position.y+=.40f;
    return {roomSrv,pose,{1.25f,1.25f*height/width}};
}
static bool compose(const Frame& frame,bool title,const XrPosef& h,const XrCompositionLayerQuad* screen,
                    const first_steps_gpu::Frame& models,const XrCompositionLayerBaseHeader** layers,u32& n,u32 cap,
                    XrCompositionLayerQuad& panel,XrCompositionLayerProjection& roomLayer){
    using namespace first_steps_host;
    if(!title||!have||frame.signature.empty()){placed=false;return false;}
    if(!first_steps_host::room.active && frame.signature!=previousText)return false;
    const bool active=room.active;
    if(active){
        if(first_steps_host::renderFailed||!models.drawn||cap<1)return false;
        roomLayer={XR_TYPE_COMPOSITION_LAYER_PROJECTION};roomLayer.space=local;roomLayer.viewCount=2;roomLayer.views=models.view;
        layers[0]=(const XrCompositionLayerBaseHeader*)&roomLayer;n=1;return true;
    }
    if(!active&&n>=cap)return false;
    panel={XR_TYPE_COMPOSITION_LAYER_QUAD};panel.space=local;panel.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
    panel.subImage.swapchain=sc.sc;panel.subImage.imageRect={{0,0},{width,active?height:inviteHeight}};
    if(!screen){panel.pose=anchor(h,false);}else{panel.pose=screen->pose;panel.space=screen->space;panel.pose.position.y-=screen->size.height*.56f;placed=false;}
    float widthM=active?1.25f:1.55f;panel.size={widthM,widthM*float(active?height:inviteHeight)/width};
    // A freshly signalled draw cue must never present the previous wait instruction.
    if(frame.signature==previousText)layers[n++]=(const XrCompositionLayerBaseHeader*)&panel;
    return true;
}
}

