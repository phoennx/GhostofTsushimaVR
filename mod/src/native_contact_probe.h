#pragma once
#include "game_layout.h"
#include "segment_query.h"
#include "contact_terrain_snapshot.h"
#include "contact_shape_snapshot.h"
#include "contact_capture.h"

// Bounded observation of the game's existing segment queries. Mode 1 is passive;
// mode 2 repeats into private buffers; mode 3 also enumerates an expanded AABB.
// Never changes original results, writes collider state, or constrains VR poses.
// Only diagnostic profiles include this file. Request with contact-probe.txt.
namespace native_contact_probe {
using Fn=int (*)(u8 *,unsigned,unsigned,const float *,const void *,u8 **,unsigned,u8 *);
static Fn original=nullptr;
static constexpr unsigned N=24, R=8, H=4;
struct Hit {
    float p[4]{},n[4]{},t=0,exitP[4]{},exitN[4]{},exitT=0;
    u64 collider=0,shape=0,owner=0,ownerVt=0;
    u32 shapeFlags=0,shapeType=0;
};
struct Ray { float ends[8]{};unsigned hits=0;Hit hit[H]; };
struct Record {
    u64 time=0,caller=0,filter=0;DWORD tid=0;unsigned flags=0,count=0,capacity=0;
    int result=0;Ray rays[R];
    int replay=-1,reject=-1,adapter=-1;unsigned replayMismatch=0,rejectHeads=0,adapterMismatch=0;
    int enumeration=-1;unsigned candidates=0,missing=0,types[16]{};
};
static Record records[N];
static std::atomic<unsigned> taken{0},ready[N];
static std::atomic<u64> deadline{0},sampleAt{0};
static SRWLOCK reserveLock=SRWLOCK_INIT;
static bool pending=false;
static std::atomic<int> mode{0};
// Mode 5 validates owned scene acquisition. At most four bounded copies; mesh
// preparation/comparison happens on the diagnostic worker, never the game query.
static std::shared_ptr<contact_capture::Batch> batches[N];
static u64 copyMicros[N]{};
using TerrainFn=void *(*)(u8 *,u32,float *,float *,float *,u32,void *,void *,void *);
static TerrainFn terrainOriginal=nullptr;
struct TerrainRecord {u32 id=0,flags=0;int status=-1;float difference=0;int lod=0,tile=-1;u64 caller=0;};
static TerrainRecord terrainRecords[N];
static std::atomic<unsigned> terrainTaken{0},terrainReady[N];
static bool copyMemory(void *,uintptr_t p,void *out,size_t size){
    if(!readable((const void*)p,size))return false;memcpy(out,(const void*)p,size);return true;
}
static void *terrainHook(u8 *manager,u32 id,float *a,float *b,float *c,u32 flags,void *grid,void *half,void *tile){
    const auto result=terrainOriginal(manager,id,a,b,c,flags,grid,half,tile);
    int slot=-1;
    if(mode.load()==4&&deadline.load()&&GetTickCount64()<deadline.load()){
        AcquireSRWLockExclusive(&reserveLock);
        if(deadline.load()&&GetTickCount64()<deadline.load()){
            const auto i=terrainTaken.fetch_add(1);if(i<N)slot=int(i);
        }
        ReleaseSRWLockExclusive(&reserveLock);
    }
    if(slot>=0){
        auto &rec=terrainRecords[slot];rec={};rec.id=id;rec.flags=flags;rec.caller=(u64)__builtin_return_address(0)-(u64)g_base;
        contact_terrain_snapshot::Triangle triangle;
        const contact_terrain_snapshot::Layout layout{(uintptr_t)g_base+GV_RVA(0x339c040),(uintptr_t)g_base+GV_RVA(0x339c038),(uintptr_t)g_base+GV_RVA(0x112a468)};
        rec.status=int(contact_terrain_snapshot::load(copyMemory,nullptr,(uintptr_t)manager,layout,id,flags,triangle));
        rec.lod=triangle.lod;rec.tile=triangle.tile;
        if(rec.status==0){const float *native[]={a,b,c};
            for(unsigned i=0;i<3;++i)for(unsigned k=0;k<3;++k)
                rec.difference=fmaxf(rec.difference,fabsf(native[i][k]-(&triangle.vertex[i].x)[k]));
        }
        terrainReady[slot].store(1,std::memory_order_release);
    }
    return result;
}
static bool rejectAll(void *,const void *) { return false; }
static bool diagnosticKind(void *,uintptr_t,contact_constraints::Kind &kind){
    // Geometric control only. This MUST NOT become gameplay classification:
    // living/self ownership still needs its native actor mapping verified.
    kind=contact_constraints::Kind::Other;return true;
}
static bool inStorage(const u8 *p,const u8 *base,unsigned capacity) {
    const uintptr_t a=(uintptr_t)p,b=(uintptr_t)base;
    return p && base && capacity && capacity<=65536 && a>=b &&
        a-b<=(size_t)(capacity-1)*128 && (a-b)%128==0;
}
static int hook(u8 *manager,unsigned flags,unsigned count,const float *rays,
                const void *filter,u8 **heads,unsigned capacity,u8 *storage) {
    const u64 until=deadline.load(std::memory_order_relaxed),now=until?GetTickCount64():0;
    int slot=-1;
    const bool ownedCandidate=mode.load()!=5 ||
        (contact_native::caller()-(uintptr_t)g_base==GV_RVA(0x66b0ae) && flags==0 && count==4 && capacity==256 &&
         filter && readable(filter,16) && *(const uintptr_t*)filter==(uintptr_t)g_base+GV_RVA(0x66e430));
    if (until && now<until && count>0 && count<=R && capacity>0 && capacity<=65536 &&
        ownedCandidate && readable(rays,(size_t)count*32) && readable(heads,(size_t)count*8)) {
        AcquireSRWLockExclusive(&reserveLock);
        const u64 previous=sampleAt.load(std::memory_order_relaxed);
        if (deadline.load()==until && GetTickCount64()<until && now>=previous+(mode.load()==5?250:40) &&
            taken.load()<(mode.load()==5?4u:N)) {
            sampleAt=now;
            const unsigned i=taken.fetch_add(1);
            if (i<N) slot=(int)i;
        }
        ReleaseSRWLockExclusive(&reserveLock);
    }
    if (slot>=0) {
        auto &rec=records[slot];rec={};rec.time=now;rec.tid=GetCurrentThreadId();
        const auto caller=contact_native::caller();
        rec.caller=caller-(uintptr_t)g_base;rec.flags=flags;rec.count=count;rec.capacity=capacity;
        if (filter && readable(filter,16)) rec.filter=*(const u64 *)filter-(u64)g_base;
        for (unsigned i=0;i<count;++i) memcpy(rec.rays[i].ends,rays+i*8,32);
    }
    const int result=original(manager,flags,count,rays,filter,heads,capacity,storage);
    if (slot>=0) {
        auto &rec=records[slot];rec.result=result;
        // Only the observed main-thread query and its pure mask filter.
        // Private aligned scratch; no async ownership and no replacement results.
        if(mode.load()>=2 && rec.caller==GV_RVA(0x66b0ae) && rec.filter==GV_RVA(0x66e430) &&
           flags==0 && capacity==256 && count==4 && result>=0 && result<=256) {
            alignas(16) static thread_local u8 privateStorage[256*128];
            alignas(16) u8 *privateHeads[R]{};
            rec.replay=original(manager,flags,count,rays,filter,privateHeads,256,privateStorage);
            if(rec.replay!=result)++rec.replayMismatch;
            for(unsigned i=0;i<count;++i) {
                const u8 *a=heads[i],*b=privateHeads[i];
                for(unsigned j=0;j<256;++j) {
                    if(!a&&!b)break;
                    if(!inStorage(a,storage,capacity)||!inStorage(b,privateStorage,256)) {++rec.replayMismatch;break;}
                    // Pointers in +78 necessarily differ between the two buffers.
                    if(memcmp(a,b,0x24)||memcmp(a+0x28,b+0x28,8)||
                       memcmp(a+0x40,b+0x40,0x24)||memcmp(a+0x68,b+0x68,8))++rec.replayMismatch;
                    a=*(const u8 *const *)(a+0x78);b=*(const u8 *const *)(b+0x78);
                    if(j==255)++rec.replayMismatch;
                }
            }
            struct Filter { decltype(&rejectAll) fn;void *data; } rejectFilter{rejectAll,nullptr};
            memset(privateHeads,0,sizeof privateHeads);
            rec.reject=original(manager,flags,count,rays,&rejectFilter,privateHeads,256,privateStorage);
            for(unsigned i=0;i<count;++i)if(privateHeads[i])++rec.rejectHeads;
            static thread_local segment_query::Scratch adapterScratch;
            segment_query::Ray input[R]{};segment_query::Hit output[R]{};
            for(unsigned i=0;i<count;++i) {
                memcpy(input[i].from,rays+i*8,12);memcpy(input[i].to,rays+i*8+4,12);
            }
            rec.adapter=(int)segment_query::closest((segment_query::Function)original,manager,input,count,
                *(const segment_query::Filter*)filter,adapterScratch,output);
            if(rec.adapter==0)for(unsigned i=0;i<count;++i) {
                const auto p=(const segment_query::NativeHit*)heads[i];const auto &h=output[i];
                if(h.touching!=(p!=nullptr))++rec.adapterMismatch;
                else if(p && (memcmp(p->point,h.point,12)||memcmp(p->normal,h.normal,12)||
                             p->fraction!=h.fraction||p->collider!=h.collider))++rec.adapterMismatch;
            }
            if(mode.load()==3||mode.load()==5){
                float minimum[3],maximum[3];memcpy(minimum,rays,12);memcpy(maximum,rays,12);
                for(unsigned i=0;i<count;++i)for(unsigned e=0;e<2;++e)for(unsigned a=0;a<3;++a){
                    const float x=rays[i*8+e*4+a];minimum[a]=fminf(minimum[a],x);maximum[a]=fmaxf(maximum[a],x);
                }
                // Five native units of margin: this is an AABB control, not an
                // assumed hand radius or a manufactured native volume result.
                for(unsigned a=0;a<3;++a){minimum[a]-=5;maximum[a]+=5;}
                if(mode.load()==5){
                    auto batch=std::make_shared<contact_capture::Batch>();
                    // 339BCC0 is a pointer SLOT (native 6315A0/62B1C4), not the
                    // manager object received by 62ADC0. Validate the slot again
                    // before accepting this callback-owned scene.
                    uintptr_t terrain=0;copyMemory(nullptr,(uintptr_t)g_base+GV_RVA(0x339bcc0),&terrain,sizeof terrain);
                    batch->source={copyMemory,nullptr,diagnosticKind,nullptr,terrain,
                        {(uintptr_t)g_base+GV_RVA(0x339c040),(uintptr_t)g_base+GV_RVA(0x339c038),(uintptr_t)g_base+GV_RVA(0x112a468)},8};
                    batch->units=g_nativeUnitsPerM;
                    batch->minimumNative={minimum[0],minimum[1],minimum[2]};batch->maximumNative={maximum[0],maximum[1],maximum[2]};
                    batch->originNative={rays[0],rays[1],rays[2]};
                    LARGE_INTEGER a,b,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);
                    batch->acquire((segment_query::Function)original,manager,adapterScratch);
                    uintptr_t terrainAfter=0;
                    if(!copyMemory(nullptr,(uintptr_t)g_base+GV_RVA(0x339bcc0),&terrainAfter,sizeof terrainAfter)||terrainAfter!=terrain){
                        batch->status=contact_capture::Status::Changed;batch->complete=false;
                    }
                    QueryPerformanceCounter(&b);copyMicros[slot]=(b.QuadPart-a.QuadPart)*1000000ull/f.QuadPart;
                    batches[slot]=std::move(batch);
                }
                segment_query::Candidates candidates;
                rec.enumeration=(int)segment_query::candidates((segment_query::Function)original,manager,minimum,maximum,adapterScratch,candidates);
                rec.candidates=candidates.count;
                if(rec.enumeration==0){
                    for(unsigned i=0;i<count;++i)if(const auto p=(const segment_query::NativeHit*)heads[i]){
                        bool found=false;for(unsigned j=0;j<candidates.count;++j)found|=candidates.collider[j]==p->collider;
                        if(!found)++rec.missing;
                    }
                    for(unsigned j=0;j<candidates.count;++j){
                        const auto c=(const u8*)candidates.collider[j];
                        if(!readable(c,8))continue;
                        const auto shape=*(const u8*const*)c;
                        if(shape&&readable(shape+0xa4,4))++rec.types[(*(const u32*)(shape+0xa4)>>28)&15];
                    }
                }
            }
        }
        for (unsigned i=0;i<count;++i) {
            auto &ray=rec.rays[i];const u8 *p=heads[i];
            for (unsigned j=0;j<H && inStorage(p,storage,capacity) && readable(p,128);++j) {
                auto &hit=ray.hit[ray.hits++];memcpy(hit.p,p,16);memcpy(hit.n,p+16,16);
                hit.t=*(const float *)(p+0x20);hit.collider=*(const u64 *)(p+0x28);
                memcpy(hit.exitP,p+0x40,16);memcpy(hit.exitN,p+0x50,16);hit.exitT=*(const float *)(p+0x60);
                const auto collider=(const u8 *)hit.collider;
                if (collider && readable(collider,0x18)) {
                    hit.shape=*(const u64 *)collider;
                    const auto shape=(const u8 *)hit.shape;
                    if (shape && readable(shape,0xa8)) { hit.shapeFlags=*(const u32 *)(shape+0x68);hit.shapeType=*(const u32 *)(shape+0xa4)>>28; }
                    const auto binding=*(const u8 *const *)(collider+0x10);
                    if (binding && readable(binding,0x18)) {
                        hit.owner=*(const u64 *)(binding+0x10);
                        if (hit.owner && readable((void *)hit.owner,8)) hit.ownerVt=*(const u64 *)hit.owner-(u64)g_base;
                    }
                }
                const u8 *next=*(const u8 *const *)(p+0x78);if(next==p)break;p=next;
            }
        }
        ready[slot].store(1,std::memory_order_release);
    }
    return result;
}
static void install() {
    if(!contact_native::install())return;
    original=contact_native::original;
    logf("CONTACT PROBE: observing shared native query hook; inactive until requested");
}
// The native terrain query can fire thousands of times per frame. It is
// unrelated to the collision solver. Only arm its diagnostic detour in
// response to a mode 4 request on the polling worker, never in a game hook.
static bool enableTerrain() {
    void *const target=g_base+GV_RVA(0x62adc0);
    if(!terrainOriginal) {
        static const u8 terrainSig[]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x4c,0x89,0x48,0x20,0x4c,0x89,0x40,0x18};
        if(memcmp(target,terrainSig,sizeof terrainSig))return false;
        const auto made=MH_CreateHook(target,(void*)terrainHook,(void**)&terrainOriginal);
        if(made!=MH_OK) {
            logf("CONTACT PROBE: terrain hook unavailable %s",MH_StatusToString(made));return false;
        }
    }
    const auto state=MH_EnableHook(target);
    logf("CONTACT PROBE: terrain diagnostic %s",MH_StatusToString(state));
    return state==MH_OK || state==MH_ERROR_ENABLED;
}
static void dump() {
    deadline=0;unsigned count=std::min(taken.load(),N),complete=0,hits=0;
    for(unsigned i=0;i<count;++i) {
        if(!ready[i].load(std::memory_order_acquire))continue;
        ++complete;const auto &r=records[i];
        logf("CONTACT QUERY %u time=%llu tid=%lu caller=%llx filter=%llx flags=%x rays=%u capacity=%u result=%d",i,
            (unsigned long long)r.time,r.tid,(unsigned long long)r.caller,(unsigned long long)r.filter,r.flags,r.count,r.capacity,r.result);
        if(r.replay>=0)logf("CONTACT CONTROL %u replay=%d mismatch=%u reject=%d rejectHeads=%u adapter=%d adapterMismatch=%u",i,r.replay,r.replayMismatch,r.reject,r.rejectHeads,r.adapter,r.adapterMismatch);
        if(r.enumeration>=0)logf("CONTACT BOUNDS %u status=%d candidates=%u missing_native_hits=%u shape_types_0_7=%u,%u,%u,%u,%u,%u,%u,%u",i,r.enumeration,r.candidates,r.missing,r.types[0],r.types[1],r.types[2],r.types[3],r.types[4],r.types[5],r.types[6],r.types[7]);
        if(const auto &batch=batches[i]){
            LARGE_INTEGER a,b,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);
            const auto scene=batch->prepare(1,r.time*1000000ull);QueryPerformanceCounter(&b);
            unsigned compared=0,mismatch=0,invalid=0,types[16]{};
            for(const auto &shape:batch->shapes)if(shape.type<16)++types[shape.type];
            if(scene){contact_scene::QueryContext context{scene.get(),1,r.time*1000000ull,true,false};
                for(unsigned j=0;j<r.count;++j){const auto &ray=r.rays[j];const auto units=batch->units;
                    contact_constraints::Sweep sweep{{ray.ends[0]/units,ray.ends[1]/units,ray.ends[2]/units},
                        {ray.ends[4]/units,ray.ends[5]/units,ray.ends[6]/units},.000001f,contact_constraints::Part::Hand};
                    contact_constraints::Hit hit;
                    if(!contact_scene::query(&context,&sweep,1,&hit)){++invalid;continue;}
                    ++compared;bool match=hit.touching==(ray.hits!=0);
                    if(match&&hit.touching)match=std::fabs(hit.fraction-ray.hit[0].t)<.002f;
                    if(!match)++mismatch;
                }
            }
            logf("CONTACT OWNED %u status=%d complete=%d seen=%u ignored=%u shapes=%zu bytes=%zu copy_us=%llu prepare_us=%llu types_0_3=%u,%u,%u,%u compared=%u mismatch=%u invalid=%u classification=diagnostic_only",i,
                int(batch->status),scene?1:0,batch->seenCount,batch->ignored,batch->shapes.size(),batch->bytes,(unsigned long long)copyMicros[i],
                (unsigned long long)((b.QuadPart-a.QuadPart)*1000000ull/f.QuadPart),types[0],types[1],types[2],types[3],compared,mismatch,invalid);
            batches[i].reset();
        }
        for(unsigned j=0;j<r.count;++j) {
            const auto &q=r.rays[j];const float *v=q.ends;
            logf("CONTACT RAY %u/%u a=%.6g,%.6g,%.6g,%.6g b=%.6g,%.6g,%.6g,%.6g captured=%u",i,j,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],q.hits);
            for(unsigned k=0;k<q.hits;++k) {
                ++hits;const auto &h=q.hit[k];
                logf("CONTACT HIT %u/%u/%u p=%.6g,%.6g,%.6g,%.6g n=%.6g,%.6g,%.6g,%.6g t=%.6g exit=%.6g,%.6g,%.6g et=%.6g collider=%llx shape=%llx flags=%x type=%u owner=%llx ovt=%llx",i,j,k,
                    h.p[0],h.p[1],h.p[2],h.p[3],h.n[0],h.n[1],h.n[2],h.n[3],h.t,h.exitP[0],h.exitP[1],h.exitP[2],h.exitT,
                    (unsigned long long)h.collider,(unsigned long long)h.shape,h.shapeFlags,h.shapeType,(unsigned long long)h.owner,(unsigned long long)h.ownerVt);
            }
        }
    }
    logf("CONTACT PROBE: complete %u/%u queries, %u recorded hits; mode=%d; native results and collision state unchanged",complete,count,hits,mode.load());
    for(unsigned i=0;i<std::min(terrainTaken.load(),N);++i)if(terrainReady[i].load(std::memory_order_acquire)){
        const auto &r=terrainRecords[i];logf("CONTACT TERRAIN %u id=%08x flags=%x caller=%llx status=%d maxDifference=%.9g lod=%d tile=%d",i,r.id,r.flags,(unsigned long long)r.caller,r.status,r.difference,r.lod,r.tile);
    }
    pending=false;logflush();
}
static void poll() {
    // Worker only. Wait for every in-flight record before reuse; never reset a
    // buffer being filled by a native physics worker.
    if(pending) {
        AcquireSRWLockExclusive(&reserveLock);
        const unsigned n=std::min(taken.load(),N);bool all=true;
        if(GetTickCount64()>=deadline.load() || n==(mode.load()==5?4u:N))deadline=0;
        for(unsigned i=0;i<n;++i)all=all&&ready[i].load(std::memory_order_acquire)!=0;
        for(unsigned i=0;i<std::min(terrainTaken.load(),N);++i)all=all&&terrainReady[i].load(std::memory_order_acquire)!=0;
        const bool done=deadline.load()==0 && all;
        ReleaseSRWLockExclusive(&reserveLock);
        if(done) {
            contact_native::observer=nullptr;
            // Keep the trampoline alive for outstanding workers. Only suspend
            // threads for a hook change after an explicit diagnostic request.
            if(mode.load()==4 && terrainOriginal) {
                const auto state=MH_DisableHook(g_base+GV_RVA(0x62adc0));
                if(state!=MH_OK)logf("CONTACT PROBE: terrain disable %s",MH_StatusToString(state));
            }
            dump();
        }
        return;
    }
    wchar_t path[MAX_PATH];swprintf(path,MAX_PATH,L"%ls\\contact-probe.txt",g_dir);
    FILE *f=_wfopen(path,L"r");if(!f)return;int request=0;fscanf(f,"%d",&request);fclose(f);_wremove(path);
    if((request<1 || request>5) || !original || (request==4&&!enableTerrain()))return;
    AcquireSRWLockExclusive(&reserveLock);
    for(auto &r:ready)r=0;taken=0;sampleAt=0;pending=true;mode=request;deadline=GetTickCount64()+4000;
    for(auto &r:terrainReady)r=0;terrainTaken=0;
    for(auto &batch:batches)batch.reset();for(auto &us:copyMicros)us=0;
    ReleaseSRWLockExclusive(&reserveLock);
    contact_native::observer=hook;
    logf("CONTACT PROBE: armed for at most %u queries / four seconds; mode %d (1 passive, 2 private controls, 3 candidates, 4 terrain comparison, 5 owned geometry)",request==5?4u:24u,request);
}
}
