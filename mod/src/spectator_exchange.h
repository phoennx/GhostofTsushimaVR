#pragma once
#include <windows.h>
#include <d3d12.h>
#include <cstdint>
#include <cwchar>
#include "spectator_view.h"

namespace spectator {
constexpr unsigned slotCount=3,maxWidth=3840,maxHeight=2160;
inline int newestEye(int preferred,bool left,bool right,uint64_t leftFence,uint64_t rightFence){
    if(!left)return 1;
    if(!right)return 0;
    return leftFence==rightFence?preferred:leftFence>rightFence?0:1;
}
inline int singleEye(int anchor,int preferred,bool readyPreferred,bool recentPair,bool recentPreferred){
    if(recentPair)return -1;
    if(readyPreferred)return preferred;
    return anchor!=preferred&&recentPreferred?-1:anchor;
}
struct Request {uint32_t w=0,h=0,format=0,epoch=0,origin=UINT32_MAX;int preferred=0;Bars bars{};
    // The two low bits select a side and, independently, single-view recording.
    // Existing requests (0 and 1) continue to request a centered composition.
    int eye() const {return preferred&1;}
    bool single() const {return (preferred&2)!=0;}
};
struct Image {uint32_t owner=0,generation=0,epoch=0,origin=0,frame=0,mode=0;uint64_t cut=0,ready=0,at=0;Bars bars{};};
// A desktop view may outlive a missed eye publication, but never a camera
// change. This stamp is local to each process and does not change the exchange.
struct ViewStamp {
    uint32_t epoch=0,origin=0,frame=0;uint64_t cut=0,at=0;
    bool recent(uint32_t currentEpoch,uint32_t currentOrigin,uint32_t currentFrame,
                uint64_t currentCut,uint64_t now,uint32_t frames,uint64_t ms) const {
        return at && epoch==currentEpoch && origin==currentOrigin && cut==currentCut &&
               uint32_t(currentFrame-frame)<=frames && now>=at && now-at<=ms;
    }
};
struct alignas(8) Slot {volatile LONG lock=0;volatile LONG64 readUntil=0;Image image{};};
struct Exchange {volatile LONG requestSeq=0;Request request{};alignas(8) uint64_t requestedAt=0;Slot slots[slotCount]{};};
inline void name(wchar_t (&value)[96],DWORD game,DWORD host,unsigned generation,int slot){
    if(slot==-2)swprintf(value,96,L"Local\\GoTVR_%lu_spectator_v3",game);
    else if(slot==-1)swprintf(value,96,L"Local\\GoTVR_%lu_spectator_%lu_ready",game,host);
    else swprintf(value,96,L"Local\\GoTVR_%lu_spectator_%lu_%u_%d",game,host,generation,slot);
}
class Connection{
    HANDLE mapping=nullptr;uint64_t retryAt=0;
public:
    Exchange* view=nullptr;
    bool open(DWORD pid,bool create){
        if(view)return true;
        const uint64_t now=GetTickCount64();if(now<retryAt)return false;retryAt=now+500;
        wchar_t path[96];name(path,pid,0,0,-2);
        mapping=create?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Exchange),path):OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,path);
        if(mapping){view=(Exchange*)MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Exchange));if(!view){CloseHandle(mapping);mapping=nullptr;}}
        return view!=nullptr;
    }
    void close(){if(view)UnmapViewOfFile(view);if(mapping)CloseHandle(mapping);view=nullptr;mapping=nullptr;}
};
inline void request(Exchange* view,const Request& r){
    if(!view)return;
    InterlockedIncrement(&view->requestSeq);MemoryBarrier();view->request=r;view->requestedAt=GetTickCount64();MemoryBarrier();InterlockedIncrement(&view->requestSeq);
}
inline bool readRequest(Exchange* view,Request& out,LONG* observed=nullptr,bool* expired=nullptr){
    if(expired)*expired=false;
    if(!view)return false;LONG seq=view->requestSeq;if(seq&1)return false;MemoryBarrier();out=view->request;const uint64_t at=view->requestedAt;MemoryBarrier();
    if(observed)*observed=seq;
    if(view->requestSeq!=seq || out.w<16 || out.h<16 || out.w>maxWidth || out.h>maxHeight)return false;
    const uint64_t now=GetTickCount64();
    if(expired)*expired=now>=at && now-at>180;
    return now-at<=180;
}
template<class Resource> inline bool namedObject(ID3D12Device* dev,const wchar_t* path,Resource** result){
    HANDLE shared=nullptr;if(FAILED(dev->OpenSharedHandleByName(path,GENERIC_ALL,&shared)))return false;
    HRESULT hr=dev->OpenSharedHandle(shared,IID_PPV_ARGS(result));CloseHandle(shared);return SUCCEEDED(hr);
}
inline bool eligible(const Image& image,uint32_t epoch,uint32_t origin,uint32_t frame,uint64_t cut,uint64_t now,bool cappedNative=false){
    // Frame distance is signed on purpose, including wraparound. Menus never consume a spatial packet.
    const int age=int(frame-image.frame);
    // Same-frame stereo spends two raw IDs per pair. A 30 Hz consumer at
    // 144+ Hz can cross 12 IDs before its next composition has signaled.
    const int maxAge=cappedNative && now>=image.at && now-image.at<=50 ? 24 : 12;
    return image.owner&&image.generation&&image.ready&&image.epoch==epoch&&image.origin==origin&&
        (!cut||!image.cut||cut==image.cut)&&age>=-1&&age<=maxAge&&now>=image.at&&now-image.at<=160;
}
}

