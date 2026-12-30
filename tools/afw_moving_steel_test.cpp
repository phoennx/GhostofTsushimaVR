// A moving curved blade can be under-sampled by the other eye. Check
// both paths at representative frame ages, depth slopes and eye poses.
// No recovery through another hand or an unsupported older silhouette.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;

// A bright edge falling gradually across three old samples can exceed
// the end-to-end limit. Keep a tighter bound near the tip and when
// neither seed saw the facet. Test both eye directions and PQ encodings.
static void testSteelFalloff(int& total,int& fail) {
    enum Mode { Standard, Facet, Oblique, Blind, End, Flat, WrongSide, MixedFirst,
                MixedSecond, MixedFresh, Occluded, TooNear, Low, Black, Kink,
                Rising, Inverted, Steep, NotFar, NoBlindSlope, BlindDrop,
                NoTipSlope, TipDrop, LowMargin, Tip, Count };
    constexpr int W=576,H=192,dw=W/4,dh=H/4;
    constexpr float nearM=.08f;
    std::vector<float> rgb(3*W*H);
    for(float white:{0.f,80.f,-80.f,200.f,-200.f,320.f,-320.f})for(float z:{.53f,.78f})
    for(int eye:{-1,1})for(int mode=0;mode<Count;++mode) {
        float values[88]{};
        for(int i=0;i<3;++i) {
            float* p=values+20*i;
            p[3]=nearM;p[4]=p[9]=p[14]=1.f;
            p[16]=-1;p[17]=1;p[18]=float(H)/W;p[19]=-p[18];
        }
        const float shift=eye*2.75f*2.f*z/W;
        values[0]=eye*.064f;values[20]=shift;
        values[60]=W;values[61]=H;values[64]=values[66]=dw;values[65]=values[67]=dh;
        values[75]=1;values[7]=white;
        K k{values};
        auto bits=[](float d,u32 tag){return (asU(nearM/d)&~63u)|tag;};
        std::vector<u32> da(dw*dh,bits(z,17)),db(dw*dh,bits(z,17));
        Src a{{W,H,rgb.data()},{dw,dh,da.data()}},b{{W,H,rgb.data()},{dw,dh,db.data()}};
        GripT grips{};grips.mask=3;
        SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
        B.g=&grips;
        B.jitter={.5f/dw,.5f/dh};
        afw_surface::Pair pair{};pair.tip[3]=3;pair.j[0].h[3]=20.f;
        auto& blade=pair.j[3];
        blade.f[3]=blade.q[3]=1.f;
        blade.f[2]=blade.h[2]=pair.tip[2]=-z;
        const bool end=mode==End || mode>=NoTipSlope;
        blade.f[1]=blade.h[1]=-.8f*(mode==Tip?.92f:end?.89f:.5f);
        pair.tip[1]=blade.f[1]+.8f;blade.h[0]=shift;
        SCfg cfg;cfg.material=&pair;cfg.worldColorFootprint=true;
        const int A=F.dx(.5f-.5f*values[0]/z)+dw*F.dy(.5f),C=B.dx(.5f)+dw*B.dy(.5f);
        const bool blind=mode==Blind || mode==NoBlindSlope || mode==BlindDrop;
        const bool both=mode==Blind || mode==BlindDrop || mode==WrongSide || mode==Oblique ||
                        (end && mode!=NoTipSlope);
        da[A]=bits(9.f,1);
        db[C+eye]=bits(mode==Flat || mode==WrongSide?z:z-.008f,mode==MixedFirst?21:17);
        da[A+eye]=bits(both?z-.008f:z,24);
        if(mode==MixedSecond)db[C+2*eye]=bits(z,21);
        if(mode==MixedFresh)da[A+2*eye]=bits(z,21);
        if(mode==Occluded)da[A-dw]=bits(z-.01f,33);
        if(mode==TooNear)db[C+dw]=bits(z-.01f,1);
        const float held=mode==Low?.649f:mode==Black?.66f:mode==Rising?.68f:.82f;
        const float inside=mode==Kink?.78f:mode==Inverted?.84f:mode==Rising?.76f:held-.08f;
        const bool narrow=mode==Blind || mode==End || mode==Tip || mode==NoTipSlope || mode==NoBlindSlope;
        const float drop=(mode==Steep?.20f:mode==LowMargin?.153f:(narrow || mode==Low)?.145f:.17f);
        const float second=mode==Standard?.69f:mode==Rising?.85f:held-drop;
        // The three bilinear footprints are distinct in the larger color buffer.
        for(int j=0;j<3;++j) {
            const float y=j==0?held:j==1?inside:second;
            const f3 c=decisionPack(k,{y,y,y});
            for(int u=-1;u<=0;++u)for(int v=-1;v<=0;++v) {
                const int i=3*(W/2+4*j*eye+u+(H/2+v)*W);
                rgb[i]=c.x;rgb[i+1]=c.y;rgb[i+2]=c.z;
            }
        }
        const bool far=mode!=NotFar;
        float depth=0;f2 uv{};f3 sampled{};
        const bool hit=sweepSteel(k,F,B,cfg,{.5f,.5f},decisionPack(k,{.2f,.2f,.2f}),
                                  far,blind,false,far?7.f:z,uv,depth,sampled);
        const bool want=mode<=End;
        const bool pass=hit==want && (!hit || (fabsf(depth-z)<.00001f && fabsf(uv.x-.5f)<.00001f &&
                   fabsf(uv.y-.5f)<.00001f && fabsf(decision(k,sampled).x-held)<.003f));
        if(!pass && fail<8)std::printf("falloff %d white%.1f z%.3f eye%d got%d want%d\n",
                                     mode,white,z,eye,hit,want);
        ++total;fail+=!pass;
    }
}

