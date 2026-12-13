#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <dxgi1_4.h>
#include "../mod/src/spectator_game.h"
using Microsoft::WRL::ComPtr;
static void check(bool ok,const char* test){if(!ok){std::fprintf(stderr,"FAIL %s\n",test);std::exit(1);}}
#define HR(op) do {auto code=(op);if(FAILED(code)){std::fprintf(stderr,"HRESULT 0x%08X at %d\n",(unsigned)code,__LINE__);return 1;}}while(0)
int main(int argc,char** argv){
    using namespace spectator;ComPtr<ID3D12Device> dev;HR(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
    for(int bits=0;bits!=4;++bits){
        Request q{};q.preferred=bits;
        check(q.eye()==(bits%2)&&q.single()==(bits>=2),"recording mode and eye are independent");
    }
    const Request req{160,90,DXGI_FORMAT_R8G8B8A8_UNORM,17,3,0};
    for(auto rate:{30u,60u,72u,80u,90u,100u,120u,144u,165u}){
        // A real QPC frequency need not divide evenly into the display rate.
        // Check each deadline, since 4/3/2 intervals at 90 Hz also total 30 fps.
        for(uint64_t hz:{10000000ull,3579545ull}){
            spectator_game::CompositionClock measured{};
            unsigned count=0;
            for(uint64_t i=0;i<rate*10;++i){
                const uint64_t tick=987654321ull+i*hz/rate;
                const bool expected=i==(count*rate+29)/30;
                const bool due=measured.issue(req,0,123,tick,hz);
                check(due==expected,"fractional QPC deadline follows display cadence");
                check(!measured.issue(req,0,123,tick,hz),"quantized replay cannot double demand");
                count+=due;
            }
            check(count==300,"quantized clock preserves 30 requests per second");
        }
        spectator_game::CompositionClock clock{};
        int updates=0;
        for(uint64_t i=0;i<rate*10;++i) {
            const auto tick=i*100000;
            updates+=clock.issue(req,0,123,tick,rate*100000);
            check(!clock.issue(req,0,123,tick,rate*100000),"replayed present keeps prior demand");
        }
        check(updates==300,"30 desktop requests per second without refresh aliasing");
        const uint64_t tick=rate*1000000;
        Request r=req;check(clock.issue(r,0,123,tick,rate*100000),"next second");
        auto change=[&](){check(clock.issue(r,0,123,tick,rate*100000),"fresh request after presentation change");};
        ++r.w;change();++r.h;change();++r.epoch;change();++r.origin;change();++r.format;change();
        r.preferred=1;change();r.bars={.1f,.9f,.2f,.8f};change();
        check(clock.issue(r,0,124,tick,rate*100000),"camera cut");
        check(clock.issue(r,1,124,tick,rate*100000),"menu transition");
        check(clock.issue(r,1,124,1,rate*100000),"reset clock");
        check(clock.issue(r,1,124,tick*5,rate*100000)&&!clock.issue(r,1,124,tick*5+1,rate*100000),"no catch-up burst");
    }
    {
        Exchange x{};Request snapshot{};LONG observed=0;
        request(&x,req);
        check(readRequest(&x,snapshot,&observed)&&observed==2&&snapshot.epoch==req.epoch,"capture stable consumer sequence");
        InterlockedIncrement(&x.requestSeq);
        check(!readRequest(&x,snapshot,&observed),"ignore partial mirror request");
        ++x.request.epoch;
        InterlockedIncrement(&x.requestSeq);
        check(readRequest(&x,snapshot,&observed)&&observed==4&&snapshot.epoch==req.epoch+1,"next request has its own sequence");
    }
    const Image previous{1,1,17,3,100,0,9,8,1000,{}};
    check(!eligible(previous,17,3,113,9,1028),"regular mirror retains 12-ID bound");
    check(eligible(previous,17,3,113,9,1028,true),"second native present reuses 28 ms image");
    check(!eligible(previous,17,3,113,9,1051,true)&&!eligible(previous,17,3,125,9,1028,true),"short cap extension expires");
    check(!eligible(previous,17,4,113,9,1028,true)&&!eligible(previous,17,3,113,10,1028,true),"never cross origin or cut");
    Image wrapped=previous;wrapped.frame=UINT32_MAX-5;
    check(eligible(wrapped,17,3,18,9,1050,true)&&!eligible(wrapped,17,3,19,9,1050,true),"24-ID cap across frame wrap");
    check(!eligible(wrapped,17,3,18,9,1051,true)&&!eligible(wrapped,17,3,18,9,1050,false),"cap extension expires after 50 ms and applies to capped native only");
    for(unsigned rate:{72u,80u,90u,120u,144u,165u}){
        spectator_game::CompositionClock clock{};
        bool issued[3]{};Image ready=previous;
        for(unsigned f=0;f<rate*10;f++){
            const uint64_t now=1000+uint64_t(f)*1000/rate;
            issued[f%3]=clock.issue(req,0,9,f,rate);
            if(f>=2 && issued[(f-2)%3]){ready.frame=100+2*(f-2);ready.at=now;}
            for(unsigned eye=0;eye<2;eye++)
                check(eligible(ready,17,3,100+2*f+eye,9,now,true),"no fallback between capped native updates");
        }
    }
    if(argc==2){
        const DWORD game=(DWORD)std::strtoul(argv[1],nullptr,10),host=GetCurrentProcessId();
        Connection producer;check(producer.open(game,false),"open second process desktop exchange");
        auto* slot=&producer.view->slots[1];Request got{};check(readRequest(producer.view,got)&&got.w==160,"initial fresh demand");
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=req.w;desc.Height=req.h;desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=(DXGI_FORMAT)req.format;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
        ComPtr<ID3D12Resource> image;HR(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_SHARED,&desc,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&image)));
        ComPtr<ID3D12Fence> f;HR(dev->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&f)));
        wchar_t nm[96];HANDLE namedRes=nullptr,namedFence=nullptr;name(nm,game,host,31,1);HR(dev->CreateSharedHandle(image.Get(),nullptr,GENERIC_ALL,nm,&namedRes));name(nm,game,host,0,-1);HR(dev->CreateSharedHandle(f.Get(),nullptr,GENERIC_ALL,nm,&namedFence));
        check(InterlockedCompareExchange(&slot->lock,1,0)==0,"producer owns free slot");
        slot->image={host,31,req.epoch,req.origin,55,0,123,6,GetTickCount64()};InterlockedExchange(&slot->lock,0);
        unsigned t=0;while(InterlockedCompareExchange64(&slot->readUntil,0,0)==0&&++t<4000)Sleep(1);
        check(t<4000&&slot->readUntil==1,"consumer skipped unsignaled eye");
        HR(f->Signal(6));t=0;while(InterlockedCompareExchange64(&slot->readUntil,0,0)<9&&++t<4000)Sleep(1);
        check(t<4000&&slot->readUntil==9&&slot->lock==0,"consumer return fence protected replacement");
        CloseHandle(namedFence);CloseHandle(namedRes);producer.close();return 0;
    }
    const DWORD me=GetCurrentProcessId();check(spectator_game::connection.open(me,true),"create desktop exchange");
    auto* map=spectator_game::connection.view;request(map,req);
    wchar_t path[1024],cmd[1200];GetModuleFileNameW(nullptr,path,1024);swprintf(cmd,1200,L"\"%ls\" %lu",path,me);
    STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};check(!!CreateProcessW(path,cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi),"launch offscreen test producer");CloseHandle(pi.hThread);
    auto* s=&map->slots[1];unsigned t=0;while(!s->image.owner&&++t<4000){request(map,req);Sleep(1);}check(t<4000,"producer issued metadata");
    spectator_game::Read early;spectator_game::choose(early,dev.Get(),req,56,0,123);check(!early.texture,"unsignaled fence");
    InterlockedExchange64(&s->readUntil,1);
    spectator_game::Read chosen;t=0;while(!chosen.texture&&++t<300){spectator_game::choose(chosen,dev.Get(),req,56,0,123);if(!chosen.texture)Sleep(1);}
    check(chosen.texture&&chosen.slot==s&&chosen.texture->GetDesc().Width==160,"open named color resource and fence across process boundary");
    check(InterlockedCompareExchange(&s->lock,1,0)==2,"producer may not overwrite a consumer read");
    chosen.submitting(7);chosen.complete(7);
    auto blocked=[&](Request r,unsigned frame,unsigned mode,uint64_t cut){spectator_game::Read absent;spectator_game::choose(absent,dev.Get(),r,frame,mode,cut);return !absent.texture;};
    auto other=req;other.origin++;check(blocked(other,56,0,123),"recenter invalidates image");
    other=req;other.epoch++;check(blocked(other,56,0,123),"new scene epoch invalidates");
    other=req;other.w=128;check(blocked(other,56,0,123),"window resize invalidates resource");
    check(blocked(req,80,0,123)&&blocked(req,56,1,123)&&blocked(req,56,0,124),"stale, theatre and new cut rejected");
    spectator_game::Read final;spectator_game::choose(final,dev.Get(),req,56,0,123);check(final.texture!=nullptr,"previously skipped resource still usable");final.submitting(9);final.complete(9);
    check(WaitForSingleObject(pi.hProcess,6000)==WAIT_OBJECT_0,"producer completed");DWORD exit=1;GetExitCodeProcess(pi.hProcess,&exit);CloseHandle(pi.hProcess);check(exit==0,"producer checks");
    auto huge=req;huge.w=7680;huge.h=4320;request(map,huge);Request ignored;check(!readRequest(map,ignored),"8K resource budget");
    request(map,req);map->requestedAt-=1000;check(!readRequest(map,ignored),"stale consumer stops producer");
    std::puts("PASS named spectator transport: two D3D12 processes, incomplete GPU skip, resource lease/fence, 8K budget, absent consumer, recenter/cut/epoch/menu/resize, retained valid frame");
}

