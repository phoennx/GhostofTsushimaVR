// Standalone Windows test. Build with clang++ -std=c++17 -O2 -static.
#include "../mod/src/afw_hud.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

namespace {
using namespace afw_hud;
using u32=uint32_t;
using u64=uint64_t;
constexpr bool textures[GV_UITEX]={true,true,true};
constexpr u32 epoch=7,origin=13;
struct Pipeline {
    GvShared s{};
    Readers reads{};
    std::atomic<u64> pixel[GV_UITEX+1]{};
    u32 next=0;
    Pipeline(){s.uiGen=1;}
    int start(u32 frame,bool reference=true,bool privateRT=true){
        const int k=begin(s,true,reference,frame,next,privateRT);
        if(k>=0 && k<discardIndex(privateRT))next=k+1;
        return k;
    }
    bool publish(int k,u32 frame,u64 fence,u32 flags=GV_UI_WORLD) {
        Publication claim;
        if(!claim.claim(s,k,frame,1))return false;
        auto& ws=s.wui[k];gvWriteBegin(&ws.seq);
        ws.frame=frame;ws.n=0;
        s.wuiSpace[k].frame=frame;s.wuiSpace[k].epoch=epoch;
        s.wuiLocalOrigin[k]=origin;gvWriteEnd(&ws.seq);
        auto& slot=s.ui[k];gvWriteBegin(&slot.seq);
        slot.gen=1;slot.tex=k;slot.frame=frame;slot.fence=fence;slot.flags=flags;
        gvWriteEnd(&slot.seq);
        claim.ready();
        return true;
    }
    int write(u32 frame,bool reference,u64 fence,bool privateRT=true,u32 flags=GV_UI_WORLD){
        const int k=start(frame,reference,privateRT);
        if(k<0)return k;
        pixel[k]=fence*2+!reference;
        if(k!=discardIndex(privateRT)){
            assert(reference);
            assert(publish(k,frame,fence,flags));
        }
        return k;
    }
    Sample select(u32 frame,u64 fence,u64 done=UINT64_MAX-1) {
        return reads.select(s,textures,1,done,epoch,origin,frame,fence);
    }
    void verify(const Sample& sample)const {
        assert(sample.fence && sample.tex<GV_UITEX);
        assert(s.ui[sample.tex].uiAccess==token(1,Reading));
        assert(pixel[sample.tex].load()==2*sample.fence);
        assert(s.ui[sample.tex].frame==sample.frame && s.wui[sample.tex].frame==sample.frame);
    }
};
void ownership(){
    Pipeline p;
    const int k=p.write(100,true,100);
    Sample a=p.select(100,100);p.verify(a);p.reads.submitted(a,20);
    assert(p.write(101,false,101)==scratch);
    p.write(102,true,102);assert(p.write(103,false,103)==scratch);
    p.verify(a);assert(p.select(100,101).fence==100);
    assert(!p.select(99,103).fence && !p.select(100,100,99).fence);
    assert(p.select(103,103,101).fence==100); // later CPU publication still pending on GPU
    Sample b=p.select(103,103);p.verify(b);p.reads.submitted(b,21);
    p.write(104,true,104);Sample c=p.select(104,104);p.verify(c);p.reads.submitted(c,22);
    // All slots are in GPU use. No spill into scratch's shared fallback.
    assert(p.write(106,true,106)==scratch && p.write(107,false,107)==scratch);
    assert(p.write(108,true,108,false)==-1 && p.write(109,false,109,false)==-1);
    for(int i=0;i<3;i++)assert(begin(p.s,false,true,110,i,true)==-1); // AFW -> AER
    p.reads.retire(p.s,UINT64_MAX);p.reads.retire(p.s,0);p.reads.retire(p.s,19);
    p.verify(a);p.verify(b);p.verify(c);
    p.reads.retire(p.s,20);assert(p.s.ui[k].uiAccess==token(1,Sampled));
    assert(begin(p.s,false,true,111,1,true)==k);
    assert(!p.s.ui[k].uiAccess && !p.s.ui[k].fence);
    p.verify(b);p.verify(c);
    p.s.uiGen=2;assert(begin(p.s,true,true,112,c.tex,true)==int(c.tex));
    p.reads.retire(p.s,22);
    assert(p.s.ui[c.tex].uiAccess==token(2,Recording));
    assert(!p.reads.pending());
    for(u32 gen:{0u,0x20000000u,UINT32_MAX}){
        p.s.uiGen=gen;assert(begin(p.s,true,true,120,0,true)==-1);
    }
    // A delayed Present cannot commit a stale publication over a new write.
    Pipeline q;int old=q.start(1);q.next=old;assert(q.start(2)==old);
    assert(!q.publish(old,1,1));
    {
        Publication w;assert(w.claim(q.s,old,2,1));
        assert(q.s.ui[old].uiAccess==token(1,Editing));
        assert(begin(q.s,true,true,3,old,true)!=old);
    }
    assert(q.publish(old,2,2));
    Sample previous;assert(read(q.s.ui[old],previous,1,old,2));
    q.next=old;assert(q.write(4,true,4)==old);
    assert(!q.reads.take(q.s,previous,1,epoch,origin));
    assert(q.s.ui[old].uiAccess==token(1,Ready));
    // A borrowed read reused by a later submit lives until that later fence.
    auto newest=q.select(4,4);q.reads.submitted(newest,9);
    auto again=q.select(5,5);q.reads.submitted(again,12);
    q.reads.retire(q.s,11);q.verify(again);q.reads.retire(q.s,12);assert(!q.reads.pending());
    puts("PASS AFW HUD ownership under delayed publication, saturation, delayed GPU reads and mode/generation changes");
}
void eligibility(){
    Pipeline p;
    const int k=p.write(0xfffffffeu,true,999);
    assert(p.select(1,1000).fence==999);p.reads.retire(p.s,0);
    assert(!p.select(2,1001).fence && !p.select(0xfffffffdu,999).fence);
    assert(!p.select(0,998).fence && !p.select(0,999,UINT64_MAX).fence);
    auto& ws=p.s.wui[k];auto& space=p.s.wuiSpace[k];
    for(u32 *field:{&ws.frame,&space.frame,&space.epoch,&p.s.wuiLocalOrigin[k],
                   &p.s.ui[k].gen,&p.s.ui[k].tex}){
        ++*field;assert(!p.select(0,999).fence);--*field;
        assert(!p.reads.pending());
    }
    ws.n=GV_WUI_N+1;assert(!p.select(0,999).fence);ws.n=0;
    for(auto seq:{&ws.seq,&p.s.ui[k].seq}){
        ++*seq;assert(!p.select(0,999).fence);++*seq;
    }
    const bool missing[GV_UITEX]={};
    assert(!p.reads.select(p.s,missing,1,999,epoch,origin,0,999).fence);
    // A fresh explicit hidden record takes precedence over visible history.
    p.write(0,true,1000,true,0);
    auto hidden=p.select(1,1001);assert(hidden.fence==1000 && !hidden.flags);
    p.reads.retire(p.s,0);
    assert(!p.select(1,1001,999).fence); // no resurrection of pre-fade pixels
    // Rerouting an unpublished eye when out of private memory cancels the old tag.
    Pipeline q;q.next=2;assert(q.write(4,true,8)==2);
    assert(q.write(5,false,9,false)==2 && !q.s.ui[2].fence && !q.select(5,9).fence);
    struct Image {bool valid=true; u32 epoch=7,localOrigin=13,flags=0;u64 fence=40;} pair[2];
    pair[1].fence=41;
    for(u32 f:{0u,u32(GV_SLOT_THEATER),u32(GV_SLOT_FLAT)}){
        pair[1].flags=f;
        assert(source(pair,-1,7,13)==(f?-1:1));
        assert(source(pair,0,7,13)==0);
        assert(source(pair,1,8,13)==-1 && source(pair,1,7,14)==-1);
    }
    puts("PASS AFW HUD visibility, unsigned rollover, future rejection, seqlocks, epoch, LOCAL origin and flat transitions");
}
void frameWait(){
    struct Fence {
        u64 value=0;unsigned calls=0;
        u64 GetCompletedValue(){++calls;return value;}
    };
    for(bool recheck:{false,true}){
        Pipeline p;Fence fence;
        p.s.afwOn=1;
        p.write(204,true,204);
        auto a=p.select(204,204);p.verify(a);p.reads.submitted(a,65);
        p.reads.afterWait(p.s,&fence);assert(!fence.calls);
        p.write(206,true,206);
        auto b=p.select(206,206);p.verify(b);p.reads.submitted(b,66);
        p.write(208,true,208);
        // These failure and transition paths must not release an in-use image.
        p.s.afwOn=0;fence.value=66;p.reads.afterWait(p.s,&fence);assert(!fence.calls);
        p.s.afwOn=1;p.s.uiGen=2;p.reads.afterWait(p.s,&fence);assert(!fence.calls);
        p.s.uiGen=1;p.reads.afterWait(p.s,static_cast<Fence*>(nullptr));
        for(u64 v:{u64(64),u64(UINT64_MAX)}){
            fence.value=v;p.reads.afterWait(p.s,&fence);p.verify(a);p.verify(b);
        }
        assert(fence.calls==2);
        // While xrWaitFrame blocks, only the older HUD read completes.
        fence.value=65;
        if(recheck)p.reads.afterWait(p.s,&fence);
        assert(fence.calls==2u+unsigned(recheck));
        const int k=p.write(210,true,210);
        assert(recheck ? k==int(a.tex) : k==scratch);
        p.verify(b);
        assert(p.write(212,true,212)==scratch);
        p.verify(b);p.reads.retire(p.s,66);
        auto scene=p.select(212,212);
        if(recheck){
            p.verify(scene);assert(scene.frame==210);
            assert(!p.select(214,214).fence); // never extend the age limit
        }else assert(!scene.fence);
    }
    puts("PASS AFW post-wait HUD fence recheck, no wait, future rejection and stale expiry");
}
void cadences(){
    using Clock=std::chrono::steady_clock;
    const auto t0=Clock::now();
    u64 total=0,withheld=0,repeats=0,overload=0,unavailable=0;
    for(int lag:{0,1,2})
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})
    for(int rate:{45,60,72,80,90,120,144,240})
    for(int mode:{0,1,2})for(int ahead=0;ahead<=4;++ahead){
        Pipeline p;
        const bool fixed=mode==2;
        if(fixed)p.s.afwDebug=16;
        int produced=99;
        u64 seen=0;
        for(int i=0;i<hz*3;i++){
            p.reads.retire(p.s,i+1);
            const int scene=102+(i*rate)/hz;
            while(produced<scene+ahead){
                const int f=++produced;
                p.write(f,fixed || (f&1)==mode,f);
            }
            const auto tag=scene-(scene&1);
            const auto actual=afw_frame::actual(tag,afw_frame::metadata(true,scene&1,true));
            assert(actual==u32(scene));
            auto s=p.select(actual,scene,scene);
            const bool overdriven=rate>hz && lag;
            if(overdriven)++overload;
            else ++total;
            if(!s.fence){
                if(overdriven)++unavailable;
                else ++withheld;
                continue;
            }
            p.verify(s);
            assert((fixed || (s.frame&1)==u32(mode)) && s.fence>=seen && s.fence<=u64(scene));
            assert(u32(scene)-s.frame<=3);
            if(s.fence==seen){if(!overdriven)++repeats;}
            else p.reads.submitted(s,i+2+lag);
            seen=s.fence;
        }
    }
    assert(!withheld);
    const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t0).count();
    printf("PASS %llu display ticks, %llu immutable repeats, %llu missing, 11 refresh rates x 8 simulation rates x normal/swapped/fixed x leads 0..4, up to 3 queued reads\n",
        total,repeats,withheld);
    printf("PASS %llu overloaded ticks, %llu withheld without exposing future, earlier or busy pixels, %.0f ns per synthetic tick overall\n",
        overload,unavailable,double(ns)/(total+overload));
}
void legacyTransitions(){
    // The inherited ring still rotates once per render, even while a legacy
    // image is repeated. AFW can never take a slot still in use by that host.
    using Clock=std::chrono::steady_clock;
    constexpr int N=240000;
    Pipeline p;auto& u=p.s.ui[0];
    auto t=Clock::now();
    for(int i=0;i<N;++i){
        const u32 f=i+1,k=i%GV_UITEX;
        assert(begin(p.s,false,true,f,k,true)==int(k));
        Publication normal;assert(normal.legacy(p.s,k));
        auto& slot=p.s.ui[k];gvWriteBegin(&slot.seq);
        slot.gen=1;slot.tex=k;slot.fence=f;slot.frame=f;slot.flags=GV_UI_WORLD;
        gvWriteEnd(&slot.seq);normal.ready();
        assert(p.reads.holdLegacy(p.s,1,k,f,f));p.reads.legacySubmitted(k,f);
        assert(slot.uiAccess==token(1,LegacyRead));
        if(f>2)p.reads.retire(p.s,f-2);
    }
    p.reads.retire(p.s,N);assert(!p.reads.pending());
    const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count();
    printf("PASS %d original rotation, publication and GPU marker lifetimes in %.0f ns/iteration including checks\n",N,double(ns)/N);
    for(int restart=0;restart<1024;++restart){
        Readers next;
        assert(p.reads.holdLegacy(p.s,1,0,u.frame,u.fence));
        p.reads.legacySubmitted(0,100);
        assert(p.reads.holdLegacy(p.s,1,0,u.frame,u.fence));p.reads.legacySubmitted(0,101);
        p.reads.retire(p.s,100);p.reads.retire(p.s,UINT64_MAX);
        assert(!next.holdLegacy(p.s,1,0,u.frame,u.fence));
        assert(u.uiAccess==token(1,LegacyRead) && begin(p.s,true,true,950000,0,true)!=0);
        {
            Publication w;assert(w.legacy(p.s,0));assert(u.uiAccess==token(1,LegacyPinnedEdit));
            p.reads.retire(p.s,101);
            assert(!p.reads.pending() && u.uiAccess==token(1,LegacyEdit));
            assert(begin(p.s,true,true,950001,0,true)!=0);
            if(restart&1)w.ready();
        }
        assert(u.uiAccess==0 && next.holdLegacy(p.s,1,0,u.frame,u.fence));
        next.retire(p.s,0);assert(!next.pending());
    }
    assert(p.reads.holdLegacy(p.s,1,0,u.frame,u.fence));
    p.reads.legacySubmitted(0,102);
    p.s.uiGen=2;
    assert(begin(p.s,true,true,950002,0,true)==0);
    p.reads.retire(p.s,102);assert(!p.reads.pending() && u.uiAccess==token(2,Recording));
    Publication stale;assert(!stale.legacy(p.s,0));
    puts("PASS 1024 in-edit completions, repeat/failed-signal protection, clean host restarts and stale generation retirement");
}
void legacyRace(){
    // Race the host's last queue poll with a legacy stamp update. A completed
    // pin must never reappear when the edit releases its own lock.
    Pipeline p;auto& u=p.s.ui[0];u.gen=1;u.frame=100;u.fence=200;
    std::atomic<int> request{0},finished{0};
    constexpr int N=60000;
    std::thread publisher([&]{
        for(int i=1;i<=N;++i){
            while(request.load(std::memory_order_acquire)<i)std::this_thread::yield();
            {
                Publication normal;assert(normal.legacy(p.s,0));
                if(!(i&63))std::this_thread::yield();
                if(i&1)normal.ready();
            }
            finished.store(i,std::memory_order_release);
        }
    });
    for(int i=1;i<=N;++i){
        assert(p.reads.holdLegacy(p.s,1,0,100,200));
        p.reads.legacySubmitted(0,i);
        request.store(i,std::memory_order_release);
        if(!(i&31))std::this_thread::yield();
        p.reads.retire(p.s,i);
        while(finished.load(std::memory_order_acquire)<i)std::this_thread::yield();
        assert(!p.reads.pending() && u.uiAccess==0);
    }
    publisher.join();
    printf("PASS %d legacy publication vs final GPU marker retire races, no stale ownership\n",N);
}
void concurrent(){
    Pipeline p;
    // A scheduling skew must not turn this into an empty race. Hold the
    // first image across at least 62 draws even on a single-core runner.
    p.write(2,true,2);
    auto first=p.select(2,2);p.verify(first);p.reads.submitted(first,1);
    std::atomic<u32> latest{2};
    std::thread producer([&]{
        for(u32 i=3;i<=160000;++i){
            p.write(i,(i&1)==0,i);
            latest=i;
            if((i&255)==0)std::this_thread::yield();
        }
    });
    while(latest.load()<64)std::this_thread::yield();
    p.verify(first);p.reads.retire(p.s,1);
    u64 submissions=1;
    for(;;) {
        const u32 f=latest.load();
        if(f==160000)break;
        auto s=p.select(f,f,f);
        if(!s.fence)continue;
        p.verify(s);p.reads.submitted(s,++submissions);
        if((submissions&15)==0)std::this_thread::yield();
        p.reads.retire(p.s,submissions-1);p.verify(s);p.reads.retire(p.s,submissions);
    }
    producer.join();assert(submissions>0);
    printf("PASS 159999 racing game draws and %llu integrity-checked GPU lease simulations\n",submissions);
}
}
int main(){ownership();eligibility();frameWait();cadences();legacyTransitions();legacyRace();concurrent();}
