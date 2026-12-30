// Overlapping marked surfaces. The center is hidden in the fresh
// eye. Two visible samples on opposite sides agree
// on the farther depth but may disagree on anti-aliased color.
#if __has_include("../mod/src/afwseed.h")
#include "../mod/src/afwseed.h"
#else
#include "afwseed.h"
#endif
#include <cstdio>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int W=16,H=8,Y=4;
    int checks=0,errors=0;
    for(int side:{-1,1})for(float white:{0.f,80.f,200.f,-200.f,1000.f})
    for(int mode=0;mode<4;++mode) {
        const bool edge=mode>=2,conflict=mode==1 || mode==3;
        const float coverage=mode==2?.32f:mode==3?.41f:0.f;
        float kk[88]{};
        for(int j:{0,20,40}) {
            kk[j+3]=.08f;kk[j+4]=kk[j+9]=kk[j+14]=1.f;
            kk[j+16]=kk[j+19]=-1.f;kk[j+17]=kk[j+18]=1.f;
        }
        kk[7]=white;
        for(int j=60;j<68;++j)kk[j]=float(j&1?H:W);
        K k{kk};
        auto encode=[&](float x) {
            const f3 v=decisionPack(k,{x,.16f,1.f-x});
            const float n=white==0?255.f:1023.f;
            return f3{roundf(n*v.x)/n,roundf(n*v.y)/n,roundf(n*v.z)/n};
        };
        const f3 a=encode(mode==1?.62f:edge?.10f:.12f),b=encode(.10f);
        auto mark=[](float z){return (asU(.08f/z)&~63u)|32u;};
        std::vector<u32> da(W*H,mark(15.6f)),db=da;
        std::vector<float> ca(W*H*3),cb(ca.size());
        for(int i=0;i<W*H;++i) {
            ca[3*i]=a.x;ca[3*i+1]=a.y;ca[3*i+2]=a.z;
            cb[3*i]=b.x;cb[3*i+1]=b.y;cb[3*i+2]=b.z;
        }
        constexpr int X=8;
        da[Y*W+X]=mark(.58f);
        // In display RGB, 32% coverage has squared gap .131 and
        // 41% has gap .215. Filtering PQ before decoding shifts the
        // first gap above .16 and loses a supported background.
        if(edge) {
            const f3 tap=encode(.90f);
            float* c=cb.data()+3*(Y*W+X+3*side);
            c[0]=tap.x;c[1]=tap.y;c[2]=tap.z;
        }
        Src fresh{{W,H,ca.data()},{W,H,da.data()}},held{{W,H,cb.data()},{W,H,db.data()}};
        SrcCam F{&fresh,CA_,W,H,.08f,true,.6f},B{&held,CB_,W,H,.08f,true,.6f};
        std::vector<Seed> seeds(W*H/4);
        f2 t{(X+.5f)/W,(Y+.5f)/H},chosen[2]{};
        seeds[(Y/2)*(W/2)+X/2+side*2]={t.x+(4.f-coverage)*side/W,t.y,15.6f,1,0,1};
        f3 color{};float depth=0;
        bool ok=bracket(k,F,B,seeds,X,Y,t,.58f,color,depth,chosen);
        f3 shown=decision(k,color);
        const float red=edge?.1f+.8f*coverage*4.f/(8.f-coverage):.11f;
        bool valid=ok && fabsf(depth-15.6f)<.001f &&
            fabsf(shown.x-red)<.025f && fabsf(shown.z-(1.f-red))<.025f;
        if(conflict?ok:!valid) {
            ++errors;
            std::printf("side %d signal %.0f mode %d accepted %d z %.5f red %.4f\n",
                        side,white,mode,int(ok),depth,shown.x);
        }
        ++checks;
    }
    std::printf("AFW bracket HDR %d/%d passed\n",checks-errors,checks);
    return errors!=0;
}