int main() {
    constexpr int W=192,H=128;
    constexpr float nearM=.08f;
    int total=0,fail=0;
    testSteelFalloff(total,fail);
    std::vector<float> cA(W*H*3,.51f),cB(W*H*3,.57f),alt(W*H*3,.57f);
    for(int i=0;i<W*H;i++)alt[3*i+2]=.66f;
    for(float z:{.27f,.41f,.78f})for(float dt:{13.9f,41.6f})for(int eye:{-1,1})
    for(int scale:{2,3,4})for(float jitter:{-.29f,.31f})for(int mode=0;mode<64;++mode) {
        const bool search=mode>=36 && mode<=43;
        const bool missing=search || mode>=44 || (mode==1 || mode==2 || (mode>=20 && mode<=26) || mode==35);
        const bool haze=mode==3 || mode==4 || mode==27;
        const int dw=W*scale/4,dh=H*scale/4;
        float values[88]{};
        for(int i=0;i<3;++i) {
            float* p=values+20*i;
            p[3]=nearM;p[4]=p[9]=p[14]=1.f;
            p[16]=-1;p[17]=1;p[18]=float(H)/W;p[19]=-p[18];
        }
        values[0]=.064f*eye;values[20]=-.0015f*eye;
        values[11]=jitter/dw;values[15]=-.13f/dh;
        values[31]=-jitter/dw;values[35]=.27f/dh;
        values[60]=W;values[61]=H;
        values[64]=values[66]=dw;values[65]=values[67]=dh;
        values[75]=1;
        K k{values};
        auto depthBits=[](float d,u32 tag){return (asU(nearM/d)&~63u)|tag;};
        std::vector<u32> da(dw*dh,depthBits(z,haze?24:17));
        std::vector<u32> db(dw*dh,depthBits(z,mode==21?19:17));
        Src a{{W,H,nullptr},{dw,dh,da.data()}},b{{W,H,nullptr},{dw,dh,db.data()}};
        GripT grips{};grips.mask=mode==17?1:3;
        SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
        B.g=&grips;
        F.jitter={values[11],values[15]};B.jitter={values[31],values[35]};
        afw_surface::Pair p{};p.tip[3]=3;
        p.j[0].h[3]=mode==10?51.f:dt;p.j[1].h[3]=mode==11?1:0;
        auto& blade=p.j[3];
        const float shift=eye*dt*(mode==8?.0008f:.00024f);
        blade.f[3]=mode==9?0:1;blade.q[3]=1;
        blade.f[2]=blade.h[2]=p.tip[2]=-z;
        blade.f[0]=mode==12?.05f:-.20f;
        blade.h[0]=blade.f[0]+shift;p.tip[0]=.30f;
        if(mode==13)blade.f[1]=blade.h[1]=p.tip[1]=.045f;
        if(mode==14)blade.q[0]=dt*.0004f;
        SCfg cfg;cfg.material=&p;cfg.worldColorFootprint=true;
        cfg.handsStill=mode==15;
        if(mode==16)cfg.material=nullptr;
        if(mode==18)cfg.disabled|=afw_live::WorldColorFootprint;
        if(mode==19)cfg.disabled|=afw_live::MovingWorld;
        if(mode==28)cfg.disabled|=afw_live::ThinWorld;
        if(mode==29)cfg.disabled|=afw_live::TransparentFresh;
        if(mode==30)cfg.worldColorFootprint=false;
        Cand f,h;
        f.ok=h.ok=true;f.sz=f.tz=z;h.sz=h.tz=z*(mode==26?1.15f:missing?1.04f:1.f);
        f.err=mode==4?.5f:.2f;f.fg=mode==31;h.fg=mode==27;
        const f2 target{.5f,.5f};
        f.su={.5f-.5f*values[0]/z,.5f};h.su={.5f-.5f*values[20]/z,.5f};
        const f2 expected{.5f+.5f*(shift-values[20])/z,.5f};
        const int fx=F.dx(f.su.x),fy=F.dy(f.su.y),hx=B.dx(expected.x),hy=B.dy(expected.y);
        if(mode==5)da[fy*dw+fx]=depthBits(z,1);
        if(mode==6)db[hy*dw+hx]=depthBits(z,49);
        if(mode==7)db[hy*dw+hx]=depthBits(z*1.025f,17);
        if(mode==20)da[fy*dw+fx]=depthBits(z-.05f,17);
        if(mode==21 || mode==32)db[hy*dw+hx+1]=depthBits(9.f,0);
        if(mode==22)da[fy*dw+fx+1]=depthBits(z,32);
        if(mode==23)da[fy*dw+fx]=depthBits(z,48);
        if(mode==24)std::fill(da.begin(),da.end(),depthBits(8.f,0));
        if(mode==25)db[B.dy(h.su.y)*dw+B.dx(h.su.x)]=depthBits(z,24);
        if(mode==33)db[hy*dw+hx+1]=depthBits(z,33);
        if(mode==34)db[hy*dw+hx+1]=db[hy*dw+hx-1]=depthBits(7.f,0);
        if(mode==2)da[fy*dw+fx]=depthBits(9.f,1);
        if(mode==35) {
            std::fill(da.begin(),da.end(),depthBits(8.f,0));
            da[fy*dw+fx-1]=depthBits(z,18);
        }
        if(search) {
            h.su={.12f,.5f};h.tz=8.f;
            db[B.dy(h.su.y)*dw+B.dx(h.su.x)]=depthBits(8.f,0);
            if(mode==37)db[hy*dw+hx]=depthBits(z,18);
            if(mode==38)blade.f[1]=blade.h[1]=p.tip[1]=.028f;
            if(mode==39)p.tip[0]=blade.f[0]+.02f;
            if(mode==40)da[fy*dw+fx+1]=depthBits(z,33);
            if(mode==41)db[hy*dw+hx]=depthBits(7.f,0);
            if(mode==42)std::fill(da.begin(),da.end(),depthBits(8.f,0));
            if(mode==43)da[fy*dw+fx]=depthBits(z-.05f,17);
        }
        // Partial held coverage. Reject wrong depth, RGB, or ownership.
        if(mode>=44 && mode<=55) {
            a.c.p=cA.data();b.c.p=mode==50?alt.data():cB.data();
            std::fill(db.begin(),db.end(),depthBits(z,mode==46?24:mode==55?23:21));
            if(mode==45 || mode==48 || mode==54) {
                std::fill(db.begin(),db.end(),depthBits(z,17));
                if(mode==45)db[hy*dw+hx]=depthBits(z,22);
                else db[(hy+1)*dw+hx]=depthBits(z,21);
                if(mode==48)db[hy*dw+hx-1]=depthBits(z,21);
            }
            if(mode==47)da[fy*dw+fx]=depthBits(z*1.025f,17);
            if(mode==49)da[fy*dw+fx]=depthBits(z,21);
            if(mode==51)da[fy*dw+fx-1]=depthBits(z,49);
            if(mode==52)db[hy*dw+hx-1]=depthBits(8.f,0);
            if(mode==53)std::fill(da.begin(),da.end(),depthBits(8.f,0));
        }
        // Partial fresh coverage. Require two independent current taps.
        if(mode>=56) {
            std::fill(da.begin(),da.end(),depthBits(8.f,0));
            if(mode!=58)da[fy*dw+fx]=depthBits(z,21);
            da[fy*dw+fx-1]=depthBits(z,mode==60?25:21);
            if(mode==57) {
                da[fy*dw+fx]=depthBits(8.f,0);
                da[fy*dw+fx+1]=depthBits(z,22);
            }
            if(mode==59)da[fy*dw+fx+1]=depthBits(z,48);
            if(mode==61)db[hy*dw+hx]=depthBits(z,18);
            if(mode==62)db[hy*dw+hx-1]=depthBits(8.f,0);
            if(mode==63)da[fy*dw+fx]=depthBits(z-.06f,17);
        }
        f2 uv{};float depth=0,weight=0;
        const bool hit=slideSteel(k,F,B,cfg,f,h,target,missing,uv,depth,weight,search);
        const bool want=mode==0 || mode==1 || mode==2 || (mode==3 && z<=.48f) || mode==32 || mode==35 ||
                        (mode==36 && z>=.35f) || mode==54 ||
                        ((mode==44 || mode==45 || mode==48 || mode==55 || mode==56 || mode==57) && z>=.35f);
        bool ok=hit==want;
        if(hit)ok=ok && fabsf(depth-z)<.00001f && fabsf(uv.x-expected.x)<.00001f &&
                  fabsf(uv.y-expected.y)<.00001f && fabsf(weight-(missing?1.f:haze?.70f:.875f))<.0001f;
        if(!ok && fail<8)printf("mode%d z%.3f age%.1f eye%d scale%d got%d want%d uv%.6f depth%.5f\n",
             mode,z,dt,eye,scale,hit,want,uv.x,depth);
        ++total;fail+=!ok;
        // One diagonal may be the only measured hit on the current
        // blade. Accept it only alongside a full old support patch.
        if(mode==1) {
            h.su={.12f,.5f};h.tz=8.f;
            for(int side:{-1,1})for(int row:{-1,1}) {
                const int a=fy*dw+fx,b=hy*dw+hx,d=row*dw+side;
                for(int test=0;test<21;++test) {
                    std::fill(da.begin(),da.end(),depthBits(8.f,0));
                    std::fill(db.begin(),db.end(),depthBits(z,17));
                    db[B.dy(h.su.y)*dw+B.dx(h.su.x)]=depthBits(8.f,0);
                    da[a+d]=depthBits(z,17);
                    if(test==1){da[a+d]=depthBits(8.f,0);da[a]=depthBits(z,16);}
                    if(test==2)db[b+d]=depthBits(7.f,0);
                    if(test==3)db[b+side]=depthBits(7.f,0);
                    if(test==4)db[b+d]=depthBits(z,19|32u);
                    if(test==5)db[b+d]=depthBits(z*1.12f,17);
                    if(test==6)da[a+d]=depthBits(z*1.12f,17);
                    if(test==7)da[a+d]=depthBits(z,24);
                    if(test==8)da[a-d]=depthBits(z,33);
                    if(test==9)da[a-d]=depthBits(z-.08f,1);
                    if(test==10)da[a+side]=depthBits(z-.08f,0);
                    if(test==11)da[a]=depthBits(z-.06f,16);
                    if(test==12)da[a]=depthBits(z-.06f,49);
                    if(test==13)da[a+d]=depthBits(z,1);
                    if(test==14)db[b]=depthBits(z,2);
                    if(test==15)da[a-d]=depthBits(z-.034f,18);
                    if(test==16)da[a-d]=depthBits(z-.034f,1);
                    if(test==17)da[a-d]=depthBits(z-.044f,18);
                    if(test==18)da[a+side]=depthBits(z-.034f,33);
                    if(test==19)da[a+side]=depthBits(z-.035f,17);
                    if(test==20)da[a]=depthBits(z-.034f,17);
                    float depthTest=0,weightTest=0;f2 uvTest{};
                    const bool actual=slideSteel(k,F,B,cfg,f,h,target,true,uvTest,depthTest,weightTest,true);
                    const bool expect=(test<=1 || test==15 || test==19) && z>=.35f;
                    const bool pass=actual==expect && (!actual || (fabsf(depthTest-z)<.00001f &&
                        fabsf(uvTest.x-expected.x)<.00001f && fabsf(uvTest.y-expected.y)<.00001f &&
                        fabsf(weightTest-1.f)<.00001f));
                    if(!pass && fail<8)std::printf("diagonal %d z%.3f age%.1f eye%d scale%d got%d want%d\n",
                            test,z,dt,eye,scale,actual,expect);
                    ++total;fail+=!pass;
                }
            }
        }


    }
    {
        constexpr int sw=768,sh=512;
        std::vector<float> ca(sw*sh*3,.22f),cb(sw*sh*3,.83f),dim(sw*sh*3,.23f);
        for(float white:{0.f,80.f,200.f,-320.f})for(float z:{.53f,.78f})for(int eye:{-1,1})for(int scale:{2,3,4})
        for(float jitter:{-.29f,.31f})for(int mode=0;mode<192;mode++) {
            const int dw=sw*scale/4,dh=sh*scale/4;
            float values[88]{};
            for(int i=0;i<3;i++) {
                float* p=values+20*i;
                p[3]=nearM;p[4]=p[9]=p[14]=1.f;
                p[16]=-1;p[17]=1;p[18]=float(sh)/sw;p[19]=-p[18];
            }
            values[0]=eye*.064f;values[20]=eye*.012f;
            values[60]=sw;values[61]=sh;values[64]=values[66]=dw;values[65]=values[67]=dh;
            values[75]=1;
            values[7]=white;
            K k{values};
            if(mode==0 || mode==151 || mode==176 || mode==181) {
                auto setGray=[&](std::vector<float>& data,float y) {
                    const f3 rgb=decisionPack(k,{y,y,y});
                    for(size_t j=0;j<data.size();j+=3) {
                        data[j]=rgb.x;data[j+1]=rgb.y;data[j+2]=rgb.z;
                    }
                };
                setGray(ca,mode>=176?.81f:mode==151?.78f:.22f);setGray(cb,.83f);
                setGray(dim,mode==176?.78f:mode==181?.88f:mode==151?.62f:.23f);
            }
            auto bits=[](float depth,u32 tag){return (asU(nearM/depth)&~63u)|tag;};
            std::vector<u32> da(dw*dh,bits(z,20)),db(dw*dh,bits(z,17));
            Src a{{sw,sh,mode==164?dim.data():ca.data()},{dw,dh,da.data()}},
                b{{sw,sh,(mode==25 || mode==175)?dim.data():cb.data()},{dw,dh,db.data()}};
            GripT grips{};grips.mask=mode==19?1:3;
            SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},Hc{&b,CB_,dw,dh,nearM,true,.6f};
            Hc.g=&grips;
            F.jitter={jitter/dw,-.13f/dh};Hc.jitter={-jitter/dw,.27f/dh};
            afw_surface::Pair p{};p.tip[3]=3;
            p.j[0].h[3]=mode==14?51.f:20.f;p.j[1].h[3]=mode==15?1.f:0.f;
            auto& blade=p.j[3];
            // The projected inner strip below the usual lower bound
            // still requires marked steel at both projected centers.
            const bool root=mode>=113;
            const bool mid=mode>=133;
            const bool lower=mode>=68 && mode<=83;
            const bool quick=mode>=89;
            const float motion=eye*(mode==2?1.35f:mode==3?4.65f:mode==4?0.f:mode==43?3.125f:mode==44?4.25f:quick?(mode==90?9.25f:mode==114?3.25f:mid?((mode==137 || mode==155)?2.75f:(mode==134 || mode==154)?4.25f:mode==156?4.75f:3.25f):6.25f):lower?3.25f:2.75f);
            const float shift=motion*2*z/sw;
            blade.f[3]=mode==16?0.f:1.f;blade.q[3]=1.f;
            blade.f[2]=blade.h[2]=p.tip[2]=-z;
            blade.f[1]=blade.h[1]=mode==17?-.10f:-.38f;
            p.tip[1]=.38f;blade.h[0]=shift;
            if(lower || quick) {
                // Lower facet. Its known depth lies behind the axis and
                // the next held depth gets closer toward the center.
                values[20]=shift;
                p.j[0].f[3]=mode==69?0.f:1.f;p.j[1].f[3]=mode==70?0.f:1.f;
                p.j[0].h[3]=mode==71?35.f:20.f;
                if(mode==72 || mode==73)p.j[mode-72].f[2]=-z;
                if(quick)p.j[0].h[3]=mode==91?35.f:32.f;
                if(mode==94)p.j[1].f[3]=0.f;
                if(mode==99)p.j[0].f[2]=-z;
                const float baseX=eye*(root?(mode==116?.009f:mode==128?-.006f:.006f):(mode==74 || mode==93)?-.012f:mode==112?.031f:(mode==92 || mode>=108)?.023f:.012f);
                p.tip[0]=blade.f[0]=baseX;blade.h[0]=baseX+shift;
                blade.f[1]=blade.h[1]=mode==75?-.132f:-.16f;
                p.tip[1]=.64f;
                if(quick) {
                    blade.f[1]=blade.h[1]=-.38f;p.tip[1]=.38f;
                    if(mode==107) {
                        blade.f[1]=blade.h[1]=-.16f;p.tip[1]=.64f;
                    }
                    if(mode==104) {
                        blade.f[0]=-.24f;p.tip[0]=.264f;blade.h[0]=blade.f[0]+shift;
                    }
                }
                p.tip[2]=blade.f[2]=blade.h[2]=-z+(mode==76?-.012f:.012f);
                if(root) {
                    blade.f[1]=blade.h[1]=mode==117?-.084f:-.12f;
                    p.tip[1]=.68f;
                    if(mode==118)p.j[0].h[3]=35.f;
                    if(mode==119)p.j[1].f[3]=0;
                    if(mode==120)p.j[0].f[2]=-z;
                    if(mode==129)blade.f[2]=blade.h[2]=p.tip[2]=-z-.012f;
                    if(mode==131)blade.f[2]=blade.h[2]=p.tip[2]=-z+.028f;
                }
                // Slow middle sweep. Vary projected distance, side,
                // wrist visibility, held slope and adjacent blockers.
                if(mid) {
                    blade.f[1]=blade.h[1]=mode==135?-.552f:mode==136?-.568f:-.40f;
                    p.tip[1]=blade.f[1]+.80f;
                    p.tip[0]=blade.f[0]=eye*(mode==138?.0085f:mode==139?-.006f:.006f);
                    blade.h[0]=blade.f[0]+shift;
                    if(mode==140)p.j[0].h[3]=35.f;
                    if(mode==141)p.j[1].f[3]=0;
                    if(mode==142)p.j[0].f[2]=-z;
                    if(mode==143)blade.f[2]=blade.h[2]=p.tip[2]=-z-.012f;
                    // Inclined seam. The measured depth lies behind the axis.
                    // Exercise both radius limits and both projected row limits.
                    if(mode>=151) {
                        p.tip[0]=blade.f[0]=eye*(mode==157?.0095f:mode==158?-.0085f:.0085f);
                        blade.h[0]=blade.f[0]+shift;
                        blade.f[2]=blade.h[2]=p.tip[2]=-z+(mode==152?.030f:mode==159?.032f:mode==160?.024f:.028f);
                        blade.f[1]=blade.h[1]=mode==161?-.232f:mode==162?-.568f:-.4f;
                        p.tip[1]=blade.f[1]+.80f;
                        if(mode==170)p.j[0].h[3]=35.f;
                        if(mode==171)p.j[1].f[3]=0;
                    }
                }
            }
            SCfg cfg;cfg.material=&p;cfg.worldColorFootprint=true;
            if(mode==18)cfg.handsStill=true;
            if(mode==20)cfg.disabled|=afw_live::MovingWorld;
            if(mode==21)cfg.disabled|=afw_live::ThinWorld;
            if(mode==22)cfg.disabled|=afw_live::TransparentFresh;
            if(mode==23)cfg.disabled|=afw_live::WorldColorFootprint;
            if(mode==24)cfg.worldColorFootprint=false;
            const f2 target{.5f,.5f};
            const f2 expected{.5f+.5f*(shift-values[20])/z,.5f};
            const int x=F.dx(.5f-.5f*values[0]/z),y=F.dy(.5f),u=Hc.dx(expected.x),v=Hc.dy(expected.y);
            const int A=x+dw*y,B=u+dw*v;
            if(mode==1)da[A]=bits(z,26);
            if(mode==5)da[A]=bits(z-.025f,20);
            if(mode==6)da[A]=bits(z,48);
            if(mode==7)da[A]=bits(5.f,17);
            if(mode==8)da[A+eye]=bits(z,48);
            if(mode==9)db[B]=bits(z,49);
            if(mode==10)db[B+eye]=bits(z,48);
            if(mode==11)db[B+eye]=bits(z-.017f,17);
            if(mode==12)db[B]=bits(z,31);
            if(mode==13){db[B]=bits(z,26);da[A]=bits(z,26);}
            if(mode==26)da[A+eye]=bits(z-.05f,17);
            if(mode==27)db[B]=bits(5.f,16);
            if(mode==28)db[B]=bits(z,1);
            if(mode==29)da[A]=bits(z,1);
            if(mode==30)da[A+eye]=bits(3.f,17);
            // A marked surface just inside the rim can be backed by
            // sky, but neither eye may contribute a nearer hand or ridge.
            const bool blind=lower || (quick && mode!=109 && mode!=115 && mode!=149 && mode!=153 && mode!=163) || (mode>=32 && mode<=43) || (mode>=55 && mode<=61);
            const bool far=blind || mode==44 || mode==45 || mode==46;
            if(mode>=32 && mode<=42)da[A]=bits(9.f,1);
            if(mode==33)da[A+2*eye]=bits(9.f,1);
            if(mode==34)da[A+2*eye]=bits(z,49);
            if(mode==35)db[B+2*eye]=bits(z,49);
            if(mode==36)db[B]=bits(z,25);
            if(mode==37)da[A]=bits(z+.25f,1);
            if(mode==38)da[A+eye]=bits(z-.02f,17);
            if(mode==39)db[B+2*eye]=bits(z-.05f,17);
            if(mode==40)da[A+2*eye]=bits(z+.05f,17);
            if(mode==41)da[A]=bits(z-.01f,1);
            if(mode==42)db[B]=bits(z,18);
            if(mode==45)db[B]=bits(z,26);
            if(mode==46)da[A+eye]=bits(z-.026f,17);
            if(mode==47)db[B+eye]=bits(z-.022f,17);
            if(mode==48)da[A]=bits(z-.020f,20);
            if(mode==49)da[A]=bits(z+.043f,20);
            if(mode==50)da[A+eye]=bits(z+.045f,17);
            if(mode==53 || mode==54){
                da[A+eye]=bits(z-.023f,17);
                db[B+eye]=bits(z-.012f,17);
                da[A]=bits(z-(mode==53?.014f:.025f),17);
            }
            if(mode==55)db[B-eye]=bits(z,49);
            if(mode==56)da[A+dw]=bits(z,49);
            if(mode==57)db[B-dw]=bits(z,33);
            if(mode==58)da[A+eye-dw]=bits(z-.006f,2);
            if(mode==59)da[A-eye+dw]=bits(z-.05f,18);
            if(mode==60)db[B+eye+dw]=bits(z-.01f,2);
            if(mode==61)db[B-eye-dw]=bits(z-.06f,17);
            if(mode==62)p.j[0].h[3]=0;
            if(mode==63)blade.q[1]=.02f;
            if(mode==64)blade.h[0]=.04f;
            if(mode==65)cfg.material=nullptr;
            if(mode==66)blade.f[1]=blade.h[1]=p.tip[1];
            if(lower || quick) {
                da[A]=mode==83?bits(z,17):bits(7.f,3);
                db[B+eye]=bits(z-(mode==77?.002f:.006f),mode==78?21:17);
                da[A+eye]=bits(z-.011f,mode==79?49:19);
                if(mode==80)db[B]=bits(z,20);
                if(mode==81)da[A+dw]=bits(z-.011f,1);
                if(mode==82)db[B-dw]=bits(z,49);
            }
            // Preserve the original mixed-glint guards as negative controls.
            if(mode==84)db[B]=bits(z,25);
            if(mode==85)db[B]=bits(z,24);
            if(mode==86 || mode==87 || mode==88)db[B]=bits(z,20);
            if(mode==87)db[B+eye]=bits(z-.006f,17);
            if(mode==88)da[A+eye]=bits(z-.006f,17);
            if(mode==95)db[B+eye]=bits(z-.001f,17);
            if(mode==96)db[B]=bits(z,20);
            if(mode==97)da[A]=bits(z,17);
            if(mode==98)db[B+eye]=bits(z-.001f,1);
            if(mode==100)da[A+eye]=bits(z-.005f,33);
            if(mode==101)db[B+dw+eye]=bits(z,49);
            if(mode==102)da[A-dw]=bits(z-.007f,4);
            if(mode==103)db[B-dw-eye]=bits(z-.045f,17);
            if(mode==105)da[A]=bits(z+.3f,4);
            if(mode==106)da[A+eye]=bits(z-.05f,17);
            if(mode>=108 && !root) {
                // The extra outer strip requires both center depths,
                // bright fresh steel, and an actual world miss.
                da[A]=bits(z,mode==110?24:17);
                if(mode!=111)a.c=b.c;
            }
            if(root) {
                da[A]=bits(z,17);
                if(mode==121)da[A]=bits(z,24);
                if(mode==122)da[A]=bits(z,16|32);
                if(mode==123)da[A]=bits(7.f,3);
                if(mode==124)db[B+eye]=bits(z-.001f,17);
                if(mode==125)db[B+eye]=bits(z,17);
                if(mode==126)db[B+dw]=bits(z,33);
                if(mode==127)da[A-dw]=bits(z-.007f,2);
                if(mode==130)db[B]=bits(z,21);
                if(mode==132)da[A+eye]=bits(z,0);
                if(mode==144)db[B+eye]=bits(z-.001f,17);
                if(mode==145)db[B+dw]=bits(z,33);
                if(mode==146)da[A+eye]=bits(z,0);
                if(mode==147)db[B]=bits(z,21);
                if(mode==148)da[A-dw]=bits(z-.007f,1);
                if(mode==150)da[A]=bits(7.f,3);
                // Permit mixed held steel only with clean fresh steel,
                // two bright inner witnesses and no nearer blocker.
                if(mode>=151)db[B]=bits(z,mode==152?17:28);
                if(mode==165)da[A]=bits(z,20);
                if(mode==166)da[A]=bits(z,3);
                if(mode==167)da[A+eye]=bits(z-.011f,20);
                if(mode==168)db[B+eye]=bits(z-.006f,20);
                if(mode==169)da[A+eye]=bits(z-.002f,17);
                if(mode==172)db[B+eye]=bits(z-.002f,17);
                if(mode==173)da[A-dw]=bits(z-.007f,1);
                if(mode==174)db[B+dw]=bits(z,33);
                // One shallow fresh haze mark needs a clear old center,
                // two clean slopes and matching light in both eyes.
                if(mode>=176) {
                    db[B]=bits(z,mode==182?21:mode==183?19:17);
                    da[A]=bits(z,mode==184?24:20+(mode-176)%4);
                    if(mode==180 || mode==181)a.c.p=dim.data();
                    if(mode==185)db[B+eye]=bits(z-.006f,21);
                    if(mode==186)da[A+eye]=bits(z-.011f,21);
                    if(mode==187)db[B+eye]=bits(z,17);
                    if(mode==188)da[A+eye]=bits(z,17);
                    if(mode==189)db[B+dw]=bits(z,33);
                    if(mode==190)da[A-dw]=bits(z-.007f,1);
                    if(mode==191)da[A]=bits(z,28);
                }
            }
            const float y0=mode==31?.72f:mode==67?.61f:.22f;
            const float limit=mode==153?z+.030f:mode==163?z+.042f:mode==51?z-.027f:mode==52?z+.027f:far?7.f:z;
            float depth=0;f2 uv{};f3 sampled{};
            const bool actual=sweepSteel(k,F,Hc,cfg,target,decisionPack(k,{y0,y0,y0}),
                      far,blind,mode==67,limit,uv,depth,sampled,mid);
            const bool expectedHit=mode<=1 || mode==32 || mode==44 || mode==53 || mode==68 || mode==83 ||
                    mode==85 || mode==87 || mode==88 || mode==89 || mode==97 || mode==107 || mode==108 ||
                    mode==113 || mode==114 || mode==115 || mode==125 ||
                    mode==133 || mode==134 || mode==135 || mode==150 ||
                    mode==151 || mode==152 || mode==153 || mode==154 || (mode>=176 && mode<=179);
            const bool pass=actual==expectedHit && (!actual || (fabsf(depth-z)<.00001f &&
                  fabsf(uv.x-expected.x)<.00001f && fabsf(uv.y-expected.y)<.00001f &&
                  fabsf(decision(k,sampled).x-.83f)<.003f));
            if(!pass && fail<8)std::printf("sweep %d z%.3f eye%d scale%d got%d\n",mode,z,eye,scale,actual);
            ++total;fail+=!pass;
            if(mode==89) {
                // A fast return stroke can have its support on the
                // opposite side of the two measured center taps.
                enum Return { Clear, Shallow, Edge, Root, Tip, Near, Far,
                              Faint, Mixed, Fresh, Old, FreshSlope, OldSlope,
                              Blocked, Hand, Backdrop, Count };
                for(int test=0;test<Count;++test) {
                    const float fraction=test==Root?.28f:test==Tip?.72f:.50f;
                    blade.f[1]=blade.h[1]=-.8f*fraction;
                    p.tip[1]=blade.f[1]+.8f;
                    blade.f[0]=p.tip[0]=-eye*(test==Edge?.009f:.006f);
                    blade.h[0]=blade.f[0]+shift;
                    da[A]=bits(z+(test==Near?-.009f:test==Far?.009f:test==Shallow?.006f:0.f),
                               test==Mixed?18:17);
                    db[B]=bits(z,17);
                    da[A-eye]=bits(z-(test==FreshSlope?.003f:.011f),test==Fresh?21:17);
                    db[B-eye]=bits(z-(test==OldSlope?.003f:.006f),test==Old?21:17);
                    da[A-dw]=test==Blocked?bits(z-.007f,1):bits(z,17);
                    db[B+dw]=bits(z,test==Hand?33:17);
                    a.c.p=test==Faint?ca.data():cb.data();
                    float range=0;f2 at{};f3 own{};
                    const bool hit=sweepSteel(k,F,Hc,cfg,target,decisionPack(k,{y0,y0,y0}),
                                              test==Backdrop,false,false,z,at,range,own);
                    const bool accept=test==Clear || test==Shallow;
                    const bool ok=hit==accept && (!hit || (fabsf(range-z)<.00001f &&
                            fabsf(at.x-expected.x)<.00001f && fabsf(at.y-expected.y)<.00001f &&
                            fabsf(decision(k,own).x-.83f)<.003f));
                    if(!ok && fail<8)std::printf("return %d z%.3f eye%d scale%d got%d want%d\n",
                                                test,z,eye,scale,hit,accept);
                    ++total;fail+=!ok;
                }
            }
            if(mode==117) {
                // Keep the original guard at 10.5 percent for a flat
                // blade. A sloping facet can measure farther along it.
                for(int test=0;test<14;++test) {
                    const float rootY=test==0?.115f:test==1?.105f:test==2?.099f:
                                      test==3?.109f:test==12?.125f:.115f;
                    const float lean=(test==1 || test==2)?.5f:0.f;
                    const float dz=test==2?.021f:.012f;
                    blade.f[1]=blade.h[1]=-.8f*rootY;
                    p.tip[1]=blade.f[1]+.8f;
                    blade.f[2]=blade.h[2]=-z+dz+rootY*lean;
                    p.tip[2]=blade.f[2]-lean;
                    blade.f[0]=p.tip[0]=eye*(test==13?.009f:.006f);
                    blade.h[0]=blade.f[0]+shift;
                    da[A]=bits(z,(test==4 || test==12)?18:test==5?20:test==6?49:17);
                    db[B]=bits(z,test==7?18:test==8?19:17);
                    db[B+eye]=bits(test==9?z-.001f:z-.006f,17);
                    db[B+dw]=bits(z,test==10?33:17);
                    da[A+dw]=test==11?bits(z-.007f,1):bits(z,17);
                    float range=0;f2 at{};f3 own{};
                    const bool hit=sweepSteel(k,F,Hc,cfg,target,decisionPack(k,{y0,y0,y0}),
                                              far,blind,false,limit,at,range,own,mid);
                    const bool accept=test==0 || test==1 || test==12;
                    const bool ok=hit==accept && (!hit || (fabsf(range-z)<.00001f &&
                            fabsf(at.x-expected.x)<.00001f && fabsf(at.y-expected.y)<.00001f &&
                            fabsf(decision(k,own).x-.83f)<.003f));
                    if(!ok && fail<8)std::printf("root %d z%.3f eye%d scale%d got%d want%d\n",
                                                test,z,eye,scale,hit,accept);
                    ++total;fail+=!ok;
                }
            }
        }
    }

    printf("AFW moving blade support %d/%d cases passed\n",total-fail,total);
    return fail!=0;
}
