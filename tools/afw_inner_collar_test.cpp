// Measured #258328, XR 27260, right eye. Two clipped collar sites:
// (2048,1616) Y219 -> 56 and (2045,1623) Y187 -> 50. Replay the
// color-coordinate decision only. These packed guide words include
// motion and coverage. The source depth solve remains read-only.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstring>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int W=2696,T=2880,DW=1800,DH=1920;
    const float camera[]={
        -0.0342178121f,1.70000005f,-0.007606484f,0.100000001f,
        0.971337974f,0.221288741f,-0.0867976397f,0.0f,
        1.49011612e-08f,0.36515218f,0.93094784f,2.95042992e-05f,
        0.237702623f,-0.904264987f,0.354686141f,2.76565552e-05f,
        -1.5398649f,1.22393882f,1.07161844f,-1.55586743f,
        0.0263455659f,1.70000017f,0.00760648493f,0.100000001f,
        0.971337974f,0.221288741f,-0.0867976397f,0.0f,
        1.49011612e-08f,0.36515218f,0.93094784f,-0.000206589699f,
        0.237702623f,-0.904264987f,0.354686141f,0.000193685293f,
        -1.22393882f,1.5398649f,1.07161844f,-1.55586743f,
        0.0279478133f,1.70000005f,0.007606484f,0.100000001f,
        0.971337974f,0.221288741f,-0.0867976397f,0.0f,
        1.49011612e-08f,0.36515218f,0.93094784f,0.0f,
        0.237702623f,-0.904264987f,0.354686141f,0.0f,
        -1.22393882f,1.5398649f,1.07161844f,-1.55586743f,
        2696.0f,2880.0f,1800.0f,1920.0f,
        1800.0f,1920.0f,1800.0f,1920.0f,
        0.0299999993f,0.0f,1.0f,128.0f,
        0.0f,1.20000005f,-1.14999998f,1.0f,
        1.0f,0.0f,2.0f,7.0f,
        4.0f,1.10000002f,0.0f,2.0f,
        0.533333361f,1.60000002f,0.119999997f,10.0f
    };
    const float pose[]={
        -1.49011612e-08f,2.38418579e-07f,2.08616257e-07f,1.0f,
        -0.179757744f,1.57474685f,-0.510962605f,1.0f,
        -0.181083158f,1.57474697f,-0.510995448f,13.9989996f,
        6.51925713e-09f,-1.35973082e-07f,1.00349993e-07f,1.0f,
        0.338930637f,1.43329847f,-0.319957703f,1.0f,
        0.337820649f,1.43329859f,-0.319764137f,0.0f,
        -0.000125959516f,6.61984086e-06f,-2.58306973e-05f,1.0f,
        -0.0384442918f,1.31723642f,0.159963876f,1.0f,
        -0.0398828983f,1.31723654f,0.160038784f,0.0f,
        5.96046448e-08f,6.64591789e-06f,-5.58793545e-09f,1.0f,
        -0.0698175952f,1.16186619f,-0.054778643f,0.0f,
        -0.0711430162f,1.16186631f,-0.0548114665f,1.0f,
        3.08007002e-05f,-5.11407852e-05f,-9.72598791e-05f,1.0f,
        -0.200849295f,1.5268544f,-0.275194734f,1.0f,
        -0.202174723f,1.52684414f,-0.275227547f,0.0f,
        0.000422440527f,4.6376379e-05f,-0.000364808395f,0.99999994f,
        0.280453444f,1.41074538f,-0.0874367505f,1.0f,
        0.279343486f,1.4105916f,-0.0872432068f,0.0f,
        0.0865698904f,1.24921095f,-0.246745199f,1.0f
    };
    struct Site {
        int x,y;
        float fx,fy,fsz,ftz,ferr,hx,hy,hsz,htz,herr,u,v;
        u32 fresh,held[5];
    };
    const Site sites[]={
        {2048,1616,
         2693.36597f,1616.5f,0.184654295f,0.18465434f,1.40060997f,2050.45239f,1615.8717f,0.18471542f,0.184679553f,0.000235138737f,2049.12573f,1616.40918f,
         0x3f0aa330u,{0x3f0a8ef1u,0x3f0a8671u,0x3f0a9771u,0x3f0a7531u,0x3f0aa8b1u}},
        {2045,1623,
         2692.82129f,1623.5f,0.184079871f,0.184079871f,0.0f,2047.45801f,1622.86902f,0.184148386f,0.184112459f,0.0010234667f,2046.12915f,1623.40735f,
         0x3f0b11f0u,{0x3f0afb71u,0x3f0af1f1u,0x3f0b04b1u,0x3f0ae2b1u,0x3f0b1431u}}
    };
    std::vector<u32> da(DW*DH),db(DW*DH);
    Src a{{},{DW,DH,da.data()}},b{{},{DW,DH,db.data()}};
    int total=0,errors=0;
    for(int point=0;point<2;++point)for(int mode=0;mode<(point?1:29);++mode) {
        const Site& s=sites[point];
        float kk[88];
        std::memcpy(kk,camera,sizeof(kk));
        K k{kk};
        afw_surface::Pair pair{};
        static_assert(sizeof(pair)==sizeof(pose));
        std::memcpy(&pair,pose,sizeof(pair));
        GripT grip{};grip.mask=3;
        SrcCam F{&a,CA_,DW,DH,.1f,true,.6f},H{&b,CB_,DW,DH,.1f,true,.6f};
        F.g=H.g=&grip;
        F.jitter={kk[11],kk[15]};H.jitter={kk[31],kk[35]};
        Cand f{},h{};
        f.have=f.ok=f.fg=h.have=h.ok=h.fg=true;
        f.su={s.fx/W,s.fy/T};f.sz=s.fsz;f.tz=s.ftz;f.err=s.ferr;
        h.su={s.hx/W,s.hy/T};h.sz=s.hsz;h.tz=s.htz;h.err=s.herr;
        const f2 target{(s.x+.5f)/W,(s.y+.5f)/T};
        const int center=H.dy(s.v/T)*DW+H.dx(s.u/W);
        const int tap[]={0,-1,1,-DW,DW};
        for(int i=0;i<5;++i)db[center+tap[i]]=s.held[i];
        bool confirmed=true,still=false;
        u32 tag=s.fresh;
        // 1.62 crosses the former opaque limit. Other gates must still
        // veto it, including each individual held depth and marker.
        if(mode)f.err=1.62f;
        switch(mode) {
        case 2:tag|=1u;break;
        case 3:confirmed=false;break;
        case 4:still=true;break;
        case 5:f.err=2.26f;break;
        case 6:f.su.x=.98f;break;
        case 7:tag&=~16u;break;
        case 8:tag|=2u;break;
        case 9:pair.j[0].h[3]=17.1f;break;
        case 10:pair.j[3].f[3]=1;break;
        case 11:pair.j[2].f[3]=0;break;
        case 12:pair.j[1].h[3]=1;break;
        case 13:pair.tip[3]=0;break;
        case 14:grip.mask=1;break;
        case 15:kk[20]+=.002f;break;
        case 16:kk[32]+=.001f;break;
        case 17:pair.j[2].q[0]=.001f;break;
        case 18:db[center]&=~16u;break;
        case 19:db[center]=(asU(.1f/.2f)&~63u)|49u;break;
        case 20:pair.j[3].h[3]=0;break;
        }
        if(mode>=21 && mode<=24)db[center+tap[mode-20]]&=~16u;
        if(mode>=25)db[center+tap[mode-24]]=(asU(.1f/.2f)&~63u)|49u;
        da[F.dy(f.su.y)*DW+F.dx(f.su.x)]=tag;
        f2 uv{};float strength=0;
        const bool ok=lighting(k,F,H,f,pair,still,false,uv,strength,
                               confirmed,nullptr,nullptr,nullptr,true,&h,nullptr,false,target);
        const bool tracked=ok && fabsf(uv.x*W-s.u)<.01f && fabsf(uv.y*T-s.v)<.01f &&
                           fabsf(strength-.975f)<.001f;
        if(mode<3 ? !tracked : ok) {
            ++errors;
            std::printf("point %d,%d mode %d ok %d uv %.4f %.4f strength %.6f\n",
                         s.x,s.y,mode,int(ok),uv.x*W,uv.y*T,strength);
        }
        ++total;
    }
    std::printf("AFW inner collar %d/%d cases passed\n",total-errors,total);
    return errors!=0;
}
