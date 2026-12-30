// Camera-relative pitch can move close collar lighting independently
// of the arm. Verify the projected axis under rotated views and check
// static, opaque, unsupported and non-pitch controls.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int W=32;
    float kk[88]{};
    for(int i=60;i<68;++i)kk[i]=W;
    kk[70]=kk[75]=kk[78]=1;
    K k{kk};
    std::vector<u32> da(W*W),db(W*W);
    Src a{{},{W,W,da.data()}},b{{},{W,W,db.data()}};
    GripT grips{};grips.mask=3;
    SrcCam F{&a,CA_,W,W,.1f,true,.6f},H{&b,CB_,W,W,.1f,true,.6f};
    int total=0,errors=0;
    for(float yaw:{-1.57f,.0f,.83f})for(float z:{.105f,.12f,.14f,.16f,.18f,.22f})
    for(float hz:{60.f,72.f,90.f,120.f})for(float rate:{-30.f,-23.f,-12.f,0.f,16.f,19.f,24.f,30.f})
    for(int mode=0;mode<9;++mode) {
        for(int j=0;j<3;++j) {
            float* v=kk+20*j;
            v[3]=.1f;v[4]=cosf(yaw);v[5]=-.8f*sinf(yaw);v[6]=.6f*sinf(yaw);
            v[9]=.6f;v[10]=.8f;
            v[12]=-sinf(yaw);v[13]=-.8f*cosf(yaw);v[14]=.6f*cosf(yaw);
            v[16]=v[19]=-1;v[17]=v[18]=1;
        }
        H.g=mode==7?nullptr:&grips;
        const f3 center=rotR(k,CA_,{0,0,-z});
        afw_surface::Pair pair{};
        for(int j:{0,1,2,4,5}) {
            auto& s=pair.j[j];s.q[3]=s.f[3]=1;
            s.f[0]=s.h[0]=center.x+(j==2?0.f:j==0||j==4?-.33f:.33f);
            s.f[1]=s.h[1]=center.y+(j>3?.05f:0.f);
            s.f[2]=s.h[2]=center.z;
        }
        pair.j[0].h[3]=1000.f/hz;
        pair.j[1].h[3]=mode==6?1.f:0.f;pair.tip[3]=1;
        const float halfAngle=rate*.00872664626f/hz;
        const f3 local=mode==4?f3{0,1,0}:mode==5?f3{0,0,1}:f3{1,0,0};
        const f3 omega=rotR(k,CA_,local)*sinf(halfAngle);
        auto* q=pair.j[2].q;
        q[0]=omega.x;q[1]=omega.y;q[2]=omega.z;q[3]=cosf(halfAngle);
        const u32 d=asU(.1f/z)&~63u;
        std::fill(da.begin(),da.end(),d|(mode==1||mode==3?48u:49u));
        std::fill(db.begin(),db.end(),d|(mode==2||mode==3?48u:49u));
        Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=mode==8?.5f:0.f;
        f2 uv{};float strength=0;
        const bool ok=lighting(k,F,H,c,pair,false,false,uv,strength);
        auto smooth=[](float x) {x=sat(x);return x*x*(3.f-2.f*x);};
        const float speed=hz*sinf(halfAngle);
        const float turn=smooth((speed*speed-.0196f)/(.0529f-.0196f));
        const float close=1.f-smooth((z-.12f)/.06f);
        const float expected=mode==3?1.f:(mode<3||mode==8)?.8f*(1.f-.92f*turn*close):.8f;
        if(!ok || fabsf(strength-expected)>.0001f) {
            if(++errors<=10)std::printf("yaw %.2f z %.3f hz %.1f speed %.1f mode %d ok %d got %.4f expected %.4f\n",
                yaw,z,hz,rate,mode,int(ok),strength,expected);
        }
        ++total;
    }
    std::printf("AFW camera-relative collar pitch %d/%d cases passed\n",total-errors,total);
    return errors!=0;
}
