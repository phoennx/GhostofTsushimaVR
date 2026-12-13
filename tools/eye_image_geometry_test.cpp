#include <windows.h>
#include <atomic>
#include <cstdio>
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
            AfwEvaluationScope t(&cmd,&handle,&params,i,0,0,2208,2376,false,i,false);
            check(seen.eye==unsigned(i^swap) && seen.frame==unsigned(4+i) && seen.width==2208 && seen.height==2376,"phase selects history, eye selects projection");
            check(seen.projection[0][8]<0.0f && seen.projection[1][8]>0.0f,"opposite optical offsets");
        }
    }
    std::printf("eye image geometry: %d failures\n",failures);
    return failures!=0;
}
