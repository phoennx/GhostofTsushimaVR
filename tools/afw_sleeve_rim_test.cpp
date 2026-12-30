// Only a quiet, registered silhouette can carry a sleeve highlight.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
using namespace afwref;
int main() {
    int total=0,errors=0;
    constexpr float nearM=.08f;
    auto bits=[](float depth,u32 tag){return (asU(nearM/depth)&~63u)|tag;};
    for(int W:{960,1536,2696,4224})for(int scale:{6,4,3})for(int side:{0,1}) {
        constexpr int H=24;
        const int dw=W*scale/6,dh=H*scale/6;
        std::vector<u32> da(dw*dh,bits(.3f,33)),db(dw*dh,bits(5,1));
        std::vector<float> ca(W*H*3,.5f),cb=ca;
        Src fresh{{W,H,ca.data()},{dw,dh,da.data()}},past{{W,H,cb.data()},{dw,dh,db.data()}};
        GripT grip{};grip.mask=3;
        SrcCam A{&fresh,CA_,dw,dh,nearM,true,.6f},B{&past,CB_,dw,dh,nearM,true,.6f};B.g=&grip;
        A.jitter={-.23f/dw,.17f/dh};B.jitter={.29f/dw,-.13f/dh};
        float data[88]{};
        for(int i=0;i<3;i++) {
            float* p=data+20*i;p[3]=nearM;p[4]=p[9]=p[14]=1.f;
            p[16]=-1.f;p[17]=1.f;p[18]=float(H)/W;p[19]=-p[18];
        }
        data[60]=W;data[61]=H;data[62]=1.f/W;data[63]=1.f/H;
        data[64]=data[66]=dw;data[65]=data[67]=dh;
        data[70]=data[75]=data[78]=1;
        K k{data};
        const f2 center{.5f,.5f};
        const int ac=A.dx(.5f)+dw*A.dy(.5f),bc=B.dx(.5f)+dw*B.dy(.5f);
        for(float z:{.16f,.29f,.55f})for(float dt:{8.f,14.f,24.f,42.f}) {
            afw_surface::Pair pair{};
            for(int i:{0,1,4,5}) {
                auto& j=pair.j[i];j.f[3]=j.q[3]=1;
                j.f[0]=j.h[0]=i%2==side?.04f:-.40f;
                j.f[1]=j.h[1]=i<4?.08f:-.16f;
                j.f[2]=j.h[2]=-z;
            }
            pair.j[0].h[3]=dt;
            SCfg cfg;cfg.handsStill=true;cfg.material=&pair;
            Cand f{},h{};
            f.ok=f.fg=h.ok=true;f.sz=f.tz=z;h.tz=h.sz=5.f;
            f.err=h.err=0;f.su=h.su=center;
            for(int offset:{1,-1,dw,-dw})for(int sign:{-1,1}) {
                const int witness=bc+offset;
                db[witness]=bits(z,33);
                da[ac]=bits(z,33);
                auto check=[&](float expected,const char* msg,float codes=90.f) {
                    const float y=.5f+sign*codes/255.f;
                    f3 result{y,y,y};float strength=0;
                    bool ok=sleeveRim(k,A,B,cfg,f,h,center,result,strength);
                    float want=y+(.5f-y)*expected;
                    bool pass=ok==(expected>0) && fabsf(strength-expected)<.0001f &&
                        std::max({fabsf(result.x-want),fabsf(result.y-want),fabsf(result.z-want)})<.0001f;
                    ++total;
                    if(!pass && ++errors<9)printf("%s W%d scale%d side%d z%.2f dt%.2f got%.4f want%.4f\n",
                        msg,W,scale,side,z,dt,strength,expected);
                };
                check(.9375f,"bright/dark");
                check(.46875f,"half",20.f);
                check(0,"faint",7.f);
                db[witness]=bits(z,32);check(.9375f,"opaque");
                for(u32 tag:{0u,1u,16u,17u,34u,48u,49u,63u}) {
                    db[witness]=bits(z,tag);check(0,"wrong neighbor");
                }
                db[witness]=bits(z*1.05f,33);check(0,"other depth");
                db[witness]=bits(z,33);
                for(u32 tag:{0u,1u,16u,17u,32u,34u,48u,49u,63u}) {
                    da[ac]=bits(z,tag);check(0,"fresh owner");
                }
                da[ac]=bits(z,33);
                for(u32 tag:{16u,17u,32u,48u}) {
                    db[bc]=bits(5,tag);check(0,"occupied center");
                }
                db[bc]=bits(5,1);
                for(int i:{side,side+4}) {
                    auto& j=pair.j[i];
                    j.f[3]=0;check(0,"missing pose");j.f[3]=1;
                    j.h[0]=j.f[0]+.0006f*z;check(0,"moving arm");j.h[0]=j.f[0];
                    j.q[2]=.0006f;check(0,"arm rotation");j.q[2]=0;
                }
                h.tz=1.79f;check(0,"near overlap");h.tz=5;
                h.su.x+=.05f/W;check(0,"registration");h.su=center;
                h.fg=true;check(0,"held arm");h.fg=false;
                h.ok=false;check(0,"missing held");h.ok=true;
                f.err=1.6f;check(0,"uncertain");f.err=0;
                grip.mask=1;check(0,"lost hand");grip.mask=3;
                cfg.handsStill=false;check(0,"moving pose");cfg.handsStill=true;
                pair.j[0].h[3]=51;check(0,"old");pair.j[0].h[3]=dt;
                data[20]=.00002f;check(0,"camera");data[20]=0;
                if(offset==1 || offset==-1) {
                    // A wide selected seed must fall toward the observed sleeve.
                    // Test both orders and both signs of the stereo baseline.
                    data[0]=(side?.064f:-.064f);
                    const InverseRay ra(k,CA_,center);
                    const f2 hit=ra.uv(f.sz);
                    const int support=A.dx(hit.x)+dw*A.dy(hit.y);
                    const int away=bc-offset;
                    const auto original=da[support];
                    f.err=1.85f;f.su={hit.x+1.08f*offset/dw,hit.y};
                    const int chosen=A.dx(f.su.x)+dw*A.dy(f.su.y);
                    const auto saved=da[chosen];
                    da[chosen]=bits(z,33);da[support]=bits(z,33);
                    check(.9375f,"registered displaced rim");
                    f.su.y+=.18f/dh;check(0,"vertical offset");f.su.y=hit.y;
                    f.su.x=hit.x;check(0,"unproved displacement");
                    f.su.x=hit.x-1.08f*offset/dw;check(0,"opposite displacement");
                    f.su.x=hit.x+1.08f*offset/dw;
                    f.err=2.21f;check(0,"large error");f.err=1.85f;
                    db[witness]=bits(z+.019f,33);check(0,"far displaced sleeve");
                    db[witness]=bits(z,33);
                    db[away]=bits(4.8f,1);check(0,"departing layer");
                    db[away]=bits(5,1);
                    da[support]=bits(z+.006f,33);check(0,"conflicting fresh depth");da[support]=bits(z,33);
                    for(u32 tag:{0u,1u,16u,17u,32u,34u,48u,49u,63u}) {
                        da[support]=bits(z,tag);check(0,"wrong fresh witness");
                        da[support]=bits(z,33);
                        db[witness]=bits(z,tag);check(0,"wrong displaced neighbor");
                        db[witness]=bits(z,33);
                    }
                    for(u32 tag:{0u,16u,17u,32u,33u,34u,48u,49u,63u}) {
                        db[away]=bits(5,tag);check(0,"wrong far tag");
                        db[away]=bits(5,1);
                        db[bc]=bits(5,tag);check(0,"wrong held tag");db[bc]=bits(5,1);
                    }
                    f.err=0;f.su=hit;h.fg=true;h.sz=h.tz=z+.016f;db[bc]=bits(h.tz,33);
                    check(.9375f,"two sleeve samples on exposed edge");
                    h.sz=h.tz=z+.024f;db[bc]=bits(h.tz,33);check(0,"distant second layer");
                    h.sz=h.tz=z+.009f;db[bc]=bits(h.tz,33);check(0,"same surface");
                    h.sz=h.tz=z+.016f;db[bc]=bits(h.tz,33);
                    db[witness]=bits(z-.004f,33);check(0,"finger before sleeve");db[witness]=bits(z,33);
                    db[away]=bits(1.75f,1);check(0,"unconfirmed opening");db[away]=bits(5,1);
                    f.err=.21f;check(0,"unconfirmed near overlap");f.err=0;
                    cfg.handsStill=false;check(0,"motion");cfg.handsStill=true;
                    check(.9375f,"sleeve visibility regained");
                    // A closed fold needs both measured layers and a settled
                    // arm, with a single display interval and a clear blade.
                    pair.j[3].f[3]=pair.tip[3]=1;
                    pair.j[3].f[0]=pair.tip[0]=.28f;
                    pair.j[3].f[2]=-z;pair.tip[2]=-z-.70f;
                    db[away]=db[bc-dw]=db[bc+dw]=bits(h.tz,32);
                    const float closed=z==.29f && dt<=17?.9375f:0.f;
                    check(closed,"supported fold");
                    db[witness]=bits(h.tz,33);check(0,"missing nearer fold");
                    db[witness]=bits(z,33);db[away]=db[bc-dw]=db[bc+dw]=bits(z,33);
                    check(0,"missing deeper fold");
                    db[away]=db[bc-dw]=bits(h.tz,33);
                    for(u32 mark:{0u,1u,16u,34u,48u,49u,63u}) {
                        db[bc+dw]=bits(h.tz,mark);check(0,"fold mask");
                    }
                    db[bc+dw]=bits(z-.005f,33);check(0,"fold nearer blocker");
                    db[bc+dw]=bits(h.tz+.005f,33);check(0,"fold gap");
                    db[bc+dw]=bits(h.tz,33);check(closed,"marked fold");
                    pair.tip[3]=2;check(0,"old fold");pair.tip[3]=1;
                    pair.j[3].h[3]=1;check(0,"fold pose");pair.j[3].h[3]=0;
                    // A single intermediate depth must not witness both layers.
                    h.sz=h.tz=z+.0105f;db[bc]=bits(h.tz,33);
                    db[witness]=db[away]=db[bc-dw]=db[bc+dw]=bits(z+.0077f,33);
                    check(0,"overlapping fold witnesses");
                    db[witness]=bits(z,33);check(closed,"distinct fold witnesses");
                    pair.j[3].f[0]=0;check(0,"blade against fold");
                    pair.j[3]={};for(float& v:pair.tip)v=0;
                    db[away]=db[bc-dw]=db[bc+dw]=bits(5,1);
                    da[support]=original;da[chosen]=saved;f.su=center;
                    h.fg=false;h.tz=h.sz=5;db[bc]=bits(5,1);data[0]=0;
                }
                check(.9375f,"recovery");
                db[witness]=bits(5,1);check(0,"absent edge");
            }
        }
    }
    printf("AFW stationary sleeve rim %d/%d controls passed\n",total-errors,total);
    return errors!=0;
}
