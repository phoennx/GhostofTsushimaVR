#include <windows.h>
#include <atomic>
#include <cstdio>
#include "../mod/src/obs_view_guard.h"
#include <cstring>
#include "../mod/src/eye_image_geometry.h"
static void logf(const char*,...) {}
static struct { int xr=4; } g_cfg;
static bool g_playFlat=false;
static wchar_t g_dir[MAX_PATH]{};
#include "../mod/src/render_addons.h"
static int failures=0;
static void check(bool ok,const char *s) {
    if (!ok && failures++<5) std::printf("FAIL %s\n",s);
}
int main() {
    using eye_image::Scale;
    using eye_image::Extent;
    auto packed=[](Extent a){return (uint64_t(a.w)<<32)|a.h;};
    auto actual=[&](Extent a,Extent out){return eye_image::guideRegion(a,out,packed(out));};
    const Extent testEye{3620,3872},pad{3624,3872};
    check(actual(pad,testEye).same(testEye),"3624 scratch to 3620 output");
    check(!eye_image::guideRegion(pad,testEye,0).valid(),"unknown output grid");
    check(!eye_image::guideRegion(pad,testEye,packed(pad)).valid(),"resize in flight");
    check(!actual({3625,3872},testEye).valid() && !actual({3624,3864},testEye).valid(),"reject unrelated sizes");
    check(!actual({0,3872},testEye).valid() && !actual({3696,0},testEye).valid(),"reject missing source");
    check(actual({2584,2584},{3872,3872}).same({2584,2584}),"DLSS guide grid retained");
    for(unsigned dim=512;dim<=8192;++dim) for(unsigned j=0;j<8;++j){
        const Extent out{dim,2904u+j},in{(dim+7)&~7u,(out.h+7)&~7u};
        check(actual(in,out).same(out),"rounded native guide");
        check(actual(out,out).same(out),"exact native guide");
        check(!actual({in.w+1,in.h},out).valid() && !actual({in.w,in.h+1},out).valid(),"no size tolerance outside engine alignment");
        check(actual({dim/2,1488},out).same({dim/2,1488}),"dynamic input preserved");
    }
    {
        using namespace obs_view_guard;
        constexpr float rad=0.017453292519943295f;
        struct View {unsigned untouched=3;struct {float angleLeft,angleRight,angleUp,angleDown;} fov;};
        const View l{1,{-54*rad,40*rad,44*rad,-55*rad}},r{2,{-40*rad,54*rad,44*rad,-55*rad}};
        auto wide=[&](View& v, unsigned e,bool inward,float sx,float sy) {
            auto& f=v.fov;
            float x=std::tan(f.angleLeft),y=std::tan(f.angleRight);
            if(inward){float d=(y-x)*(sx-1); if(e)x-=d;else y+=d;}
            else{x*=sx;y*=sx;}
            f.angleLeft=std::atan(x);f.angleRight=std::atan(y);
            f.angleUp=std::atan(sy*std::tan(f.angleUp));f.angleDown=std::atan(sy*std::tan(f.angleDown));
        };
        auto same=[&](View x,View y){auto a=x.fov,b=y.fov;return x.untouched==y.untouched &&
            std::fabs(a.angleLeft-b.angleLeft)<.00001f && std::fabs(a.angleRight-b.angleRight)<.00001f &&
            std::fabs(a.angleUp-b.angleUp)<.00001f && std::fabs(a.angleDown-b.angleDown)<.00001f;};
        for(unsigned w=100;w<=200;++w)for(unsigned h=100;h<=200;++h)for(int k=0;k<2;++k) {
            Config cfg{true,true,true,false,w,h};
            View x[2]={l,r};
            for(unsigned e=0;e<2;++e)wide(x[e],e,k,w/100.f,h/100.f);
            View y[2]={x[0],x[1]};
            auto route=apply(cfg,x);
            check((route!=Result::Unchanged)==(w>100||h>100),"verified expansion");
            check(same(l,x[0]) && same(r,x[1]),"both eyes live frusta restored");
            check(apply(cfg,y)==route && same(l,y[0]) && same(r,y[1]),"same early/late projection");
            check(apply(cfg,y)==Result::Unchanged,"never narrow a normal frustum");
        }
        Config live{true,true,true,false,140,140};
        View trace[2]={{1,{-62.6f*rad,49.6f*rad,53.5f*rad,-63.4f*rad}},{2,{-49.6f*rad,62.6f*rad,53.5f*rad,-63.4f*rad}}};
        for(unsigned n=0;n<10;++n){
            View bad[2]={trace[0],trace[1]}; Config c=live;
            if(n==0)c.keepWide=true;if(n==1)c.knownProfile=false;if(n==2)c.loaded=false;if(n==3)c.enabled=false;
            if(n==4)c.width=115;if(n==5)c.height=115;if(n==6)bad[1].fov.angleUp=NAN;
            if(n==7)bad[1]=r;if(n==8)c.height=0;if(n==9)c.width=201;
            View before[2]={bad[0],bad[1]};
            check(apply(c,bad)==Result::Unchanged && !std::memcmp(before,bad,sizeof before),"partial, unknown or opt out retains raw pair");
        }
        check(apply(live,trace)==Result::AllEdges && std::fabs(trace[0].fov.angleLeft+54*rad)<.001f,"reported Quest 3 overscan");
    }
    const Scale a{{1468,1468},{2208,2208}}, b{{1468,1580},{2208,2376}}, c{{1468,1584},{2208,2376}};
    check(a.input.canScaleTo(a.output) && b.input.canScaleTo(b.output),"square and portrait");
    check(!a.same(b) && a.newGrid(b) && !b.same(c) && !b.newGrid(c) && !a.newGrid(a),"history grid vs dynamic render resolution");
    check(!eye_image::Extent{2208,2210}.canScaleTo(a.output) && !eye_image::Extent{2210,2208}.canScaleTo(a.output),"no undersized output");
    for (unsigned tile : {8u,16u,32u}) for (unsigned dim=64;dim<=8192;++dim) {
        const unsigned last=(dim-1)/tile;
        const float x=eye_image::tileCenter(last,tile,dim);
        check(x<1.0f && x*dim>last*tile && std::fabs(x*dim-(last*tile+dim)*0.5f)<0.001f,"partial VRS tile samples its visible part");
    }
    float frusta[2][4]={{-0.99f,0.78f,0.83f,-1.01f},{-0.78f,0.99f,0.83f,-1.01f}};
    float noisy[4]={-0.99001f,0.78f,0.83f,-1.01f};
    check(eye_image::sameFrustum(frusta[0],noisy) && !eye_image::sameFrustum(frusta[0],frusta[1]),"retain VRS for tiny fluctuations only");
    noisy[0]=NAN;
    check(!eye_image::usable(noisy) && !eye_image::sameFrustum(frusta[0],noisy),"invalid FOV");
    using namespace render_addons;
    ready=true;
    static CheekyHostAfwV1 seen;
    beginHostAfw=[](const CheekyHostAfwV1 *v)->uint64_t { seen=*v; return 1; };
    endHostAfw=[](uint64_t){};
    float m[16]{}; m[11]=-1; m[14]=0.10f;
    int cmd,handle,params;
    for (int swap=0;swap<2;swap++) {
        for (int i=0;i<2;i++) noteAfwView(4+i,1,i^swap,i,frusta,m,true);
        for (int i=0;i<2;i++) {
            seen={};
            AfwEvaluationScope t(&cmd,&handle,&params,i,0,0,2208,2376,false,i,cheeky_center::View{});
            check(seen.eye==unsigned(i^swap) && seen.frame==unsigned(4+i) && seen.width==2208 && seen.height==2376,"phase selects history, eye selects projection");
            check(seen.projection[0][8]<0.0f && seen.projection[1][8]>0.0f,"opposite optical offsets");
        }
    }
    std::printf("eye image geometry: %d failures\n",failures);
    return failures!=0;
}
