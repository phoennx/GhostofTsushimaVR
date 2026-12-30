// CPU-only checks of the production per-eye scope. No DLLs, game or XR session.
#include <windows.h>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
static struct {int xr=4;} g_cfg;
static bool g_playFlat=false;
static const wchar_t *g_dir=L"fixture";
static void logf(const char*,...) {}
#include "../mod/src/render_addons.h"

static bool allow=true,readableKey=true,acceptScope=true;
static bool readable(const void* p,size_t){return allow && p;}
struct Params {
    void** vt=nullptr;
    const char* key=nullptr;
    unsigned hint=0;
    int writes=0;
};
static unsigned get(void* p,const char* key,unsigned* v) {
    auto& x=*static_cast<Params*>(p);
    assert(!std::strcmp(x.key,key));*v=x.hint;
    return readableKey?1u:0xBAD00007u;
}
static void set(void* p,const char* key,unsigned v) {
    auto& x=*static_cast<Params*>(p);
    assert(!std::strcmp(x.key,key));x.hint=v;++x.writes;
}
static unsigned seen=0;
static CheekyHostAfwV1 received;
static Params* borrowed=nullptr;
static int starts=0,ends=0;
static uint64_t begin(const CheekyHostAfwV1* scope) {
    seen=scope->flags;received=*scope;
    if(!acceptScope)return 0;
    assert(!borrowed && scope->eye<=1 && scope->parameters);
    borrowed=(Params*)scope->parameters;
    return ++starts;
}
static void end(uint64_t id) {
    assert(id==uint64_t(++ends) && borrowed && borrowed->hint==0);
    borrowed=nullptr;
}
int main() {
    using namespace cheeky_center;
    using namespace render_addons;
    assert(setting(nullptr)==unknown && setting("{}")==unknown);
    assert(setting(R"({"Enabled":true,"RrCenterPreset":5,"FgOpticalCenterPreset":1})")==unknown);
    assert(setting(R"({"Enabled":false,"CenterPreset":10})")==disabled);
    for(int i=0;i<=16;i++){
        char json[160];
        std::snprintf(json,sizeof json,R"({"Enabled":true,"FgOpticalCenterPreset":1,"CenterPreset":%d,"PeripheralDlaaPreset":5})",i);
        const bool valid=i==0 || i==5 || (i>=10 && i<=13);
        assert(setting(json)==(valid?i:unknown));
    }
    void* slots[17]{};slots[4]=(void*)set;slots[12]=(void*)get;
    const char* key[]={"Performance","Balanced","Quality","UltraPerformance","UltraQuality","DLAA"};
    int scenarios=0;
    ready=true;beginHostAfw=begin;endHostAfw=end;
    const float fov[2][4]={{-.8f,.75f,.7f,-.6f},{-.75f,.8f,.7f,-.6f}};
    float proj[16]{};proj[0]=proj[5]=1;proj[10]=proj[11]=-1;proj[14]=-.05f;
    for(int q=0;q<6;++q)for(int global:{0,5,10,11,12,13})
    for(int center:{0,5,10,11,12,13})for(int eye=0;eye<2;eye++)
    for(int afw=0;afw<2;afw++)for(int automatic=0;automatic<2;automatic++){
        cfg.foveated=1;cfg.autoCenterMotion=automatic;current=center;
        const auto view=cheeky_center::select(q,global,global,global==11,true,310,9,readable);
        char full[100];std::snprintf(full,sizeof full,"DLSS.Hint.Render.Preset.%s",key[q]);
        Params p{slots,full};afwPerViewAt=GetTickCount64();
        noteAfwView(17,1,eye,eye,fov,proj,!afw);
        {
            AfwEvaluationScope scope(&p,slots,&p,eye,17,1,256,256,afw,afw?-1:eye,view);
            const bool k=(center?center:global)==11;
            assert(scope.token && seen==unsigned(automatic && k ? 3 : afw ? 0 : 1));
            assert(p.hint==unsigned(center?0:global));
        }
        assert(p.hint==0 && p.writes==(!center && global?2:0));
        ++scenarios;
    }
    auto view=cheeky_center::select(2,11,11,true,true,310,9,readable);
    for(int i=0;i<9;++i){
        current=i==5?unknown:i==6?disabled:0;
        allow=i!=0;readableKey=i!=1;acceptScope=i!=2;cfg.foveated=i!=3;
        Params p{slots,view.key};noteAfwView(17,1,0,0,fov,proj,false);
        if(i==7)p.vt=nullptr;
        if(i==8)slots[4]=nullptr;
        {AfwEvaluationScope scope(&p,slots,&p,0,i==4?19:17,1,256,256,true,-1,view);}
        assert(!p.writes);
    }
    assert(!cheeky_center::select(2,11,11,false,true,3,7,readable).hint);
    assert(!cheeky_center::select(2,11,11,false,true,3,7,readable).pack(11));
    assert(!cheeky_center::select(2,11,11,true,false,310,9,readable).pack(11));
    assert(!cheeky_center::select(2,11,10,true,true,310,9,readable).hint);
    assert(!cheeky_center::select(6,11,11,true,true,310,9,readable).key);
    assert(!cheeky_center::select(2,-1,11,false,true,310,9,readable).key);
    // A matched fixed-center blit changes only the companion's hint.
    // Exercise swapped physical eyes, unmatched packets, stale status,
    // unscaled inputs and both native projections on the real scope.
    allow=readableKey=acceptScope=true;cfg.foveated=1;current=unknown;
    constexpr float outer=57.f*.01745329252f,inner=50.75f*.01745329252f;
    const float pair[2][4]={{-outer,inner,.85f,-.82f},{-inner,outer,.85f,-.82f}};
    for(int n=0;n<8;++n)for(int eye=0;eye<2;++eye){
        const bool native=n==1;
        const int phase=1-eye;
        afw_crop_grid::proportion=n==2?0.f:.55f;
        afwPerViewAt=n==3?0:GetTickCount64();
        cfg.foveated=n!=4;
        noteAfwView(19,3,eye,phase,pair,proj,native);
        auto& data=(native?nativeView[phase]:afwView).data;
        const auto before=data;
        const int count=starts;
        Params p{slots,nullptr};
        {
            AfwEvaluationScope call(&p,slots,&p,phase,n==5?18:19,3,2696,2880,!native,
                                    native?phase:-1,{},n==6?2696:n==7?0:1800);
            if(n==5){assert(!call.token && starts==count);continue;}
            assert(call.token && received.eye==unsigned(eye) && received.flags==unsigned(native));
            for(int j=0;j<2;++j)for(int k=0;k<16;++k){
                const float expected=before.projection[j][k]-
                    (n==0 && j==0 && k==8?2.f/1800.f:0.f);
                assert(received.projection[j][k]==expected);
            }
        }
        assert(!std::memcmp(&before,&data,sizeof data));
    }
    assert(starts==ends && borrowed==nullptr);
    std::printf("PASS %d paired mode/model/eye combinations, matching scope only, previous hints restored\n",scenarios);
}
