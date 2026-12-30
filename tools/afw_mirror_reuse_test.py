"""Compare AFW desktop HUD updates with full XR redraws using CPU image doubles."""
from pathlib import Path
import argparse
import subprocess
def edit(x,a,b):
 assert x.count(a)==1,a
 return x.replace(a,b)
root=Path(__file__).resolve().parents[1]
def j(name):return (root/'mod/src'/name).read_text(encoding='utf-8')
def section(x,a,b):
 i=x.index(a)
 return x[i:x.index(b,i)]
def commands():
 txt=(root/'tools/afw_hud_region_test.py').read_text(encoding='utf-8')
 base=section(txt,'#include "afw_hud.h"','namespace spectator_host {')
 x=j('host.cpp'); y=j('spectator_host.h')
 draw=section(x,'    afw_hud::KeyRegion hudRegion{};','    bool mirrorTransparents[2]')
 cuts=section(x,'    mirrorUi.pieces=wuiE;','    mirrorUi.flat=theatre')
 refs=section(y,'struct UiTarget {','static bool sized(')
 allocation=section(y,'static bool sized(','// Mixed and odd requests')
 helper=section(y,'static bool afwMirrorReady(','static UiTarget hudBegin(')
 copies=section(y,'static void hudEnd(','struct Ui {')
 forward=section(j('spectator_gpu.h'),'inline void forwardHud(','struct Input {')
 # Keep the existing marker, clipped edge, shader and clear doubles. Include offset copies
 # into the actual dimensions of the private wrist target and verify resource states.
 base=edit(base,'struct Img { u32 pixels[H][W]; int state; };', '''constexpr int D3D12_RESOURCE_STATE_COMMON=4;
struct Desc {u32 Width=W,Height=H,Format=1;};
struct Img { u32 pixels[H][W]; int state; Desc desc{};Desc GetDesc(){return desc;} };''')
 base=edit(base,'struct Shown {u32 tex=0;};','struct Shown {u32 tex=0;u64 fence=0;};')
 start=base.index('        const auto q=box ?')
 end=base.index('        ++copies;',start)
 base=base[:start]+'''        const auto q=box ? *box : D3D12_BOX{0,0,0,in.desc.Width,in.desc.Height,1};
        assert(q.right<=in.desc.Width && q.bottom<=in.desc.Height && q.left<q.right && q.top<q.bottom);
        assert(q.right-q.left+l<=out.desc.Width && q.bottom-q.top+t<=out.desc.Height);
        for(u32 y=q.top;y<q.bottom;++y)for(u32 x=q.left;x<q.right;++x)
            out.pixels[t+y-q.top][l+x-q.left]=in.pixels[y][x];
'''+base[end:]
 source=base+r'''
using ID3D12Resource=Img;
using ID3D12GraphicsCommandList=Commands;
using ID3D12DescriptorHeap=Heap;
template<class T>struct ComPtr{
 T* p{}; T* Get()const{return p;}operator bool()const{return p!=nullptr;} T* operator->()const{return p;}
};
void trans(Commands*c,Img*img,int a,int b){
 auto barrier1=barrier(img,a,b);c->ResourceBarrier(1,&barrier1);
}
void transPair(Commands*c,Img*i,int a,int b,Img*j,int x,int y){
 trans(c,i,a,b);trans(c,j,x,y);
}
''' +forward+r'''
u64 ownNext=700,nextFence=4;
struct Fence{u64 done=3;u64 GetCompletedValue()const{return done;}};
Fence own,desk,*ownFence=&own,*writtenFence=&desk;
int uiGenOpen=12;
namespace spectator_host {
''' +refs+r'''
static Img allocated{};
static bool allowAllocation=false;
static u64 nowMs=10000;
static unsigned clockReads=0;
static u64 GetTickCount64(){++clockReads;return nowMs;}
static unsigned allocations=0;
bool texture(ComPtr<Img>& img,unsigned w,unsigned h,DXGI_FORMAT fmt,bool shared){
 assert(!shared && w<=W && h<=H);
 ++allocations;
 if(!allowAllocation)return false;
 allocated={};allocated.state=D3D12_RESOURCE_STATE_COMMON;
 allocated.desc={w,h,fmt};img.p=&allocated;return true;
}
''' +allocation+helper+r'''
bool want=true,late=false;
bool hudIdle(bool afw,bool* ptr){*ptr=want && afw && !late;return !want;}
UiTarget hudBegin(Commands* c,Chain& chain,unsigned i,bool){
 if(!want)return {chain.img[i],chain.rtv->GetCPUDescriptorHandleForHeapStart(),false,true};
 assert(hudAtlas && hudRtv);
 trans(c,hudAtlas.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
 return {hudAtlas.Get(),hudRtv->GetCPUDescriptorHandleForHeapStart(),true,false};
}
''' +copies+r'''
}
bool wuiLook(const GvShared::Wui* e,u32 n){return n && e[0].kind==4;}
GvShared data{},*S=&data;
struct Outputs{
 Img panel{},world{},hand{},atlas{},art{};
 struct Mirror{
    GvShared::Wui* pieces;u32 count,flags;bool cutting,cutWrist;
 } mirror{};
 u64 tag{},wrist{},retire{};LONG generation{};
 Commands cmd{};
};
static void ready(Chain& ui,const int* p,Img& a,Img& b,Heap& r){
 using namespace spectator_host;
 hudAtlas.p=&a;afwWristArt.p=&b;hudRtv.p=&r;
 auto good=[&](){return afwMirrorReady(ui,p);};
 assert(good());
 desk.done=2;assert(!good());desk.done=UINT64_MAX;assert(!good());desk.done=3;
 own.done=UINT64_MAX;assert(!good());own.done=3;
 auto* save=writtenFence;writtenFence=nullptr;assert(!good());writtenFence=save;
 save=ownFence;ownFence=nullptr;assert(!good());ownFence=save;
 hudRtv.p=nullptr;assert(!good());hudRtv.p=&r;
 hudAtlas.p=nullptr;assert(!good());hudAtlas.p=&a;
 r.image=nullptr;assert(!good());r.image=&a;
 ++a.desc.Width;assert(!good());--a.desc.Width;
 ++a.desc.Height;assert(!good());--a.desc.Height;
 ++a.desc.Format;assert(!good());--a.desc.Format;
 afwWristArt.p=nullptr;assert(good()==!p);afwWristArt.p=&b;
 ++b.desc.Width;assert(good()==!p);--b.desc.Width;
 ++b.desc.Height;assert(good()==!p);--b.desc.Height;
 ++b.desc.Format;assert(good()==!p);--b.desc.Format;
 ++wrist::sc.fmt;assert(good()==!p);--wrist::sc.fmt;
 assert(good());
}
static void frame(Outputs& dst,u32 counter,GvShared::Wui*wuiE,u32 wuiN,bool requested,bool mirrorOnly,const Outputs* previous,bool queued=true){
 using namespace spectator_host;
 assert(!mirrorOnly || (previous&&requested));
 dst={};Commands*c=&dst.cmd;
 auto& panel=dst.panel;auto& world=dst.world;auto& hand=dst.hand;
 Img source{};source.state=D3D12_RESOURCE_STATE_COPY_SOURCE;
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
   source.pixels[y][x]=counter*196613u+y*65537u+x*29u;
   panel.pixels[y][x]=0x110011u;world.pixels[y][x]=0x445566u;hand.pixels[y][x]=0x771122u;
 }
 if(mirrorOnly){panel=previous->panel;world=previous->world;hand=previous->hand;}
 Img*uiTex[]={&source};Shown uiPick{0,counter+700ull};
 Heap panelHeap{&panel},worldHeap{&world},handHeap{&hand},atlasHeap{&dst.atlas};
 Chain uiSc{{&panel},&panelHeap},wuiSc{{&world},&worldHeap};
 wrist::sc={{&hand},&handHeap};
 const bool hasWrist=counter&1,cut=counter&2;
 const int*mirrorWrist=hasWrist?wrist::px:nullptr;
 const auto privateAfwSource=[](){return true;};
 dst.atlas.state=dst.art.state=D3D12_RESOURCE_STATE_COMMON;
 dst.art.desc.Width=wrist::px[2];dst.art.desc.Height=wrist::px[3];
 ready(uiSc,mirrorWrist,dst.atlas,dst.art,atlasHeap);
 if(mirrorOnly){
    // No XR acquisition. Any unintended use of a chain image faults the fixture.
    uiSc.img[0]=wuiSc.img[0]=wrist::sc.img[0]=nullptr;
    panelHeap.image=worldHeap.image=handHeap.image=nullptr;
 }
 hudTag=wristTag=atlasRetire=hudGeneration=0;ownNext=2000+counter;want=requested;
 const u32 uiIdx=0,wrIdx=0,wuiIdx=0,ovNow=counter,uiFlags=GV_UI_WORLD;
 const bool uiAcq=!mirrorOnly,wrAcq=uiAcq&&hasWrist,wrCut=uiAcq&&cut,wuiAcq=uiAcq&&wuiN;
 const int afwA=0;
 struct {u64 fence;} afwUi{uiPick.fence};
 const bool afwHudMode=true,afwPanel=true,reuseTheatre=false,hideRoomPanel=false;
 const bool nativeHudRepeat=false,reuseRoom=false,reuseParts=mirrorOnly,fgContext=false;
 const bool fgFlat=false,fgRepeat=false; S->uiFmt=1;
 key::fail=false;key::on=key::hurtOff=true;
 bool cacheParts=true;
''' +draw+r'''
 bool headsetListQueued=queued;auto&mirrorUi=dst.mirror;
 const bool reuseHud=mirrorOnly;
 struct{bool cut=false;}hudStamp;
 struct{struct{bool cut;}image;}partsStamp{{cut}};
''' +cuts+r'''
 if(!queued){
   assert(deferMirror);return;
 }
 assert((!requested || !mirrorOnly || !late) ? (!requested || !deferMirror) : deferMirror);assert(cacheParts);
 if(mirrorOnly && late){
    assert(!c->copies && !c->clears && !c->barriers && !hudTag && !wristTag && !atlasRetire);
    return;
 }
 dst.tag=hudTag;dst.wrist=wristTag;dst.retire=atlasRetire;dst.generation=hudGeneration;
 if(requested)assert(ownNext==atlasRetire && hudTag==uiPick.fence && hudGeneration==uiGenOpen && wristTag==(hasWrist?hudTag:0));
 if(mirrorOnly)assert(!c->clears && c->copies==unsigned(hasWrist));
 if(requested)assert(afwWristCurrent==hasWrist);
 assert(dst.atlas.state==D3D12_RESOURCE_STATE_COMMON && dst.art.state==D3D12_RESOURCE_STATE_COMMON);
 assert(dst.panel.state==0 && dst.world.state==0 && dst.hand.state==0);
 assert(mirrorUi.cutting==bool(wuiN) && mirrorUi.cutWrist==cut);
}
static void firstWrist(){
 using namespace spectator_host;
 Commands commands{};auto* c=&commands;
 Img src{},prior{};
 src.state=D3D12_RESOURCE_STATE_COPY_SOURCE;
 prior.state=D3D12_RESOURCE_STATE_COMMON;
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)src.pixels[y][x]=x+W*y;
 D3D12_TEXTURE_COPY_LOCATION read{&src,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
 D3D12_BOX box{1,2,0,14,13,1};
 Shown ui{0,78};
 wrist::sc.fmt=1;wristArt.p=&prior;afwWristArt.p=nullptr;
 atlasRetire=ownNext=20;own.done=16;desk.done=3;nextFence=4;
 afwWristCurrent=false;wristTag=0;
 // Reproduce the legacy failure using the real allocation and copy
 // helpers. hudEnd has tagged a submission that has not run yet.
 UiTarget target{&prior,{},true,false};
 wristArt.p=nullptr;
 for(own.done=0;own.done<ownNext;++own.done)
    assert(!wristCopy(c,target,ui,box,read,read) && !allocations && !wristArt);
 wristArt.p=&prior;
 auto capture=[&]{captureAfwWrist(c,ui,read,box);};
 desk.done=2;capture();assert(!allocations);
 desk.done=UINT64_MAX;capture();assert(!allocations);
 desk.done=3;own.done=UINT64_MAX;capture();assert(!allocations);
 own.done=16;capture();assert(allocations==1 && !afwWristArt && !afwWristCurrent && !wristTag);
 assert(afwWristFailure.retryAt==11000);
 allowAllocation=true;
 for(nowMs=10000;nowMs<11000;++nowMs)capture();
 assert(allocations==1 && !afwWristArt && !afwWristCurrent && !wristTag);
 capture();assert(allocations==2 && afwWristArt && afwWristCurrent && wristTag==ui.fence);
 assert(!afwWristFailure.retryAt);
 assert(wristArt.Get()==&prior && afwWristRetire==20 && allocated.state==D3D12_RESOURCE_STATE_COMMON);
 for(unsigned y=0;y<11;++y)for(unsigned x=0;x<13;++x)
   assert(allocated.pixels[y][x]==src.pixels[y+2][x+1]);
 const auto readsBefore=clockReads;
 ++ownNext;capture();assert(allocations==2 && afwWristRetire==21);
 assert(!afwWristFailure.retryAt && clockReads==readsBefore);
 ++box.right;own.done=20;capture();assert(allocations==2);
 own.done=21;allowAllocation=false;capture();assert(allocations==3 && afwWristArt->desc.Width==13);
 assert(afwWristFailure.retryAt==12000);
 allowAllocation=true;capture();assert(allocations==3 && afwWristArt->desc.Width==13);
 ++uiGenOpen;capture();assert(allocations==4 && afwWristArt->desc.Width==14);
 assert(!afwWristFailure.retryAt);
 ++ownNext;own.done=21;
 ++box.right;allowAllocation=false;capture();assert(allocations==5);
 ++box.right;capture();assert(allocations==6);
 ++box.bottom;capture();assert(allocations==7);
 ++wrist::sc.fmt;capture();assert(allocations==8);
 capture();assert(allocations==8);
 // Busy is neither an allocation failure nor a reason to extend a delay.
 desk.done=2;nowMs+=999;capture();
 assert(allocations==8 && afwWristFailure.retryAt==12000);
 desk.done=3;--wrist::sc.fmt;box.right-=2;--box.bottom;
 capture();assert(allocations==8 && !afwWristFailure.retryAt && afwWristRetire==22);
 // Ordered same-size writes never consult the cooldown. Resize still requires its own fence.
 ++box.right;capture();assert(allocations==8 && !afwWristFailure.retryAt);
 own.done=22;allowAllocation=true;capture();assert(allocations==9);
 --uiGenOpen;
 assert(wristArt.Get()==&prior);
 afwWristCurrent=false;wristTag=afwWristRetire=0;afwWristArt.p=wristArt.p=nullptr;
 own.done=desk.done=3;allowAllocation=false;
}
int main(){
 firstWrist();
 std::puts("PASS AFW wrist failed creation cooldown, exact expiry, generation, dimensions, format, busy and valid reuse");
 std::puts("PASS AFW wrist first use, allocation and resize refusal, ordered rewrites, independent ownership and invalid fences");
 static Outputs before,regular,mirror;
 u64 copies=0,clears=0,transitions=0,wristCount=0,overlap=0;
 for(u32 i=1;i<=32768;++i){
    GvShared::Wui items[GV_WUI_N]{};const auto count=(i>>3)%(GV_WUI_N+1);
    u32 seed=i*71693u;
    auto rng=[&](u32 n){seed=1664525u*seed+1013904223u;return (seed>>6)%n;};
    for(u32 j=0;j<count;++j){
       auto&p=items[j];p.kind=rng(15);
       p.px[2]=1+rng(18);p.px[3]=1+rng(17);
       p.px[0]=rng(W-p.px[2]+1);p.px[1]=rng(H-p.px[3]+1);
       if(j && rng(3)==0)p=items[j-1];
    }
    if(count && i%7==0){
       items[0].kind=4;memcpy(items[0].px,wrist::px,sizeof wrist::px);items[0].px[0]+=4;++overlap;
    }
    frame(before,i,items,count,i&4,false,nullptr);
    if(i&1){
       frame(regular,i,items,count,true,false,&before,false);
       frame(mirror,i,items,count,true,true,&before,false);
    }
    frame(regular,i,items,count,true,false,&before);
    spectator_host::late=true;
    frame(mirror,i,items,count,true,true,&before);
    spectator_host::late=false;
    frame(mirror,i,items,count,true,true,&before);
    auto equal=[](const Img&a,const Img&b){assert(!memcmp(&a,&b,sizeof(Img)));};
    equal(regular.panel,mirror.panel);equal(regular.world,mirror.world);equal(regular.hand,mirror.hand);
    equal(regular.atlas,mirror.atlas);equal(regular.art,mirror.art);
    assert(regular.tag==mirror.tag && regular.wrist==mirror.wrist && regular.retire==mirror.retire && regular.generation==mirror.generation);
    assert(regular.mirror.cutting==mirror.mirror.cutting && regular.mirror.cutWrist==mirror.mirror.cutWrist);
    assert(regular.cmd.copies>mirror.cmd.copies && regular.cmd.barriers>mirror.cmd.barriers);
    copies+=regular.cmd.copies-mirror.cmd.copies;transitions+=regular.cmd.barriers-mirror.cmd.barriers;
    clears+=regular.cmd.clears-mirror.cmd.clears;wristCount+=bool(i&1);
 }
 printf("PASS 32768 paired commands and 32768 late request invalidations, %llu wrist draws, %llu deliberately overlapping crops, zero changed pixel arrays or mirror cut/tag fields\n",wristCount,overlap);
 printf("Avoided %llu copies, %llu clears, %llu transitions on synthetic fixtures. No runtime timing.\n",copies,clears,transitions);
}
'''
 return source
if __name__=='__main__':
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('--compiler',type=Path,required=True)
 parser.add_argument('--out',type=Path,required=True)
 args=parser.parse_args()
 cc=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
 args.out.mkdir(parents=True,exist_ok=True)
 cpp=args.out/'afw_mirror_reuse.cpp'
 cpp.write_text(commands(),encoding='utf-8')
 exe=cpp.with_suffix('.exe')
 subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(root/'mod/src'),'-I'+str(root/'deps/openxr/include'),'-o',exe],check=True)
 subprocess.run([exe],check=True)
