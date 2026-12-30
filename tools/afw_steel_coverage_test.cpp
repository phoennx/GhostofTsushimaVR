// Retain held-eye edge coverage only where a stationary tracked blade
// crosses a background ray. Verify both eye orders, four neighbors,
// three guide sizes and rejection of unrelated, stale or changing rays.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
// Independently encode neutral sRGB fixtures as 10-bit ST 2084.
static float sample(float v,float white) {
    if(fabsf(white)<40.f)return v;
    double y=v<=.04045?double(v)/12.92:pow((v+.055)/1.055,2.4);
    double p=pow(y*std::abs(white)/10000.,2610./16384.);
    return float(round(1023.*pow((3424./4096.+2413./128.*p)/(1.+2392./128.*p),2523./32.))/1023.);
}
// The threshold fixture is defined in display levels. Decode its
// quantized neutral inputs independently before predicting the ramp.
static double level(float code,float white) {
    if(fabsf(white)<40.f)return code;
    const double p=pow(double(code),32./2523.);
    const double y=10000.*pow(std::max(0.,(p-3424./4096.)/(2413./128.-2392./128.*p)),16384./2610.)/std::abs(white);
    return y<=.0031308?12.92*y:1.055*pow(y,1./2.4)-.055;
}
int main() {
    constexpr int W=120,H=72,x=W/2,y=H/2;
    int failed=0,count=0;
    for(int scale:{6,4,3}) for(int side:{1,-1}) for(int q=0;q<4;++q) for(int scene=0;scene<64;++scene)
    for(float signal : {11.11f,41.f,200.f,1000.f,-41.f,-200.f,-1000.f}) {
        // Reuse the sky, missing support, depth, motion and hero
        // controls with signed offsets from the chord in both eyes.
        constexpr int rimCases[]={21,21,21,28,22,23,25,26};
        const int mode=scene<44?scene:scene<52?rimCases[scene-44]:
            scene==56?28:scene==57?27:21;
        if(mode==7 && fabsf(signal)<40.f)continue;
        const int dw=W*scale/6,dh=H*scale/6;
        float k[88]{};
        constexpr float nearM=.08f,z=.50f;
        for(int c=0;c<3;c++) {
            float* r=k+c*20;r[3]=nearM;r[4]=r[9]=r[14]=1;
            r[0]=c==0?.064f*side:0.f;
            r[16]=-1;r[17]=1;r[18]=float(H)/W;r[19]=-r[18];
        }
        k[60]=W;k[61]=H;k[62]=1.f/W;k[63]=1.f/H;
        k[64]=k[66]=dw;k[65]=k[67]=dh;
        k[7]=signal;
        k[11]=side*.28f/dw;k[15]=-.14f/dh;
        k[31]=(scale==6?0.f:.15f)/dw;k[35]=(scale==6?0.f:.2f)/dh;
        if(mode==16 || mode==27)k[20]=.0001f;
        if(mode==17){k[31]=-.39f/dw;k[35]=-.42f/dh;}
        k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;k[83]=1;k[84]=.53f;
        const int px=int(floorf((x+.5f)*dw/W+k[31]*dw)),py=int(floorf((y+.5f)*dh/H+k[35]*dh));
        const int ax=px+(q<2?(q?-2:2):0),ay=py+(q>=2?(q==2?2:-2):0);
        auto bits=[](float d,u32 b){return (asU(nearM/d)&~63u)|b;};
        std::vector<u32> da(dw*dh,bits(z,mode==4 || mode==25?23:7)),db(dw*dh,bits(10.f,7));
        // Use a mixed finite/sky tile, an all-sky background, and a
        // distant finite background. Only a matching depth can support steel.
        if(mode>=21)std::fill(db.begin(),db.end(),mode==32?bits(150.f,7):0u);
        if(mode!=1 && mode!=22)db[ay*dw+ax]=bits(mode==2 || mode==23?.39f:z,
            mode==3 || mode==24?23:mode==5 || mode==26?39:7);
        // Expose a background strip to the fresh camera where the
        // held background projects. Its own near ray still hits steel.
        if(mode==15) {
            const int cx=int(floorf(((x+.5f)/W-.5f*k[0]/10.f+k[11])*dw));
            const int cy=int(floorf(((y+.5f)/H+k[15])*dh));
            for(int j=cy-1;j<=cy+1;++j)for(int i=cx-2;i<=cx+2;++i)da[j*dw+i]=bits(20.f,7);
        }
        if(mode==20)db[(py+1)*dw+px+1]=0;
        // Both centers land on a steep blade at different depths.
        if(scene>=52) {
            const float ratio=scene==53?1.035f:scene==54?1.044f:scene==55?1.020f:1.028f;
            std::fill(da.begin(),da.end(),bits(z,scene==59?17:7));
            std::fill(db.begin(),db.end(),bits(z*ratio,scene==60?7:1));
            if(scene==61)db[ay*dw+ax]=bits(.4f,1);
            if(scene==63)db[ay*dw+ax]=bits(z,33);
        }
        const float fresh=mode==9 || mode==31?.19f:mode==19 || mode==35?.1f+64.f/255.f:
                          mode==29?.9f:mode==30?.05f:mode>=40?.30f:mode>=34?.25f:.8f;
        std::vector<float> a(W*H*3,sample(fresh,signal)),b(W*H*3,sample(mode>=40?.30f+(mode==40?16.f:mode==41?22.f:mode==42?28.f:43.f)/255.f:
                              mode==29?.5f:mode>=34 && mode!=35?.73f:.1f,signal));
        // Check all directions on the display grid as the guide size changes.
        if((mode>=35 && mode<=38)||mode==43) {
            const int offset=q==0?1:q==1?-1:q==2?W:-W;
            const float tap=mode==43?.30f+16.f/255.f:mode==37?.46f:mode==38?.73f-40.f/255.f:fresh;
            for(int ch=0;ch<3;++ch)b[3*(y*W+x+offset)+ch]=sample(tap,signal);
        }
        Src A{{W,H,a.data()},{dw,dh,da.data()}},B{{W,H,b.data()},{dw,dh,db.data()}};
        GripT grips{};grips.mask=3;grips.q[0][3]=grips.q[1][3]=1;grips.reach=1.2f;
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=11.11f;
        auto& j=p.j[3];j.f[3]=j.q[3]=1;j.f[2]=j.h[2]=p.tip[2]=-z;
        j.f[0]=j.h[0]=-.25f;p.tip[0]=.25f;
        j.f[1]=j.h[1]=p.tip[1]=mode==6 || mode==33?.08f:0.f;
        if(scene>=44 && scene<52) {
            const float offset=scene==45?.040f:scene==46?.044f:.036f;
            j.f[1]=j.h[1]=p.tip[1]=-z/W+side*offset;
        }
        if(scene==62)j.q[1]=.0005f;
        if(scene==58)j.f[1]=j.h[1]=p.tip[1]=.036f*side-z/W;
        if(mode==8 || mode==28 || mode==39)j.h[0]+=.001f;
        if(mode==18)j.q[1]=.0005f;
        if(mode==10)j.f[3]=0;
        SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;cfg.ownership=8;
        if(mode==11)cfg.disabled|=afw_live::WorldColorFootprint;
        if(mode==12)cfg.disabled|=afw_live::MovingWorld;
        if(mode==13)cfg.disabled|=afw_live::ThinWorld;
        cfg.handsStill=mode!=14;
        cfg.material=&p;cfg.surfaceAgeMs=p.j[0].h[3];cfg.early=.5f;g_trComp=1;
        Out out;SStats stats;PixelProbe probe{x,y,1,1,1};
        warpS(k,A,B,true,true,cfg,out,stats,nullptr,0,&grips,&probe);
        const int i=y*W+x;
        const auto& e=probe.samples[0];
        // Full glint, intermediate relative and absolute ramps, and
        // a bright background retaining the ordinary coverage response.
        const bool glint=mode==0 || mode==7 || mode==17 || mode==20 || mode==21 || mode==32;
        float wanted=glint?.1328125f:mode==19?.10954463f:mode==35?.25271411f:
                           mode==29?.625f:mode==34?.70f:fresh;
        if(mode==38) {
            const double start=level(sample(.25f,signal),signal);
            const double held=level(sample(.73f,signal),signal);
            const double neighbor=level(sample(.73f-40.f/255.f,signal),signal);
            const double u=std::clamp(((held-neighbor)*255.-24.)/32.,0.,1.);
            wanted=float(start+(held-start)*.9375*(1.-u*u*(3.-2.*u)));
        }
        // Uniform dark gaps start, midpoint and end. A fourth case
        // has a nearby color right at the onset and must stay fresh.
        if(mode>=40 && mode<=42) {
            const double start=level(sample(fresh,signal),signal);
            const double held=level(sample(fresh+(mode==40?16.f:mode==41?22.f:28.f)/255.f,signal),signal);
            const double u=std::clamp(((held-start)*255.-16.)/12.,0.,1.);
            wanted=float(start+(held-start)*.9375*u*u*(3.-2.*u));
        }
        if(scene==46)wanted=fresh;
        if(scene>=52)wanted=scene==52 || scene==55?.1f:scene==53?.45f:fresh;
        const float expected=sample(wanted,signal);
        bool ok=e.rule==2 && fabsf(out.d[i]-nearM/z)<.00001f && (mode!=15 || e.heldStale);
        for(int ch=0;ch<3;++ch)ok=ok && fabsf(out.c[3*i+ch]-expected)<.003f;
        ++count;
        if(!ok && ++failed<=12)printf("scale%d side%d q%d mode%d signal%.0f actual%.3f expected%.3f z%.6f rule%d stale%d f%.3f h%.3f\n",
            scale,side,q,scene,signal,out.c[3*i],expected,out.d[i],e.rule,e.heldStale,e.fresh.tz,e.held.tz);
    }
    // Subpixel glints can exceed all four same-eye samples on a
    // measured blade edge. Check both signs at three guide densities.
    for(int scale:{6,4,3})for(int side:{-1,1})for(int sign:{-1,1})
    for(int direction=0;direction<4;++direction)for(int mode=0;mode<42;++mode) {
        constexpr float z=.50f,nearM=.08f,prior=.50f;
        const int dw=W*scale/6,dh=H*scale/6;
        const float gap=mode==2?13.f:mode==3?8.f:84.f;
        const float fresh=prior+sign*gap/255.f;
        std::vector<float> colors(W*H*3,prior);
        float k[88]{};
        for(int i=0;i<3;i++) {
            float* row=k+20*i;
            row[0]=i?0.f:side*.064f;
            row[3]=nearM;row[4]=row[9]=row[14]=1;
            row[16]=-1;row[17]=1;row[18]=float(H)/W;row[19]=-row[18];
        }
        k[60]=W;k[61]=H;k[75]=k[78]=k[83]=1;
        const f2 target={(x+.5f)/W,(y+.5f)/H};
        const int index=int(target.x*dw)+dw*int(target.y*dh);
        const int offset=direction==0?-1:direction==1?1:direction==2?-dw:dw;
        auto bits=[&](float d,u32 tag){return (asU(nearM/d)&~63u)|tag;};
        std::vector<u32> da(dw*dh,bits(z,1)),db(dw*dh,bits(10.f,1));
        db[index+offset]=bits(z,1);
        if(mode==1 || mode==7) {
            std::fill(db.begin(),db.end(),bits(z,1));
            if(mode==1)db[index+offset]=bits(z+.009f,1);
        }
        if(mode>=4 && mode<=6) {
            int off=direction==0?-1:direction==1?1:direction==2?-W:W;
            const float adjust=mode==4?-39.f:mode==5?-52.f:gap;
            std::fill_n(colors.data()+3*(x+W*y+off),3,prior+sign*adjust/255.f);
        }
        // A slanted rim can have one bright steel-side neighbor.
        // The opposite background must remain smooth and measured
        // behind that edge. Multiple bright neighbors veto the hold.
        if(mode>=30) {
            int off=direction==0?-1:direction==1?1:direction==2?-W:W;
            const float adjust=mode==32?22.f:mode==33?76.f:mode==34?84.f:64.f;
            std::fill_n(colors.data()+3*(x+W*y+off),3,prior+sign*adjust/255.f);
            if(mode==35 || mode==36) {
                const float back=(mode==35?12.f:18.f)/255.f;
                std::fill_n(colors.data()+3*(x+W*y-off),3,prior+back);
            }
            if(mode==31 || mode==37 || mode==38) {
                // The tile's nearest depth is farther up the same
                // sloped strip. The directly adjacent witness still has
                // to agree with the crossing point.
                db[index+offset*2]=bits(mode==37?.455f:.465f,1);
                if(mode==38)db[index+offset]=bits(.465f,1);
            }
            if(mode==39) {
                db[index+offset]=bits(10.f,1);
                db[index-offset]=bits(z,1);
            }
            if(mode==40||mode==41) {
                db[index-offset]=bits(z,1);
                if(mode==41)db[index+((direction<2)?dw:1)]=bits(z,1);
            }
        }
        if(mode==8)db[index+offset]=bits(.43f,1);
        if(mode==9)db[index+offset]=bits(z,17);
        if(mode==10)db[index+offset]=bits(z,33);
        if(mode==11)db[index+offset]=bits(10.f,1);
        if(mode==12)std::fill(da.begin(),da.end(),bits(z,17));
        if(mode==13)std::fill(da.begin(),da.end(),bits(z,33));
        if(mode==14)std::fill(da.begin(),da.end(),bits(.4f,1));
        if(mode==15)k[20]=.0005f;
        if(mode==16)k[75]=0;
        Src A{{W,H,nullptr},{dw,dh,da.data()}},B{{W,H,colors.data()},{dw,dh,db.data()}};
        SrcCam F{&A,CA_,dw,dh,nearM,true,.60f},past{&B,CB_,dw,dh,nearM,true,.60f};
        GripT g{};g.mask=mode==17?1:3;past.g=&g;
        afw_surface::Pair p{};
        p.j[0].h[3]=mode==18?51.f:14.f;
        p.j[3].f[3]=mode==19?0:1;
        p.j[3].h[0]=p.j[3].f[0]=-.25f;
        p.j[3].h[2]=p.j[3].f[2]=p.tip[2]=-z;
        p.tip[0]=.25f;p.tip[3]=1;
        if(mode==20)p.j[3].h[0]+=.001f;
        if(mode==21)p.j[3].q[1]=.001f;
        if(mode==22)p.tip[1]=p.j[3].h[1]=p.j[3].f[1]=.085f;
        if(mode==23)p.j[1].h[3]=1;
        Cand f{},h{};
        f.ok=h.ok=true;f.sz=f.tz=z;h.sz=h.tz=(mode==1||mode==7)?z:10.f;
        f.su={target.x-k[0]*.5f/z,target.y};h.su=target;
        if(mode==24)h.su.x+=.001f;
        f.initialTile=mode!=25;h.initialTile=mode!=26;
        SCfg cfg;
        cfg.handsStill=mode!=27;cfg.worldColorFootprint=mode!=28;
        cfg.material=&p;
        if(mode==29)cfg.disabled|=afw_live::ThinWorld;
        float weight=0.f;
        f3 color{fresh,fresh,fresh};
        const bool use=steelRange(K{k},F,past,cfg,f,h,target,color,weight);
        float want=mode<2?1.f:(mode==2 || mode==4)?.5f:0.f;
        if(sign>0 && (mode==30 || mode==31 || mode==40))want=1.f;
        if(sign>0 && (mode==33 || mode==35))want=.5f;
        if(mode==32)want=1.f;
        const float result=fresh+(prior-fresh)*want;
        ++count;
        if((use!=(want>0) || fabsf(weight-want)>.001f || fabsf(color.x-result)>.001f ||
            fabsf(color.y-result)>.001f || fabsf(color.z-result)>.001f) && ++failed<=12)
            printf("steel range scale%d side%d sign%d mode%d weight %.5f want %.5f\n",
                scale,side,sign,mode,weight,want);
    }

    printf("AFW stationary blade coverage %d/%d scenes passed\n",count-failed,count);
    return failed!=0;
}
