"""Replay the live AFW panel, wrist, world copy and keying commands on CPU image doubles."""
from pathlib import Path
import argparse
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--out',type=Path,required=True)
a=parser.parse_args()
root=Path(__file__).resolve().parents[1]
src=root/'mod/src'
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
a.out.mkdir(exist_ok=True,parents=True)
host=(src/'host.cpp').read_text(encoding='utf-8')
i=host.index('    afw_hud::KeyRegion hudRegion{};')
draw=host[i:host.index('    bool mirrorTransparents[2]',i)]
assert 'if (!hideRoomPanel && !(uiFlags & GV_UI_NOPANEL))' in host
assert 'partsStamp.matches(priorParts) && spectator_host::hudIdle(afwPanel,&mirrorRequest)' in host
assert 'uiFlags&~GV_UI_NOPANEL' in host

t=r'''
#include "afw_hud.h"
#include <cstdio>
#include <cassert>
#include <cstring>
#include <algorithm>
#include <cstdint>
using u32=uint32_t;using u64=uint64_t;
using DXGI_FORMAT=unsigned;
constexpr u32 W=61,H=49;
enum {D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE,
      D3D12_RESOURCE_STATE_COPY_DEST,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
struct Img { u32 pixels[H][W]; int state; };
using D3D12_RECT=RECT;
struct D3D12_BOX {u32 left,top,front,right,bottom,back;};
struct D3D12_CPU_DESCRIPTOR_HANDLE {uintptr_t ptr;};
struct D3D12_TEXTURE_COPY_LOCATION {Img *pResource;int type;u32 sub;};
struct D3D12_RESOURCE_BARRIER {Img *image;int before,after;};
D3D12_RESOURCE_BARRIER barrier(Img *image,int a,int b){return {image,a,b};}
struct Heap {
    Img *image;
    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandleForHeapStart(){return {uintptr_t(image)};}
};
struct Chain {
    Img *img[1];Heap*rtv;u32 step=1,w=W,h=H,fmt=1,n=1;
};
struct Commands {
    int copies=0,clears=0,barriers=0;
    u32 counts[64]{};
    void ResourceBarrier(int n,const D3D12_RESOURCE_BARRIER *b){
        assert(n==1 && b->image->state==b->before);
        b->image->state=b->after;++barriers;
    }
    void ClearRenderTargetView(D3D12_CPU_DESCRIPTOR_HANDLE desc,const float* rgba,u32 n,const RECT* rr){
        auto& dst=*(Img*)desc.ptr;assert(dst.state==D3D12_RESOURCE_STATE_RENDER_TARGET);
        const u32 value=u32(rgba[0]*255)+256*u32(rgba[1]*255)+65536*u32(rgba[2]*255);
        assert(n<=32 && (n==0 || rr!=nullptr) && clears<64);
        counts[clears++]=n;
        if(!n){for(auto& row:dst.pixels)for(auto& v:row)v=value;return;}
        for(u32 i=0;i<n;++i){
            auto r=rr[i];assert(r.left>=0 && r.top>=0 && r.right<=LONG(W) && r.bottom<=LONG(H));
            for(int y=r.top;y<r.bottom;++y)for(int x=r.left;x<r.right;++x)dst.pixels[y][x]=value;
        }
    }
    void CopyTextureRegion(const D3D12_TEXTURE_COPY_LOCATION *dst,u32 l,u32 t,u32 z,
        const D3D12_TEXTURE_COPY_LOCATION *src,const D3D12_BOX *box){
        auto& out=*dst->pResource;auto& in=*src->pResource;
        assert(!z && in.state==D3D12_RESOURCE_STATE_COPY_SOURCE && out.state==D3D12_RESOURCE_STATE_COPY_DEST);
        const auto q=box ? *box : D3D12_BOX{0,0,0,W,H,1};
        assert(l==q.left && t==q.top && q.right<=W && q.bottom<=H);
        for(u32 y=t;y<q.bottom;++y)for(u32 x=l;x<q.right;++x)out.pixels[y][x]=in.pixels[y][x];
        ++copies;
    }
};
static u32 typeless(u32 fmt){return fmt;}
struct Shown {u32 tex=0;};
namespace render_bridge {bool requested=false,active=false;}
namespace wrist {int px[]={2,30,31,11};Chain sc;}
namespace fx {bool hurtNow(u64 n){return (n&3)==1;}}
namespace key {
bool fail=false,on=true,hurtOff=true,seenRim=false,seenFull=false;
static bool draw(Commands*,Img** images,u32 index,LONG,D3D12_CPU_DESCRIPTOR_HANDLE handle,
    u32 w,u32 h,DXGI_FORMAT,bool hurt,bool full,bool look,bool convert,const RECT *clip,bool roomRim){
    seenRim=roomRim;seenFull=full;
    if(fail || (!on && !hurtOff && !convert))return false;
    auto& out=*(Img*)handle.ptr;assert(out.state==D3D12_RESOURCE_STATE_RENDER_TARGET);
    const auto r=clip ? *clip : RECT{0,0,LONG(w),LONG(h)};
    assert(r.left>=0 && r.top>=0 && r.right<=LONG(W) && r.bottom<=LONG(H));
    for(LONG y=r.top;y<r.bottom;++y)for(LONG x=r.left;x<r.right;++x)
        out.pixels[y][x]=images[index]->pixels[y][x]^(0x1729u+convert*0x1fe8u+hurt*237+full*421+look*4099);
    return true;
}
}
namespace spectator_host {
struct Target {Img* image;D3D12_CPU_DESCRIPTOR_HANDLE rtv;bool captured,deferred;};
bool want=false;
bool hudIdle(bool,bool*){assert(false);return false;}
bool afwMirrorReady(const Chain&,const int*){assert(false);return false;}
Target afwMirrorBegin(Commands*){assert(false);return {};}
void afwMirrorEnd(Commands*,const Shown&,const D3D12_TEXTURE_COPY_LOCATION&,const int*){assert(false);}
Img record{};
Target hudBegin(Commands*,Chain& ch,u32 i,bool){
    if(want && ch.rtv)return {&record,{uintptr_t(&record)},true,false};
    return {ch.img[i],{ch.rtv?uintptr_t(ch.img[i]):0},false,false};
}
void hudEnd(Commands*,const Target& t,Img* xr,const Shown&){if(t.captured)*xr=*t.image;}
void captureAfwWrist(Commands*,const Shown&,const D3D12_TEXTURE_COPY_LOCATION&,const D3D12_BOX&){}
bool wristCopy(Commands*,const Target&,const Shown&,const D3D12_BOX&,
    const D3D12_TEXTURE_COPY_LOCATION&,const D3D12_TEXTURE_COPY_LOCATION&){return false;}
}
bool wuiLook(const GvShared::Wui* e,u32 n){return n && e[0].kind==4;}
static GvShared data{},*S=&data;
struct Result {Img panel,world,wrist;bool cache;Commands c;afw_hud::KeyRegion region;};
static void replay(Result& result,bool afwPanel,u32 uiFlags,u32 bits,GvShared::Wui *wuiE,u32 wuiN) {
    result={};Commands*c=&result.c;
    Img source{};source.state=D3D12_RESOURCE_STATE_COPY_SOURCE;
    for(u32 y=0;y<H;++y)for(u32 x=0;x<W;++x){
        source.pixels[y][x]=bits*196613u+y*65537u+x*29u;
        result.panel.pixels[y][x]=0xaa2244aau;result.world.pixels[y][x]=0x4433eeeeu;result.wrist.pixels[y][x]=0x5511efefu;
    }
    Img* uiTex[]={&source};Shown uiPick{};
    Heap panel{&result.panel},world{&result.world},hand{&result.wrist};
    Chain uiSc{{&result.panel},(bits%43)?&panel:nullptr};
    Chain wuiSc{{&result.world},(bits%89)?&world:nullptr};
    wrist::sc={{&result.wrist},&hand};
    const u32 uiIdx=0,wrIdx=0,wuiIdx=0,uiGenOpen=12,ovNow=bits;
    const bool uiAcq=true,wrAcq=bits&2,wrCut=bits&4,wuiAcq=wuiN!=0;
    const int afwA=bits%97?0:-1;
    struct {u64 fence;} afwUi{afwPanel && bits%101 ? 1ull : 0ull};
    if(!(bits%103))wuiSc.step=0;
    if(!(bits%107))wuiSc.n=0;
    if(!(bits%109))wuiSc.h--;
    const bool afwHudMode=afwPanel,reuseTheatre=false,hideRoomPanel=false;
    key::seenRim=key::seenFull=false;
    const bool mirrorOnly=false;
    const int *mirrorWrist=nullptr;
    const auto privateAfwSource=[&](){return afwPanel && uiFlags==GV_UI_WORLD;};
    const bool nativeHudRepeat=false,reuseRoom=false,reuseParts=false,fgContext=false;
    const bool fgFlat=!(bits%53),fgRepeat=!(bits%47);
    render_bridge::requested=!(bits%71);
    spectator_host::want=bits&8;S->uiFmt=(bits&1)?2:1;
    key::fail=!(bits%67);key::on=key::hurtOff=!(bits%13);
    bool cacheParts=true;
''' + draw + r'''
    result.cache=cacheParts;result.region=hudRegion;
    assert(!deferMirror);
}
// Compare every drawn pixel against the unguarded path. A rectangle may
// share a side with another, overlap a later solid, or touch the atlas edge.
static int filtered(const Img& old,const Img& actual,u32 original,bool can,
                    const GvShared::Wui* list,u32 n,const int* single=nullptr){
    if(!can || !n){assert(!memcmp(&old,&actual,sizeof old));return 0;}
    Img expected{};
    for(auto& row:expected.pixels)for(auto& v:row)v=original;
    bool any=false;
    for(u32 i=0;i<n;++i){
        const auto* r=single?single:list[i].px;
        if(r[0] || r[1] || r[2]!=int(W) || r[3]!=int(H))any=true;
        for(int y=std::max(0,r[1]-2);y<std::min(int(H),r[1]+r[3]+2);++y)
        for(int x=std::max(0,r[0]-2);x<std::min(int(W),r[0]+r[2]+2);++x)expected.pixels[y][x]=0;
    }
    for(u32 i=0;i<n;++i){
        const auto* r=single?single:list[i].px;
        for(int y=r[1];y<r[1]+r[3];++y)
            memcpy(expected.pixels[y]+r[0],old.pixels[y]+r[0],sizeof(u32)*r[2]);
    }
    assert(!memcmp(&expected,&actual,sizeof expected));return any;
}
static void neighbors(){
    GvShared::Wui p[7]{};
    const int boxes[7][4]={{0,0,11,12},{11,0,19,12},{10,10,7,9},{16,15,3,6},
                            {19,18,7,3},{25,5,17,35},{42,40,19,9}};
    for(int i=0;i<7;++i){p[i].kind=i==3?8:i==4?9:1;memcpy(p[i].px,boxes[i],sizeof boxes[i]);}
    for(u32 bits=1;bits<=32;++bits)for(u32 n=1;n<=7;++n){
        Result old{},guard{};
        replay(old,false,GV_UI_WORLD,bits,p,n);
        replay(guard,true,GV_UI_WORLD,bits,p,n);
        assert(filtered(old.world,guard.world,0x4433eeeeu,true,p,n)==1);
    }
}
static void bounds(){
    const u32 flag=GV_UI_HEAD|GV_UI_NOPANEL;
    GvShared::Wui p[2]{};
    p[0].kind=4;p[0].px[0]=20;p[0].px[1]=6;p[0].px[2]=5;p[0].px[3]=7;
    p[1].kind=9;
    const auto r=afw_hud::hiddenRegion(flag,W,H,p,2,wrist::px);
    assert(r.world&&r.draw&&r.clipped&&r.clip.left==0&&r.clip.top==4&&r.clip.right==35&&r.clip.bottom==43);
    const auto none=afw_hud::hiddenRegion(flag,W,H,p+1,1,nullptr);
    assert(!none.world&&!none.draw&&!none.clipped);
    assert(afw_hud::hiddenRegion(flag,W,H,p,GV_WUI_N+1,nullptr).full());
    assert(afw_hud::hiddenRegion(flag,W,H,nullptr,1,nullptr).full());
    for(u32 f=0;f<2048;++f)if(f!=flag && f!=(GV_UI_WORLD|GV_UI_NOPANEL))
        assert(afw_hud::hiddenRegion(f,W,H,p,2,wrist::px).full());
    for(int i=0;i<4;++i)for(int v:{INT_MIN,-1,INT_MAX,16385}){
        int old=p[0].px[i];p[0].px[i]=v;
        assert(afw_hud::hiddenRegion(flag,W,H,p,2,nullptr).full());
        RECT edge[4];assert(!afw_hud::border(p[0].px,W,H,edge));
        assert(afw_hud::hiddenRegion(flag,W,H,nullptr,0,p[0].px).full());
        p[0].px[i]=old;
    }
}
static void denseBorders(){
    // 0.4 issue #6: four interior rectangles and six clipped at the
    // left edge yield 34 strips. Include every 3/4-strip combination,
    // the 32, 33, 34 and 64 boundaries, and a zero-strip full atlas.
    GvShared::Wui pieces[GV_WUI_N]{};
    Result old{},guard{};
    bool exercised[4]{};
    for(u32 n=1;n<=GV_WUI_N;++n)for(u32 clipped=0;clipped<=n;++clipped){
        for(u32 i=0;i<n;++i){
            auto& p=pieces[i];p.kind=1;
            p.px[0]=i<clipped?0:4+int(7*(i%7));
            p.px[1]=int(2+2*i);p.px[2]=6;p.px[3]=5;
        }
        const u32 strips=n*4-clipped;
        replay(old,false,GV_UI_WORLD,1,pieces,n);
        replay(guard,true,GV_UI_WORLD,1,pieces,n);
        assert(filtered(old.world,guard.world,0x4433eeeeu,true,pieces,n)==1);
        assert(!memcmp(&old.panel,&guard.panel,sizeof(old.panel)));
        const int batches=strips>32?2:1;
        assert(guard.c.clears==old.c.clears+batches);
        const int start=guard.c.clears-batches-1; // followed by the panel cutout
        assert(start>=0 && guard.c.counts[start]==(strips>32?32:strips));
        if(batches==2)assert(guard.c.counts[start+1]==strips-32);
        if(strips>=32 && strips<=34)exercised[strips-32]=true;
        if(strips==64)exercised[3]=true;
    }
    for(bool ok:exercised)assert(ok);
    int32_t full[]={0,0,int(W),int(H)};
    memcpy(pieces[0].px,full,sizeof(full));
    replay(old,false,GV_UI_WORLD,1,pieces,1);
    replay(guard,true,GV_UI_WORLD,1,pieces,1);
    assert(guard.c.clears==old.c.clears && !memcmp(&old.world,&guard.world,sizeof(old.world)));
    puts("PASS dense world UI, 0/32/33/34/64 borders, bounded calls and unchanged cutouts");
}
int main(){
    denseBorders();
    bounds();neighbors();
    // Opaque menus, full-view effects, activities, hidden/head panels and
    // the native path bypass AFW room edge treatment. Letterbox keeps it.
    for(u32 flags=0;flags<512;++flags)for(bool afw:{false,true}){
        Result v{};replay(v,afw,flags,1,nullptr,0);
        const bool room=flags==GV_UI_WORLD || flags==(GV_UI_WORLD|GV_UI_SUBS) ||
            flags==(GV_UI_WORLD|GV_UI_INTACT) || flags==(GV_UI_WORLD|GV_UI_INTACT|GV_UI_SUBS);
        assert(key::seenRim==(afw && room));
        assert(key::seenFull==bool(flags&(GV_UI_FULL|GV_UI_AFW_PAUSE)));
    }
    Result full{},partial{};
    int scissored=0,skipped=0,savedClears=0,savedBarriers=0,captured=0;
    for(u32 b=1;b<=32768;++b){
        GvShared::Wui list[GV_WUI_N]{};
        u32 n=b>>4&15,seed=b*1247u;
        auto rnd=[&](u32 upper){seed=seed*1664525u+1013904223u;return (seed>>8)%upper;};
        for(u32 i=0;i<n;++i){
            auto& p=list[i];p.kind=((b>>8)&1)?8+rnd(3):rnd(12);
            p.px[2]=int(1+rnd(11));p.px[3]=int(1+rnd(18));
            p.px[0]=rnd(W-p.px[2]+1);p.px[1]=rnd(H-p.px[3]+1);
            if(i && i%3)p=list[i-1];
        }
        if(n && b%7==0){
            list[0].kind=4;memcpy(list[0].px,wrist::px,sizeof wrist::px);list[0].px[0]+=4;
        }
        u32 flags=b&512 ? GV_UI_HEAD : GV_UI_WORLD;
        if(b%5)flags|=GV_UI_NOPANEL;
        if(b%17==0)flags|=GV_UI_FULL;
        replay(full,false,flags,b,list,n);
        replay(partial,true,flags,b,list,n);
        const auto r=partial.region;
        if(!(flags&GV_UI_NOPANEL) || (flags&GV_UI_FULL) || spectator_host::want ||
            render_bridge::requested || !(b%43) || !(b%47) || !(b%53))assert(r.full());
        if(spectator_host::want)++captured;
        if(r.full())assert(!memcmp(&full.panel,&partial.panel,sizeof full.panel));
        const bool valid=b%97 && b%101;
        const int edges=filtered(full.world,partial.world,0x4433eeeeu,valid && b%89 && b%103 && b%107 && b%109,list,n)
            +filtered(full.wrist,partial.wrist,0x5511efefu,valid && (b&2),nullptr,1,wrist::px);
        assert(partial.panel.state==D3D12_RESOURCE_STATE_RENDER_TARGET);
        assert(partial.c.copies<=full.c.copies && partial.c.clears<=full.c.clears+edges && partial.c.barriers<=full.c.barriers);
        scissored+=r.clipped;skipped+=!r.draw;
        savedClears+=full.c.clears-partial.c.clears+edges;savedBarriers+=full.c.barriers-partial.c.barriers;
    }
    assert(scissored>1000 && skipped>1000 && savedClears>1000 && savedBarriers>1000);
    printf("PASS 32768 actual host HUD command replays, %d spectator requests, %d clipped, %d skipped. Wrist, world and exposed panel pixels identical, transparent borders and 224 neighbor cases. %d redundant clears and %d transitions avoided.\n",
        captured,scissored,skipped,savedClears,savedBarriers);
}
'''
cpp=a.out/'afw_hud_region.cpp'
cpp.write_text(t,encoding='utf-8')
exe=cpp.with_suffix('.exe')
subprocess.run([str(cc),'-std=c++17','-O2','-static','-I'+str(src),'-I'+str(root/'deps/openxr/include'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
