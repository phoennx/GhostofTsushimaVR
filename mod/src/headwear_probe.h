#pragma once
#include "game_layout.h"
// Diagnostic profiles only. One bounded, read-only snapshot of owned Jin draw
// records; no head visibility, palette, rendering or gameplay changes.
namespace headwear_probe {
static constexpr unsigned N=96,B=32,Bytes=512;
struct Block { u64 address;u32 parent,offset,size,depth;u8 data[Bytes]; };
// HWP3 preserves the original record/block prefix and appends capture identity.
// phase is the observed native-pair phase (0/1), or -1 outside that path; it
// must not be interpreted as proof of eye ownership for arbitrary worker views.
struct Record { u64 key,object,binding;u32 pass,frame,blocks,pad;Block block[B];
    u64 context=0,view=0;u32 nativeFrame=0;int phase=-1; };
static u32 sourceFrame(){return *(volatile u32*)(g_base+RVA_FRAMECTR);}
static Record records[N];
static SRWLOCK lock=SRWLOCK_INIT;
static std::atomic<u64> until{0};
static unsigned count=0;static u32 frame=0;static bool pending=false;
using Upload=uintptr_t (*)(const void*,unsigned,void*,unsigned);
static Upload originalUpload=nullptr;
static std::atomic<u64> paletteUntil{0};static std::atomic<int> paletteReady{0};
static std::atomic<u64> ownedBinding{0};
using Descriptor=int (*)(void*);
static Descriptor originalDescriptor=nullptr;
struct DescriptorRecord {u64 caller=0,binding=0,palette=0,handle=0;u32 frame=0,previous=0;
    int descriptor=-1;u32 nativeFrame=0;int phase=-1;};
static DescriptorRecord descriptors[64];
static std::atomic<u64> descriptorUntil{0};
static unsigned descriptorCount=0;static bool descriptorPending=false;
static void descriptor(void *handle,int result,uintptr_t caller){
    const auto stop=descriptorUntil.load(std::memory_order_relaxed);
    if(stop&&GetTickCount64()<stop&&TryAcquireSRWLockExclusive(&lock)){
        const auto binding=(const u8*)ownedBinding.load();const auto hero=fp::heroPtr();
        if(descriptorUntil.load()==stop&&descriptorCount<64&&hero&&binding&&readable(binding,0x70)&&
           *(const u8*const*)(binding+0x68)==hero&&
           (*(const u8*const*)(binding+0x20)==hero+0x500||*(const u8*const*)(binding+0x20)==hero+0x518)){
            for(unsigned previous=0;previous<2;++previous){
                const auto palette=*(const u8*const*)(binding+8+previous*8);
                if(palette&&readable(palette,16)&&*(const void*const*)(palette+8)==handle){
                    const u32 currentFrame=frameCtr(),nativeFrame=sourceFrame();
                    const int phase=g_zPhase.load(std::memory_order_relaxed);
                    bool seen=false;for(unsigned i=0;i<descriptorCount;++i){const auto &d=descriptors[i];
                        if(d.caller==caller&&d.previous==previous&&d.frame==currentFrame&&d.nativeFrame==nativeFrame&&
                           d.phase==phase&&d.binding==(u64)binding&&d.palette==(u64)palette&&d.handle==(u64)handle)seen=true;}
                    if(!seen)descriptors[descriptorCount++]={caller,(u64)binding,(u64)palette,(u64)handle,currentFrame,previous,result,nativeFrame,phase};
                    break;
                }
            }
        }
        ReleaseSRWLockExclusive(&lock);
    }
}
struct Palette {
    u32 magic=0x48575032,joints=0,frame=0,pad=0;
    u64 node=0,source=0;float world[16]{},origin[4]{};
    float pose[1024*16]{},inverseBind[1024*12]{},output[1024*12]{};
};
static Palette palette;
static uintptr_t upload(const void *src,unsigned bytes,void *dest,unsigned flags) {
    const auto stop=paletteUntil.load();
    if(stop && GetTickCount64()<stop &&
       !paletteReady.load() && TryAcquireSRWLockExclusive(&lock)) {
        const u8 *hero=fp::heroPtr();
        const auto b=(const u8*)ownedBinding.load();
        if(paletteUntil.load()==stop && !paletteReady.load() && hero&&readable(hero,0x538)&&
           b&&readable(b,0x70)&&*(const u8*const*)(b+0x68)==hero &&
           (*(const u8*const*)(b+0x20)==hero+0x500||*(const u8*const*)(b+0x20)==hero+0x518))do {
            const auto pb=*(const u8*const*)(b+8);if(!pb||!readable(pb,0x50)||*(const void*const*)pb!=src)continue;
            const int joints=*(const int*)(hero+0x280)-1,current=*(const signed char*)(hero+0x2da);
            if(joints<=0||joints>1024||bytes!=(unsigned)joints*48||current<0||current>1)break;
            const auto p=*(const float*const*)(hero+0x508+current*24);
            const auto instance=*(const u8*const*)(hero+0x2f8);
            const auto templ=instance&&readable(instance+0x660,8)?*(const u8*const*)(instance+0x660):nullptr;
            const auto inv=templ&&readable(templ+0xa8,8)?*(const float*const*)(templ+0xa8):nullptr;
            const auto cam=*(const u8*const*)(g_base+GV_RVA(0x1edbcc0));
            if(!p||!inv||!cam||!readable(p,joints*64)||!readable(inv,bytes)||!readable(src,bytes)||!readable(cam+0x550,16))break;
            palette={};palette.joints=joints;palette.frame=frameCtr();palette.node=(u64)hero;palette.source=(u64)src;
            palette.pad=(u32)((u8*)__builtin_return_address(0)-g_base);
            if(palette.pad==GV_RVA(0x59f20f)) {
                // Active serial job: translation is node+540 + node+560 minus
                // camera origin, not necessarily node+180 while moving. The job
                // publishes the EXACT matrix it used in paletteStruct+10..40.
                memcpy(palette.world,pb+0x10,64); // already camera-relative
            } else {
                memcpy(palette.world,hero+0x150,64);memcpy(palette.origin,cam+0x550,16);
            }
            memcpy(palette.pose,p,joints*64);memcpy(palette.inverseBind,inv,bytes);memcpy(palette.output,src,bytes);
            paletteReady.store(1,std::memory_order_release);paletteUntil=0;break;
        }while(false);
        ReleaseSRWLockExclusive(&lock);
    }
    return originalUpload(src,bytes,dest,flags);
}
static void install() {
    static const u8 sig[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18};
    if(memcmp(g_base+GV_RVA(0x5065c0),sig,sizeof sig))return;
    const auto status=MH_CreateHook(g_base+GV_RVA(0x5065c0),(void*)upload,(void**)&originalUpload);
    logf("HEADWEAR PROBE: passive palette-upload hook %s; inactive until requested",MH_StatusToString(status));
    if(headwear::originalDescriptor){
        originalDescriptor=headwear::originalDescriptor;
        logf("HEADWEAR PROBE: passive palette-descriptor observer available; inactive until requested");
    }
}
static bool pointer(u64 p) {return p>0x10000 && p<0x7fffffff0000ull && !(p&7) &&
    !(p>=(u64)g_base && p<(u64)g_base+0x4000000);}
static unsigned add(Record &r,u64 p,unsigned parent,unsigned offset,unsigned bytes,unsigned depth) {
    if(!pointer(p)||!readable((const void*)p,bytes))return ~0u;
    for(unsigned i=0;i<r.blocks;++i)if(r.block[i].address==p)return i;
    if(r.blocks==B)return ~0u;
    const unsigned index=r.blocks++;auto &b=r.block[index];b={};b.address=p;b.parent=parent;b.offset=offset;b.size=bytes;b.depth=depth;
    memcpy(b.data,(const void*)p,bytes);return index;
}
static void collect(u8 **range,void **renderer) {
    const u64 stop=until.load(std::memory_order_relaxed);if(!stop || GetTickCount64()>=stop || !range)return;
    const u8 *ctx=range[0],*view=range[1];
    if(!ctx||!view||!readable(ctx+0x2a50,4)||!readable(view+0x13b0,16))return;
    const int pass=*(const int*)(ctx+0x2a50);if(pass<0||pass>=45)return;
    const int b=*(const int*)((u8*)range+0x18),e=*(const int*)((u8*)range+0x1c);
    if(b<0||e<=b||e-b>4096)return;
    const auto keys=*(const u64*const*)(view+0x13b8);const auto recs=*(const u8*const*)(view+0x13b0);
    const auto hero=fp::heroPtr();if(!hero||!keys||!recs||!readable(keys+b,(e-b)*8))return;
    const u32 nowFrame=sourceFrame(),virtualFrame=frameCtr();
    const int phase=g_zPhase.load(std::memory_order_relaxed);
    if(!TryAcquireSRWLockExclusive(&lock))return;
    if(until.load()!=stop || (count&&frame!=nowFrame)) {ReleaseSRWLockExclusive(&lock);return;}
    for(int i=b;i<e&&count<N;++i) {
        const auto rec=recs+(keys[i]&0xffff)*0x80;if(!readable(rec,128))continue;
        const auto binding=*(const u8*const*)(rec+0x10);
        if(!binding||!readable(binding,0x70)||*(const u8*const*)(binding+0x68)!=hero)continue;
        const auto link=*(const u8*const*)(binding+0x20);if(link!=hero+0x500&&link!=hero+0x518)continue;
        if(link==hero+0x500 || !ownedBinding.load())ownedBinding=(u64)binding;
        const auto obj=*(const u8*const*)(rec+8);if(!obj)continue;
        bool seen=false;for(unsigned j=0;j<count;++j){const auto &r=records[j];
            if(r.block[0].address==(u64)rec&&r.pass==(u32)pass&&r.context==(u64)ctx&&r.view==(u64)view&&
               r.nativeFrame==nowFrame&&r.frame==virtualFrame&&r.phase==phase)seen=true;}
        if(seen)continue;
        auto &r=records[count++];r={};r.key=keys[i];r.object=(u64)obj;r.binding=(u64)binding;r.pass=pass;r.frame=virtualFrame;r.nativeFrame=frame=nowFrame;r.phase=phase;r.context=(u64)ctx;r.view=(u64)view;
        const auto vt=renderer&&readable(renderer,8)?*(const u8*const*)renderer:nullptr;
        if(vt&&readable(vt+0x40,8)){const auto draw=*(const u8*const*)(vt+0x40);
            if(draw>=g_base&&draw<g_base+0x1400000)r.pad=u32(draw-g_base);}
        const auto ri=add(r,(u64)rec,~0u,0,128,0);add(r,(u64)obj,ri,8,Bytes,0);
        const auto bi=add(r,(u64)binding,ri,0x10,Bytes,0);
        // Preserve the palette/buffer chain before the generic bounded walk
        // fills its capacity with unrelated material pointers. These are read
        // only; no resource creation, descriptor edit or native reference change.
        const auto ps=*(const u8*const*)(binding+8);
        if(ps&&pointer((u64)ps)&&readable(ps,0x50)) {
            const auto pi=add(r,(u64)ps,bi,8,0x50,1);
            const auto gpu=*(const u8*const*)(ps+8);
            if(gpu&&pointer((u64)gpu)&&readable(gpu,8)) {
                const auto gi=add(r,(u64)gpu,pi,8,0x20,2);
                add(r,*(const u64*)gpu,gi,0,0x50,3);
            }
        }
        // Follow only two bounded pointer levels; all copies remain private.
        for(unsigned k=0;k<r.blocks&&r.blocks<B;++k) {
            const auto &block=r.block[k];if(block.depth>=2)continue;
            for(unsigned o=0;o+8<=block.size&&r.blocks<B;o+=8)
                add(r,*(const u64*)(block.data+o),k,o,Bytes,block.depth+1);
        }
    }
    ReleaseSRWLockExclusive(&lock);
}
static void poll() {
    if(descriptorPending&&GetTickCount64()>=descriptorUntil.load()){
        headwear::descriptorObserver=nullptr;
        AcquireSRWLockExclusive(&lock);descriptorUntil=0;
        for(unsigned i=0;i<descriptorCount;++i){const auto &d=descriptors[i];
            logf("HEADWEAR DESCRIPTOR: caller=%llx frame=%u native=%u phase=%d previous=%u index=%d binding=%llx palette=%llx handle=%llx binding_source=last_seen",
                (unsigned long long)d.caller,d.frame,d.nativeFrame,d.phase,d.previous,d.descriptor,(unsigned long long)d.binding,(unsigned long long)d.palette,(unsigned long long)d.handle);}
        logf("HEADWEAR DESCRIPTOR: finished %u bounded descriptor observations; read-only",descriptorCount);descriptorPending=false;
        ReleaseSRWLockExclusive(&lock);
    }
    if(paletteReady.load(std::memory_order_acquire)==1) {
        wchar_t path[MAX_PATH];swprintf(path,MAX_PATH,L"%ls\\headwear-palette-%llu.bin",g_dir,(unsigned long long)GetTickCount64());
        FILE *f=_wfopen(path,L"wb");if(f){fwrite(&palette,sizeof palette,1,f);fclose(f);}
        logf("HEADWEAR PALETTE: %u joints, frame=%u caller=%x; private snapshot %ls; wrote=%d",palette.joints,palette.frame,palette.pad,path,f?1:0);
        paletteReady=2;
    }
    if(pending) {
        AcquireSRWLockExclusive(&lock);
        const bool done=GetTickCount64()>=until.load() || (count && sourceFrame()!=frame);
        if(done) {
            until=0;wchar_t path[MAX_PATH];swprintf(path,MAX_PATH,L"%ls\\headwear-probe-%llu.bin",g_dir,(unsigned long long)GetTickCount64());
            FILE *f=_wfopen(path,L"wb");if(f){const u32 header[]={0x48575033,count,(u32)sizeof(Record),B,Bytes};
                fwrite(header,sizeof header,1,f);fwrite(records,sizeof(Record),count,f);fclose(f);}
            logf("HEADWEAR PROBE: %u owned draw records; private snapshot %ls; wrote=%d",count,path,f?1:0);pending=false;
        }
        ReleaseSRWLockExclusive(&lock);return;
    }
    wchar_t path[MAX_PATH];swprintf(path,MAX_PATH,L"%ls\\headwear-probe.txt",g_dir);
    FILE *f=_wfopen(path,L"r");if(!f)return;int request=0;fscanf(f,"%d",&request);fclose(f);_wremove(path);
    if((request==2||request==3) && originalUpload && !descriptorPending) {
        AcquireSRWLockExclusive(&lock);paletteReady=0;ownedBinding=0;count=0;frame=0;pending=true;
        until=GetTickCount64()+4000;paletteUntil=until.load();
        if(request==3&&originalDescriptor){descriptorCount=0;descriptorPending=true;descriptorUntil=until.load();
            headwear::descriptorObserver=descriptor;}
        ReleaseSRWLockExclusive(&lock);
        logf("HEADWEAR PALETTE: one owned palette upload; read-only");return;
    }
    if(request!=1)return;
    AcquireSRWLockExclusive(&lock);count=0;frame=0;pending=true;until=GetTickCount64()+4000;ReleaseSRWLockExclusive(&lock);
    logf("HEADWEAR PROBE: one owned native frame (both pair phases), maximum 96 records; read-only");
}
}
